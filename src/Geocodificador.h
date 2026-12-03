#ifndef NAVEGACIONCUBA_GEOCODIFICADOR_H_
#define NAVEGACIONCUBA_GEOCODIFICADOR_H_

// Geocodificador: buscar una direccion escrita como la escribe un cubano,
// sin internet, sobre el indice FTS5 que construye
// tools/construir-indice-fts5.py (datos/direcciones.sqlitedb).
//
// Es la pieza que faltaba en la v1: la app buscaba por lugar (searchPlaces)
// y por calle (searchStreets), pero no por NUMERO. Este modulo anade el
// numero y el fallback por interseccion, que es como se dan las direcciones
// en Cuba («Calle 23 #456», «23 e/ 12 y 14»).
//
// Orden de `buscar()` (lo primero que casa, gana):
//   (a) «Calle X #123»            -> numero exacto de esa calle.
//   (b) «Calle X e/ A y B» y «Calle X entre A y B» (formato cubano)
//                                  -> punto medio entre los dos cruces de
//                                     X con A y con B; si solo hay un cruce,
//                                     ese cruce. «X esq. a Y» -> el cruce.
//   (c) nombre de calle solo     -> centro de la calle (indice FTS5).
//   (d) lugar                    -> delega en quien sepa buscar lugares
//                                  (en la app: MapWidget::searchPlaces, que
//                                  es PlaceIndex::search sobre
//                                  lugares.sqlitedb). Sin buscador de
//                                  lugares, este paso se salta.
//
// El modulo NO toca libmapa ni MainWindow ni MotorRutas: abre su propia
// base SQLite en solo lectura y se prueba solo con el test de consola.
// Subconjunto comun Qt 5.14 / Qt 6.x; comentarios en espanol con el PORQUE.
//
// Uso en la app (lo hara el coordinador en MainWindow):
//   Geocodificador geo(direccionesDb);
//   geo.setBuscadorLugares([mapa](const QString &t, int l) {
//       return mapa->searchPlaces(t, l);
//   });
//   const auto r = geo.buscar(QStringLiteral("Calle 23 #456"));

#include <QGeoCoordinate>
#include <QString>
#include <QVector>
#include <functional>

#include "libmapa/Places.h"

namespace navegacion {

//! Que es el resultado: numero de casa, cruce de dos calles, calle entera
//! (su centro) o lugar del indice de lugares.
enum class TipoResultado { Numero, Interseccion, Calle, Lugar };

//! Un resultado de `Geocodificador::buscar()`: que es, como se muestra y
//! donde cae. `calle` es el nombre tal como esta en el indice.
struct ResultadoGeocodificador {
    TipoResultado tipo = TipoResultado::Calle;
    QString texto;                 //!< Para mostrar («Calle 23 #456»).
    QGeoCoordinate posicion;       //!< Donde cae (valida si el resultado existe).
    QString calle;                 //!< Calle del resultado (vacio en Lugar).
    QString numero;                //!< Solo en Numero («456»).
    QString calleCruceA;           //!< Solo en Interseccion (la otra calle).
    QString calleCruceB;           //!< Solo en Interseccion (la segunda, si la hay).
};

//! Buscador de lugares que la app inyecta (MapWidget::searchPlaces).
using BuscadorLugares = std::function<QVector<libmapa::Place>(const QString &, int)>;

class Geocodificador {
public:
    //! \a direccionesDb es datos/direcciones.sqlitedb (indice FTS5).
    //! Si el fichero no existe o no tiene las tablas, listo() es false
    //! y error() dice por que; buscar() devuelve vacio.
    explicit Geocodificador(const QString &direccionesDb);
    ~Geocodificador();

    Geocodificador(const Geocodificador &) = delete;
    Geocodificador &operator=(const Geocodificador &) = delete;

    bool listo() const { return m_listo; }
    QString error() const { return m_error; }

    //! Buscador de lugares para el paso (d); vacio = se salta ese paso.
    void setBuscadorLugares(const BuscadorLugares &buscador) { m_lugares = buscador; }

    //! Busca \a texto en el orden (a)-(d) de la cabecera. Como mucho
    //! \a limite resultados; vacio si el texto esta vacio o no hay nada.
    QVector<ResultadoGeocodificador> buscar(const QString &texto, int limite = 10) const;

    //! Normalizacion: minusculas, sin tildes (la tilde de la ene tambien:
    //! 'n' queda 'n') y espacios simples. LA MISMA regla que
    //! PlaceIndex::normalize (libmapa) y que el constructor del indice
    //! en Python: indice y consulta tienen que normalizar igual o la
    //! busqueda por FTS5 no casa.
    static QString normalizar(const QString &texto);

private:
    struct Calle {
        qint64 id = 0;
        QString nombre;
        QGeoCoordinate centro;
    };

    //! Calles cuyo nombre casa con \a texto (FTS5, prefijo por palabra;
    //! las genericas —«calle», «avenida»...— son opcionales, como en
    //! StreetSearch: «calle obispo» encuentra «Obispo»).
    QVector<Calle> callesPara(const QString &texto, int limite) const;

    //! Cruces de las calles \a a y \a b (en cualquier orden).
    QVector<QGeoCoordinate> crucesEntre(qint64 a, qint64 b) const;

    QString m_dbRuta;
    QString m_conexion;            //!< Nombre unico de conexion SQLite.
    QString m_error;
    bool m_listo = false;
    BuscadorLugares m_lugares;     //!< Puede estar vacio (sin paso lugar).
};

} // namespace navegacion

#endif // NAVEGACIONCUBA_GEOCODIFICADOR_H_
