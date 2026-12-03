// Pruebas del Geocodificador FTS5 (Sprint 3, fase 2).
//
// Dos niveles, como en los demas tests del proyecto:
//   - sintetico: una BD temporal con el mismo esquema, con 4 calles y
//     numeros y cruces conocidos: ahi se verifica la LOGICA (orden
//     numero -> interseccion -> calle -> lugar, punto medio, sin
//     fallback del numero inexistente a la calle).
//   - real: el indice de La Habana-centro (datos/direcciones.sqlitedb).
//     Las 5 consultas pedidas se reportan con lo que encuentran y donde
//     caen (qDebug), y se verifican las que el dato permite verificar.
//     Si falta el indice, esas pruebas se saltan (QSKIP), no fallan.
//
// El paso (d) lugar se prueba con el mismo codigo que usa la app:
// PlaceIndex::search (lo que MapWidget::searchPlaces delega), inyectado
// como buscador de lugares del geocodificador.

#include "Geocodificador.h"

#include "io/PlaceIndex.h"

#include <QFile>
#include <QtTest>
#include <QSqlDatabase>
#include <QSqlQuery>

using namespace navegacion;
using libmapa::PlaceIndex;

namespace {

// Esquema minimo del indice (el mismo de tools/construir-indice-fts5.py,
// sin la tabla meta: aqui el contenido lo pone el test a mano).
// Una sentencia por exec: QSqlQuery::exec no admite varias a la vez.
const char *const kEsquemaSintetico[] = {
    "CREATE TABLE calles(id INTEGER PRIMARY KEY, nombre TEXT NOT NULL,"
    " nombre_norm TEXT NOT NULL, ref TEXT NOT NULL DEFAULT '',"
    " lat REAL NOT NULL, lon REAL NOT NULL,"
    " min_lat REAL NOT NULL, min_lon REAL NOT NULL,"
    " max_lat REAL NOT NULL, max_lon REAL NOT NULL, tramos INTEGER NOT NULL)",
    "CREATE VIRTUAL TABLE calles_fts USING fts5(nombre_norm,"
    " content='calles', content_rowid='id')",
    "CREATE TABLE numeros(id INTEGER PRIMARY KEY, calle_id INTEGER,"
    " numero TEXT NOT NULL, numero_norm TEXT NOT NULL,"
    " lat REAL NOT NULL, lon REAL NOT NULL, distancia_m REAL)",
    "CREATE TABLE intersecciones(id INTEGER PRIMARY KEY,"
    " calle_a_id INTEGER NOT NULL, calle_b_id INTEGER NOT NULL,"
    " lat REAL NOT NULL, lon REAL NOT NULL)",
    nullptr,
};

// Distancia (m) entre dos coordenadas (equirectangular: sobra a esta escala).
double distM(const QGeoCoordinate &a, const QGeoCoordinate &b)
{
    const double k = 111320.0;
    const double pi = 3.14159265358979323846;
    const double dx = (a.longitude() - b.longitude()) * k * std::cos((a.latitude() + b.latitude()) * 0.5 * pi / 180.0);
    const double dy = (a.latitude() - b.latitude()) * k;
    return std::hypot(dx, dy);
}

// Una linea «TIPO: texto (lat, lon)» para el informe de cada consulta real.
void reportar(const char *consulta, const QVector<ResultadoGeocodificador> &res)
{
    qDebug("Consulta «%s»: %d resultado(s)", consulta, res.size());
    for (const ResultadoGeocodificador &r : res) {
        const char *tipo = r.tipo == TipoResultado::Numero ? "numero"
            : r.tipo == TipoResultado::Interseccion ? "interseccion"
            : r.tipo == TipoResultado::Calle ? "calle" : "lugar";
        qDebug("  [%s] %s -> (%.6f, %.6f)", tipo,
               qPrintable(r.texto), r.posicion.latitude(), r.posicion.longitude());
    }
}

} // namespace

class TstGeocodificador : public QObject
{
    Q_OBJECT

private slots:
    void initTestCase();
    void cleanupTestCase();

