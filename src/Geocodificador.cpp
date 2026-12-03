// Geocodificador: ver la cabecera para el contrato (orden numero ->
// interseccion -> calle -> lugar) y el porqué de cada paso.
#include "Geocodificador.h"

#include <QFile>
#include <QRegularExpression>
#include <QSet>
#include <QSqlDatabase>
#include <QSqlError>
#include <QSqlQuery>
#include <QUuid>
#include <QtGlobal>

namespace navegacion {
namespace {

//! Cuantas calles candidatas se miran por nombre antes de rendirse:
//! «Calle 23» existe en varios barrios a la vez (26 filas «23» en el
//! indice de La Habana-centro) y el numero o el cruce puede estar en
//! cualquiera de ellas; 30 cubre los casos reales sin inundar.
const int kMaxCallesPorNombre = 30;
//! Cuantos cruces como mucho se devuelven de una pareja de calles.
const int kMaxCrucesPorPareja = 5;

//! Palabras genericas que alguien escribe delante del nombre y que el
//! indice puede no llevar («calle obispo» -> «Obispo»). El mismo conjunto
//! que StreetSearch::esGenerica, para que ambas busquedas casen igual.
bool esGenerica(const QString &palabra)
{
    static const QSet<QString> genericas = {
        QStringLiteral("calle"), QStringLiteral("c"), QStringLiteral("avenida"),
        QStringLiteral("ave"), QStringLiteral("av"), QStringLiteral("avda"),
        QStringLiteral("calzada"), QStringLiteral("carretera"), QStringLiteral("camino"),
        QStringLiteral("paseo"), QStringLiteral("via"), QStringLiteral("autopista"),
        QStringLiteral("callejon"), QStringLiteral("alameda")
    };
    return genericas.contains(palabra);
}

//! Solo digitos: un token numerico («23») se busca EXACTO en FTS5, no por
//! prefijo, para que «23» no case con «230» ni con «23a».
bool esNumero(const QString &token)
{
    if (token.isEmpty())
        return false;
    for (const QChar c : token) {
        if (!c.isDigit())
            return false;
    }
    return true;
}

//! Punto medio de dos coordenadas (vale a escala de calle: la curvatura
//! no se nota en decenas de metros).
QGeoCoordinate puntoMedio(const QGeoCoordinate &a, const QGeoCoordinate &b)
{
    return QGeoCoordinate((a.latitude() + b.latitude()) / 2.0,
                          (a.longitude() + b.longitude()) / 2.0);
}

} // namespace

QString Geocodificador::normalizar(const QString &texto)
{
    // Copia literal de PlaceIndex::normalize: descomposicion KD y fuera
    // las marcas combinantes (tildes y la tilde de la ene). No se usa
    // el `remove_diacritics` de FTS5 porque el SQLite que trae Qt 5.14
    // no lo tiene (llego en SQLite 3.43): normalizar en C++ y en Python
    // con la misma regla funciona en cualquier version.
    const QString d = texto.normalized(QString::NormalizationForm_KD);
    QString out;
    out.reserve(d.size());
    for (const QChar c : d) {
        const QChar::Category cat = c.category();
        if (cat == QChar::Mark_NonSpacing || cat == QChar::Mark_SpacingCombining
            || cat == QChar::Mark_Enclosing)
            continue;
        out += c.toLower();
    }
    return out.simplified();
}

Geocodificador::Geocodificador(const QString &direccionesDb)
    : m_dbRuta(direccionesDb)
{
    if (direccionesDb.isEmpty()) {
        m_error = QStringLiteral("Sin base de direcciones.");
        return;
    }
    if (!QFile::exists(direccionesDb)) {
        // Sin esto, QSqlDatabase crearia un fichero vacio al abrir y el
        // error seria «falta la tabla» en vez de «falta el fichero».
        m_error = QStringLiteral("No existe la base de direcciones: %1").arg(direccionesDb);
        return;
    }
    // Conexion propia con nombre unico: QSqlDatabase es por hilo y por
    // nombre; dos geocodificadores no deben pisarse la conexion.
    m_conexion = QStringLiteral("geocodificador-%1").arg(QUuid::createUuid().toString(QUuid::WithoutBraces));
    QSqlDatabase db = QSqlDatabase::addDatabase(QStringLiteral("QSQLITE"), m_conexion);
    db.setDatabaseName(direccionesDb);
    // Solo lectura: el indice se construye fuera (Python) y la app no lo
    // toca; si el driver ignora la opcion, el open de solo lectura del
    // fichero ya protege casi igual (el indice es de solo consulta).
    db.setConnectOptions(QStringLiteral("QSQLITE_OPEN_READONLY=1"));
    if (!db.open()) {
        m_error = QStringLiteral("No se pudo abrir %1: %2")
                      .arg(direccionesDb, db.lastError().text());
        QSqlDatabase::removeDatabase(m_conexion);
        m_conexion.clear();
        return;
    }
    QSqlQuery q(db);
    // Comprobacion de esquema: las tres tablas que usa buscar().
    if (!q.exec(QStringLiteral("SELECT 1 FROM calles LIMIT 1"))
        || !q.exec(QStringLiteral("SELECT 1 FROM numeros LIMIT 1"))
        || !q.exec(QStringLiteral("SELECT 1 FROM intersecciones LIMIT 1"))) {
        m_error = QStringLiteral("La base %1 no es un indice FTS5 valido "
                                 "(faltan calles/numeros/intersecciones).")
                      .arg(direccionesDb);
        db.close();
        QSqlDatabase::removeDatabase(m_conexion);
        m_conexion.clear();
        return;
    }
    m_listo = true;
}

Geocodificador::~Geocodificador()
{
    if (!m_conexion.isEmpty()) {
        // Quitar la conexion al destruir: si no, Qt se queja al salir de
        // conexiones abiertas con nombre duplicado en la proxima instancia.
        QSqlDatabase::removeDatabase(m_conexion);
    }
}

QVector<Geocodificador::Calle> Geocodificador::callesPara(const QString &texto, int limite) const
{
    QVector<Calle> out;
    if (!m_listo || limite <= 0)
        return out;
    const QString norm = normalizar(texto);
    QStringList palabras;
    for (const QString &w : norm.split(QChar::Space, Qt::SkipEmptyParts)) {
        if (!esGenerica(w))
            palabras += w;
    }
    if (palabras.isEmpty())
        return out;

    // Expresion MATCH de FTS5: cada palabra tiene que estar en el nombre.
    // Palabra normal -> prefijo («obis» casa con «obispo»); token
    // numerico -> exacto («23» no casa con «230»). Los tokens se limpian
    // a [a-z0-9]: la puntuacion («1 (194a)») la tokeniza FTS5 igual en
    // el indice y en la consulta, asi que no aporta nada aqui.
    QStringList terminos;
    for (QString t : palabras) {
        QString limpio;
        for (const QChar c : t) {
            if (c.isLetterOrNumber())
                limpio += c;
        }
        if (limpio.isEmpty())
            continue;
        if (esNumero(limpio))
            terminos += QStringLiteral("\"%1\"").arg(limpio);
        else
            terminos += QStringLiteral("\"%1\"*").arg(limpio);
    }
    if (terminos.isEmpty())
        return out;
    const QString match = terminos.join(QStringLiteral(" AND "));

    QSqlDatabase db = QSqlDatabase::database(m_conexion);
    QSqlQuery q(db);
    // El nombre exacto (sin genericas) primero; luego el nombre mas corto
    // («23» antes que «Calle 23 entre...» si lo hubiera).
    q.prepare(QStringLiteral(
        "SELECT c.id, c.nombre, c.lat, c.lon FROM calles c "
        "WHERE c.id IN (SELECT rowid FROM calles_fts WHERE nombre_norm MATCH :match) "
        "ORDER BY (c.nombre_norm = :exacto) DESC, length(c.nombre) ASC LIMIT :limite"));
    q.bindValue(QStringLiteral(":match"), match);
    q.bindValue(QStringLiteral(":exacto"), palabras.join(QChar::Space));
    q.bindValue(QStringLiteral(":limite"), limite);
    if (!q.exec())
        return out;
    while (q.next()) {
        Calle calle;
        calle.id = q.value(0).toLongLong();
        calle.nombre = q.value(1).toString();
        calle.centro = QGeoCoordinate(q.value(2).toDouble(), q.value(3).toDouble());
        out += calle;
    }
    return out;
}

QVector<QGeoCoordinate> Geocodificador::crucesEntre(qint64 a, qint64 b) const
{
    QVector<QGeoCoordinate> out;
    if (!m_listo || a == b)
        return out;
    QSqlDatabase db = QSqlDatabase::database(m_conexion);
    QSqlQuery q(db);
    q.prepare(QStringLiteral(
        "SELECT lat, lon FROM intersecciones "
        "WHERE (calle_a_id = :a AND calle_b_id = :b) "
        "   OR (calle_a_id = :b AND calle_b_id = :a) LIMIT :limite"));
    q.bindValue(QStringLiteral(":a"), a);
    q.bindValue(QStringLiteral(":b"), b);
    q.bindValue(QStringLiteral(":limite"), kMaxCrucesPorPareja);
    if (!q.exec())
        return out;
    while (q.next())
        out += QGeoCoordinate(q.value(0).toDouble(), q.value(1).toDouble());
    return out;
}

QVector<ResultadoGeocodificador> Geocodificador::buscar(const QString &texto, int limite) const
{
    QVector<ResultadoGeocodificador> out;
    if (!m_listo || limite <= 0)
        return out;
    const QString norm = normalizar(texto).simplified();
    if (norm.isEmpty())
        return out;

    // (a) Numero: «Calle 23 #456» o «23 #456». El numero es el primer
    // token tras '#': digitos con una letra opcional («23A», «242A»).
    // El resto tras el numero (un «e/ 12 y 14» eventual) se ignora: el
    // numero exacto es mas preciso que la interseccion.
    static const QRegularExpression reNumero(
        QStringLiteral("^(.*?)#\\s*([0-9]+[a-z]?)\\b"));
    const QRegularExpressionMatch mNumero = reNumero.match(norm);
    if (mNumero.hasMatch()) {
        const QString calleTexto = mNumero.captured(1).trimmed();
        const QString numero = mNumero.captured(2);
        const QVector<Calle> calles = callesPara(calleTexto, kMaxCallesPorNombre);
        QSqlDatabase db = QSqlDatabase::database(m_conexion);
        for (const Calle &calle : calles) {
            QSqlQuery q(db);
            q.prepare(QStringLiteral(
                "SELECT numero, lat, lon FROM numeros "
                "WHERE calle_id = :calle AND numero_norm = :numero LIMIT 1"));
            q.bindValue(QStringLiteral(":calle"), calle.id);
            q.bindValue(QStringLiteral(":numero"), numero);
            if (!q.exec() || !q.next())
                continue;
            ResultadoGeocodificador r;
            r.tipo = TipoResultado::Numero;
            r.calle = calle.nombre;
            r.numero = q.value(0).toString();
            r.posicion = QGeoCoordinate(q.value(1).toDouble(), q.value(2).toDouble());
            r.texto = QStringLiteral("%1 #%2").arg(calle.nombre, r.numero);
            out += r;
            if (out.size() >= limite)
                return out;
        }
        // Si el numero no existe en ninguna de esas calles, NO se cae a
        // la calle: «#456» que no existe es un dato, no una calle.
        return out;
    }

    // (b) Interseccion cubana: «23 e/ 12 y 14» o «Calle 23 entre 12 y 14».
    // X entre Y y Z es el punto medio entre el cruce X-Y y el cruce X-Z.
    static const QRegularExpression reEntre(
        QStringLiteral("^(.*?)\\s+(?:e/|entre)\\s+(.+?)\\s+y\\s+(.+)$"));
    const QRegularExpressionMatch mEntre = reEntre.match(norm);
    if (mEntre.hasMatch()) {
        const QString aTexto = mEntre.captured(1).trimmed();
        const QString bTexto = mEntre.captured(2).trimmed();
        const QString cTexto = mEntre.captured(3).trimmed();
        const QVector<Calle> as = callesPara(aTexto, kMaxCallesPorNombre);
        const QVector<Calle> bs = callesPara(bTexto, kMaxCallesPorNombre);
        const QVector<Calle> cs = callesPara(cTexto, kMaxCallesPorNombre);
        for (const Calle &a : as) {
            for (const Calle &b : bs) {
                const QVector<QGeoCoordinate> crucesAB = crucesEntre(a.id, b.id);
                if (crucesAB.isEmpty())
                    continue;
                // El cruce X-Z, si existe, para el punto medio.
                QGeoCoordinate medio = crucesAB.first();
                QString texto = QStringLiteral("%1 e/ %2").arg(a.nombre, b.nombre);
                QString cruceB;
                for (const Calle &c : cs) {
                    const QVector<QGeoCoordinate> crucesAC = crucesEntre(a.id, c.id);
                    if (!crucesAC.isEmpty()) {
                        medio = puntoMedio(crucesAB.first(), crucesAC.first());
                        texto = QStringLiteral("%1 e/ %2 y %3").arg(a.nombre, b.nombre, c.nombre);
                        cruceB = c.nombre;
                        break;
                    }
                }
                ResultadoGeocodificador r;
                r.tipo = TipoResultado::Interseccion;
                r.calle = a.nombre;
                r.calleCruceA = b.nombre;
                r.calleCruceB = cruceB;
                r.posicion = medio;
                r.texto = texto;
                out += r;
                if (out.size() >= limite)
                    return out;
            }
        }
        // Si hay cruces, eso es la respuesta; si no hay ninguno, se sigue
        // a (c): puede que la calle A exista aunque no cruce con B o C.
        if (!out.isEmpty())
            return out;
    }

    // (b2) Esquina: «23 esq. a 12» (o «23 esquina 12»): un solo cruce.
    static const QRegularExpression reEsquina(
        QStringLiteral("^(.*?)\\s+esq(?:uina)?\\.?\\s+(?:a\\s+)?(.+)$"));
    const QRegularExpressionMatch mEsquina = reEsquina.match(norm);
    if (mEsquina.hasMatch()) {
        const QVector<Calle> as = callesPara(mEsquina.captured(1).trimmed(), kMaxCallesPorNombre);
        const QVector<Calle> bs = callesPara(mEsquina.captured(2).trimmed(), kMaxCallesPorNombre);
        for (const Calle &a : as) {
            for (const Calle &b : bs) {
                for (const QGeoCoordinate &p : crucesEntre(a.id, b.id)) {
                    ResultadoGeocodificador r;
                    r.tipo = TipoResultado::Interseccion;
                    r.calle = a.nombre;
                    r.calleCruceA = b.nombre;
                    r.posicion = p;
                    r.texto = QStringLiteral("%1 esq. a %2").arg(a.nombre, b.nombre);
                    out += r;
                    if (out.size() >= limite)
                        return out;
                }
            }
        }
        if (!out.isEmpty())
            return out;
    }

    // (c) Calle sola: su centro (el indice guarda el centro de cada tramo
    // fisico; si hay varias «Calle 5», salen todas y la app desambigua).
    for (const Calle &calle : callesPara(norm, limite)) {
        ResultadoGeocodificador r;
        r.tipo = TipoResultado::Calle;
        r.calle = calle.nombre;
        r.posicion = calle.centro;
        r.texto = calle.nombre;
        out += r;
    }
    if (!out.isEmpty())
        return out;

    // (d) Lugar: solo si la app inyecto un buscador (MapWidget::searchPlaces).
    if (m_lugares) {
        for (const libmapa::Place &lugar : m_lugares(texto, limite)) {
            ResultadoGeocodificador r;
            r.tipo = TipoResultado::Lugar;
            r.posicion = lugar.coordinate;
            r.texto = lugar.name;
            out += r;
        }
    }
    return out;
}

} // namespace navegacion
