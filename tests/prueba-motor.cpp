// prueba-motor: verifica la ruta real Capitolio -> Aeropuerto T3 por el
// MISMO camino que usa la app (MapWidget + MotorRutas + Waypoints), sin GUI.
//
// Uso: QT_QPA_PLATFORM=offscreen ./prueba-motor [carpeta-datos]
// Sale con 0 si las rutas de coche y bici salen bien, 1 si alguna falla.

#include <QApplication>
#include <QCoreApplication>
#include <QDebug>
#include <QFile>
#include <QGeoCoordinate>
#include <QTextStream>

#include "libmapa/MapWidget.h"
#include "MotorRutas.h"
#include "TextoManiobras.h"
#include "Waypoints.h"

namespace {

QTextStream &salida()
{
    static QTextStream s(stdout);
    return s;
}

void imprimirRuta(const QString &titulo, const navegacion::RutaCalculada &r)
{
    if (!r.ok()) {
        salida() << titulo << ": ERROR: " << r.error << "\n";
        return;
    }
    int conNombre = 0;
    for (const libmapa::Maneuver &m : r.maniobras) {
        if (!m.street.isEmpty())
            ++conNombre;
    }
    salida() << titulo << ": distancia=" << QString::number(r.ruta.distanceM / 1000.0, 'f', 2)
             << " km duracion=" << QString::number(r.ruta.durationS / 60.0, 'f', 1)
             << " min maniobras=" << r.maniobras.size()
             << " (" << conNombre << " con nombre)"
             << " enganche=" << r.ruta.snapFromM << "+" << r.ruta.snapToM << " m"
             << " teselas=" << r.ruta.tiles << " nodos=" << r.ruta.nodes << "\n";
    // Tres maniobras de ejemplo con nombre de calle real (las primeras).
    int mostradas = 0;
    for (const libmapa::Maneuver &m : r.maniobras) {
        if (m.street.isEmpty())
            continue;
        salida() << "  ejemplo: a los " << QString::number(m.distanceM, 'f', 0) << " m"
                 << " (giro " << QString::number(m.turnAngleDeg, 'f', 0) << "°) "
                 << navegacion::textoManiobra(m)
                 << " [calle=" << m.street << "]\n";
        if (++mostradas >= 3)
            break;
    }
}

}  // namespace

int main(int argc, char *argv[])
{
    QApplication app(argc, argv);
    const QString datosDir = argc > 1
        ? QString::fromLocal8Bit(argv[1])
        : QStringLiteral("datos");

    libmapa::MapConfig cfg;
    cfg.dataDir = datosDir;
    cfg.initialCenter = QGeoCoordinate(23.1136, -82.3666);
    cfg.initialZoom = 13;
    cfg.autosaveFeatures = false;
    const QString lugaresDb = datosDir + QStringLiteral("/lugares.sqlitedb");
    if (QFile::exists(lugaresDb))
        cfg.placesDbFile = lugaresDb;

    libmapa::MapWidget mapa(cfg);
    salida() << "mapa listo=" << (mapa.isReady() ? "si" : "no")
             << " lugares=" << (mapa.hasPlaces() ? "si" : "no")
             << " overlay=" << (mapa.hasVectorOverlay() ? "si" : "no") << "\n";
    for (const QString &aviso : mapa.dataWarnings())
        salida() << "aviso: " << aviso << "\n";

    // Busqueda: lo mismo que usa la ventana (lugares si hay indice).
    const QVector<libmapa::Place> lugares = mapa.searchPlaces(QStringLiteral("Habana"), 3);
    salida() << "buscar 'Habana': " << lugares.size() << " resultados";
    if (!lugares.isEmpty())
        salida() << " primero=" << lugares.first().name << " (" << lugares.first().typeLabel() << ")";
    salida() << "\n";
    const QVector<libmapa::Street> calles = mapa.searchStreets(QStringLiteral("Industria"), 3);
    salida() << "buscar 'Industria': " << calles.size() << " resultados";
    if (!calles.isEmpty())
        salida() << " primera=" << calles.first().name << " (" << calles.first().typeLabel() << ")";
    salida() << "\n";

    const QGeoCoordinate capitolio(23.1353, -82.3597);
    const QGeoCoordinate aeropuertoT3(22.9886, -82.4089);

    navegacion::MotorRutas motor(&mapa);
    const navegacion::RutaCalculada coche =
        motor.ruta(capitolio, aeropuertoT3, libmapa::RouteProfile::Car);
    imprimirRuta(QStringLiteral("COCHE"), coche);
    const navegacion::RutaCalculada bici =
        motor.ruta(capitolio, aeropuertoT3, libmapa::RouteProfile::Bicycle);
    imprimirRuta(QStringLiteral("BICI"), bici);

    // Las tres maniobras juntas a la salida del Capitolio (cruce escalonado):
    // se muestran tal cual, sin fusionar.
    if (coche.ok() && coche.maniobras.size() > 3) {
        salida() << "COCHE maniobras 1-3 (salida del Capitolio):\n";
        for (int i = 1; i <= 3; ++i) {
            const libmapa::Maneuver &m = coche.maniobras.at(i);
            salida() << "  [" << i << "] a los " << QString::number(m.distanceM, 'f', 0)
                     << " m (giro " << QString::number(m.turnAngleDeg, 'f', 0) << "°) "
                     << navegacion::textoManiobra(m) << "\n";
        }
    }

    // Waypoints (Sprint 3): Capitolio -> punto intermedio -> T3, en coche.
    const QVector<QGeoCoordinate> puntos = {
        capitolio, QGeoCoordinate(23.0600, -82.3900), aeropuertoT3};
    navegacion::Waypoints waypoints;
    const navegacion::RutaCalculada conParada =
        waypoints.rutaConWaypoints(&mapa, puntos, libmapa::RouteProfile::Car);
    imprimirRuta(QStringLiteral("COCHE+PARADA"), conParada);
    if (conParada.ok()) {
        // Las maniobras concatenadas deben medir desde el inicio de la ruta
        // completa: distancias monotonas y la ultima (Arrive) junto al final.
        bool monotona = true;
        double anterior = -1.0;
        for (const libmapa::Maneuver &m : conParada.maniobras) {
            if (m.distanceM + 0.001 < anterior) {
                monotona = false;
                break;
            }
            anterior = m.distanceM;
        }
        const double ultima = conParada.maniobras.isEmpty()
            ? -1.0 : conParada.maniobras.last().distanceM;
        salida() << "COCHE+PARADA maniobras monotonas=" << (monotona ? "si" : "no")
                 << " ultima maniobra a los " << QString::number(ultima, 'f', 0)
                 << " m (ruta " << QString::number(conParada.ruta.distanceM, 'f', 0) << " m)\n";
    }

    return (coche.ok() && bici.ok()) ? 0 : 1;
}