    void normalizar();
    void sinBaseDeDatos();
    void numeroSintetico();
    void numeroConLetra();
    void numeroInexistenteNoCaeACalle();
    void interseccionSintetica();
    void interseccionEntre();
    void esquinaSintetica();
    void calleSintetica();
    void calleInexistente();
    void textoVacio();
    void lugarSintetico();

    void realObispo();
    void realNumero456();
    void realNumeroExistente();
    void realInterseccionE();
    void realInterseccionEntre();
    void realCalleInexistente();

private:
    QString m_sinteticoDb;
    QString m_direccionesDb;
    QString m_lugaresDb;
};

void TstGeocodificador::initTestCase()
{
    // BD sintetica en un fichero temporal (FTS5 necesita fichero o
    // conexion compartida; :memory: con dos conexiones no se ve).
    m_sinteticoDb = QDir::temp().filePath(QStringLiteral("tst_geocodificador_sintetico.sqlitedb"));
    QFile::remove(m_sinteticoDb);
    QSqlDatabase db = QSqlDatabase::addDatabase(QStringLiteral("QSQLITE"), QStringLiteral("sintetico"));
    db.setDatabaseName(m_sinteticoDb);
    QVERIFY(db.open());
    QSqlQuery q(db);
    for (int i = 0; kEsquemaSintetico[i] != nullptr; ++i)
        QVERIFY(q.exec(QString::fromUtf8(kEsquemaSintetico[i])));
    // Calles: 1 Obispo, 2 Calle 23, 3 «12», 4 «14» (nombres tal como
    // los guarda el constructor: nombre_norm sin tildes ni mayusculas).
    QVERIFY(q.exec("INSERT INTO calles VALUES(1,'Obispo','obispo','',23.1390,-82.3550,23.1380,-82.3560,23.1400,-82.3540,1)"));
    QVERIFY(q.exec("INSERT INTO calles VALUES(2,'Calle 23','calle 23','',23.1100,-82.3900,23.1080,-82.3920,23.1120,-82.3880,1)"));
    QVERIFY(q.exec("INSERT INTO calles VALUES(3,'12','12','',23.1120,-82.3910,23.1100,-82.3930,23.1140,-82.3890,1)"));
    QVERIFY(q.exec("INSERT INTO calles VALUES(4,'14','14','',23.1080,-82.3920,23.1060,-82.3940,23.1100,-82.3900,1)"));
    QVERIFY(q.exec("INSERT INTO calles_fts(calles_fts) VALUES('rebuild')"));
    QVERIFY(q.exec("INSERT INTO numeros VALUES(1,2,'456','456',23.1105,-82.3905,5.0)"));
    QVERIFY(q.exec("INSERT INTO numeros VALUES(2,2,'23A','23a',23.1106,-82.3906,6.0)"));
    QVERIFY(q.exec("INSERT INTO numeros VALUES(3,1,'12','12',23.1391,-82.3551,4.0)"));
    // Cruces: 23 x 12 y 23 x 14 (el punto medio es la «23 e/ 12 y 14»).
    QVERIFY(q.exec("INSERT INTO intersecciones VALUES(1,2,3,23.1110,-82.3905)"));
    QVERIFY(q.exec("INSERT INTO intersecciones VALUES(2,2,4,23.1090,-82.3915)"));
    db.close();

    m_direccionesDb = QStringLiteral(NAVEGACION_DATOS_PATH) + QStringLiteral("/direcciones.sqlitedb");
    m_lugaresDb = QStringLiteral(NAVEGACION_DATOS_PATH) + QStringLiteral("/lugares.sqlitedb");
}

void TstGeocodificador::cleanupTestCase()
{
    QSqlDatabase::removeDatabase(QStringLiteral("sintetico"));
    QFile::remove(m_sinteticoDb);
}

void TstGeocodificador::normalizar()
{
    QCOMPARE(Geocodificador::normalizar(QStringLiteral("Calle Obispo")), QStringLiteral("calle obispo"));
    QCOMPARE(Geocodificador::normalizar(QStringLiteral("ÁÉÍÓÚ Ñ Ü")), QStringLiteral("aeiou n u"));
    QCOMPARE(Geocodificador::normalizar(QStringLiteral("  Calle   23  ")), QStringLiteral("calle 23"));
}

void TstGeocodificador::sinBaseDeDatos()
{
    Geocodificador geo(QStringLiteral("/no/existe/direcciones.sqlitedb"));
    QVERIFY(!geo.listo());
    QVERIFY(!geo.error().isEmpty());
    QVERIFY(geo.buscar(QStringLiteral("Obispo")).isEmpty());
}

void TstGeocodificador::numeroSintetico()
{
    Geocodificador geo(m_sinteticoDb);
    QVERIFY(geo.listo());
    const auto res = geo.buscar(QStringLiteral("Calle 23 #456"));
    QCOMPARE(res.size(), 1);
    QCOMPARE(res.first().tipo, TipoResultado::Numero);
    QCOMPARE(res.first().numero, QStringLiteral("456"));
    QCOMPARE(res.first().calle, QStringLiteral("Calle 23"));
    QVERIFY(distM(res.first().posicion, QGeoCoordinate(23.1105, -82.3905)) < 1.0);
}

void TstGeocodificador::numeroConLetra()
{
    Geocodificador geo(m_sinteticoDb);
    // «#23a» en minusculas y con la calle sin «Calle»: mismo numero.
    const auto res = geo.buscar(QStringLiteral("23 #23a"));
    QCOMPARE(res.size(), 1);
    QCOMPARE(res.first().tipo, TipoResultado::Numero);
    QCOMPARE(res.first().numero, QStringLiteral("23A"));
}

void TstGeocodificador::numeroInexistenteNoCaeACalle()
{
    Geocodificador geo(m_sinteticoDb);
    // El numero no existe: la respuesta es vacia, NO la calle. Un «#99999»
    // que no existe es un dato (numero mal copiado), no una calle.
    QVERIFY(geo.buscar(QStringLiteral("Calle 23 #99999")).isEmpty());
}

void TstGeocodificador::interseccionSintetica()
{
    Geocodificador geo(m_sinteticoDb);
    const auto res = geo.buscar(QStringLiteral("Calle 23 e/ 12 y 14"));
    QCOMPARE(res.size(), 1);
    QCOMPARE(res.first().tipo, TipoResultado::Interseccion);
    // Punto medio entre (23.1110,-82.3905) y (23.1090,-82.3915).
    QVERIFY(distM(res.first().posicion, QGeoCoordinate(23.1100, -82.3910)) < 1.0);
}

void TstGeocodificador::interseccionEntre()
{
    Geocodificador geo(m_sinteticoDb);
    const auto res = geo.buscar(QStringLiteral("Calle 23 entre 12 y 14"));
    QCOMPARE(res.size(), 1);
    QCOMPARE(res.first().tipo, TipoResultado::Interseccion);
    QVERIFY(distM(res.first().posicion, QGeoCoordinate(23.1100, -82.3910)) < 1.0);
}

void TstGeocodificador::esquinaSintetica()
{
    Geocodificador geo(m_sinteticoDb);
    const auto res = geo.buscar(QStringLiteral("Calle 23 esq. a 12"));
    QCOMPARE(res.size(), 1);
    QCOMPARE(res.first().tipo, TipoResultado::Interseccion);
    QVERIFY(distM(res.first().posicion, QGeoCoordinate(23.1110, -82.3905)) < 1.0);
}

void TstGeocodificador::calleSintetica()
{
    Geocodificador geo(m_sinteticoDb);
    const auto res = geo.buscar(QStringLiteral("Obispo"));
    QCOMPARE(res.size(), 1);
    QCOMPARE(res.first().tipo, TipoResultado::Calle);
    QVERIFY(distM(res.first().posicion, QGeoCoordinate(23.1390, -82.3550)) < 1.0);
}

void TstGeocodificador::calleInexistente()
{
    Geocodificador geo(m_sinteticoDb);
    QVERIFY(geo.buscar(QStringLiteral("Calle QueNoExiste123")).isEmpty());
}

void TstGeocodificador::textoVacio()
{
    Geocodificador geo(m_sinteticoDb);
    QVERIFY(geo.buscar(QString()).isEmpty());
    QVERIFY(geo.buscar(QStringLiteral("   ")).isEmpty());
}

void TstGeocodificador::lugarSintetico()
{
    // Sin calles que casen, el paso (d) tiene que llegar al lugar.
    Geocodificador geo(m_sinteticoDb);
    if (!QFile::exists(m_lugaresDb))
        QSKIP("Sin lugares.sqlitedb, no se puede probar el paso lugar.");
    PlaceIndex lugares;
    lugares.setDatabase(m_lugaresDb);
    QVERIFY(lugares.isUsable());
    geo.setBuscadorLugares([&lugares](const QString &t, int l) { return lugares.search(t, l); });
    const auto res = geo.buscar(QStringLiteral("Marianao"));
    QVERIFY(!res.isEmpty());
    // «Marianao» no es calle en el indice sintetico: tiene que ser lugar.
    QCOMPARE(res.first().tipo, TipoResultado::Lugar);
    QVERIFY(res.first().texto.contains(QStringLiteral("Marianao")));
    QVERIFY(res.first().posicion.isValid());
}

// --- Datos reales (La Habana-centro) ----------------------------------------

void TstGeocodificador::realObispo()
{
    if (!QFile::exists(m_direccionesDb))
        QSKIP("Sin direcciones.sqlitedb: ejecuta tools/construir-indice-fts5.py.");
    Geocodificador geo(m_direccionesDb);
    QVERIFY(geo.listo());
    const auto res = geo.buscar(QStringLiteral("Obispo"));
    reportar("Obispo", res);
    QVERIFY(!res.isEmpty());
    // Al menos una es la Obispo de La Habana Vieja (no «Arzobispo» ni otra
    // calle que la contenga: el FTS casa por token, no por subcadena).
    bool hayObispo = false;
    for (const ResultadoGeocodificador &r : res) {
        QCOMPARE(r.tipo, TipoResultado::Calle);
        if (r.calle == QStringLiteral("Obispo") && r.posicion.latitude() > 23.09
            && r.posicion.latitude() < 23.15 && r.posicion.longitude() > -82.37
            && r.posicion.longitude() < -82.30)
            hayObispo = true;
    }
    QVERIFY(hayObispo);
}

void TstGeocodificador::realNumero456()
{
    if (!QFile::exists(m_direccionesDb))
        QSKIP("Sin direcciones.sqlitedb: ejecuta tools/construir-indice-fts5.py.");
    Geocodificador geo(m_direccionesDb);
    const auto res = geo.buscar(QStringLiteral("Calle 23 #456"));
    reportar("Calle 23 #456", res);
    // Lo que haya en el dato manda: si el 456 existe en alguna «23», tiene
    // que salir como numero; si no existe, la respuesta es vacia (no calle).
    int enIndice = 0;
    {
        // Ambito propio: la consulta debe destruirse antes de quitar la
        // conexion o Qt avisa «connection is still in use».
        QSqlDatabase db = QSqlDatabase::addDatabase(QStringLiteral("QSQLITE"), QStringLiteral("real456"));
        db.setDatabaseName(m_direccionesDb);
        QVERIFY(db.open());
        QSqlQuery q(db);
        q.prepare("SELECT count(*) FROM numeros n JOIN calles c ON c.id = n.calle_id "
                  "WHERE n.numero_norm = '456' AND c.id IN "
                  "(SELECT rowid FROM calles_fts WHERE nombre_norm MATCH '\"23\"')");
        QVERIFY(q.exec());
        QVERIFY(q.next());
        enIndice = q.value(0).toInt();
        db.close();
    }
    QSqlDatabase::removeDatabase(QStringLiteral("real456"));
    qDebug("El numero 456 existe en %d fila(s) de alguna calle 23.", enIndice);
    if (enIndice > 0) {
        QVERIFY(!res.isEmpty());
        for (const ResultadoGeocodificador &r : res)
            QCOMPARE(r.tipo, TipoResultado::Numero);
    } else {
        QVERIFY(res.isEmpty());
    }
}

void TstGeocodificador::realNumeroExistente()
{
    if (!QFile::exists(m_direccionesDb))
        QSKIP("Sin direcciones.sqlitedb: ejecuta tools/construir-indice-fts5.py.");
    // Un numero que SI existe en una calle 23, sacado del propio indice,
    // para verificar el camino feliz con datos reales.
    QString calle;
    QString numero;
    QGeoCoordinate esperado;
    bool hayNumero = false;
    {
        // Ambito propio: la consulta debe destruirse antes de quitar la
        // conexion o Qt avisa «connection is still in use».
        QSqlDatabase db = QSqlDatabase::addDatabase(QStringLiteral("QSQLITE"), QStringLiteral("realnum"));
        db.setDatabaseName(m_direccionesDb);
        QVERIFY(db.open());
        QSqlQuery q(db);
        // Un numero «limpio» (solo digitos y alguna letra, sin '/' ni texto):
        // los hay sucios en OSM («# 410/ I y J», un telefono) y no sirven
        // para verificar el camino feliz.
        QVERIFY(q.exec("SELECT c.nombre, n.numero_norm, n.lat, n.lon FROM numeros n "
                       "JOIN calles c ON c.id = n.calle_id WHERE c.id IN "
                       "(SELECT rowid FROM calles_fts WHERE nombre_norm MATCH '\"23\"') "
                       "AND n.numero_norm GLOB '[0-9]*' "
                       "AND n.numero_norm NOT GLOB '*[^0-9a-z]*' "
                       "ORDER BY n.numero_norm LIMIT 1"));
        if (q.next()) {
            calle = q.value(0).toString();
            numero = q.value(1).toString();
            esperado = QGeoCoordinate(q.value(2).toDouble(), q.value(3).toDouble());
            hayNumero = true;
        }
        db.close();
    }
    QSqlDatabase::removeDatabase(QStringLiteral("realnum"));
    if (!hayNumero)
        QSKIP("El indice no trae ningun numero en ninguna calle 23.");

    Geocodificador geo(m_direccionesDb);
    const QString consulta = QStringLiteral("%1 #%2").arg(calle, numero);
    const auto res = geo.buscar(consulta);
    reportar(qPrintable(consulta), res);
    QVERIFY(!res.isEmpty());
    QCOMPARE(res.first().tipo, TipoResultado::Numero);
    QVERIFY(distM(res.first().posicion, esperado) < 1.0);
}

void TstGeocodificador::realInterseccionE()
{
    if (!QFile::exists(m_direccionesDb))
        QSKIP("Sin direcciones.sqlitedb: ejecuta tools/construir-indice-fts5.py.");
    Geocodificador geo(m_direccionesDb);
    const auto res = geo.buscar(QStringLiteral("23 e/ 12 y 14"));
    reportar("23 e/ 12 y 14", res);
    QVERIFY(!res.isEmpty());
    for (const ResultadoGeocodificador &r : res) {
        QCOMPARE(r.tipo, TipoResultado::Interseccion);
        QVERIFY(r.posicion.latitude() > 22.96 && r.posicion.latitude() < 23.20);
        QVERIFY(r.posicion.longitude() > -82.45 && r.posicion.longitude() < -82.28);
    }
}

void TstGeocodificador::realInterseccionEntre()
{
    if (!QFile::exists(m_direccionesDb))
        QSKIP("Sin direcciones.sqlitedb: ejecuta tools/construir-indice-fts5.py.");
    Geocodificador geo(m_direccionesDb);
    const auto resE = geo.buscar(QStringLiteral("23 e/ 12 y 14"));
    const auto resEntre = geo.buscar(QStringLiteral("Calle 23 entre 12 y 14"));
    reportar("Calle 23 entre 12 y 14", resEntre);
    QVERIFY(!resEntre.isEmpty());
    // Las dos formas cubanas dicen lo mismo: el primer punto coincide.
    QVERIFY(distM(resE.first().posicion, resEntre.first().posicion) < 1.0);
}

void TstGeocodificador::realCalleInexistente()
{
    if (!QFile::exists(m_direccionesDb))
        QSKIP("Sin direcciones.sqlitedb: ejecuta tools/construir-indice-fts5.py.");
    Geocodificador geo(m_direccionesDb);
    const auto res = geo.buscar(QStringLiteral("Calle QueNoExiste123"));
    reportar("Calle QueNoExiste123", res);
    QVERIFY(res.isEmpty());
}

QTEST_MAIN(TstGeocodificador)
#include "tst_geocodificador.moc"
