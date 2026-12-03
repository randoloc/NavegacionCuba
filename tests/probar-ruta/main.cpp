// probar-ruta: verifica con datos reales la ruta Capitolio -> Aeropuerto Jose Marti T3
// en coche y en bici, con sus maniobras. Uso:
//   probar-ruta [mbtiles]
// Sin argumento usa habana-centro.mbtiles (extracto de prueba, 5 MB); con el fichero
// completo (cuba-osm-z16.mbtiles) la ruta es la misma, con mas teselas alrededor.
//
// No depende de la app: compila solo el nucleo de libmapa (ver probar-ruta.pro).
#include "geo/WebMercator.h"
#include "tiles/MBTiles.h"
#include "tiles/RMapsTileSource.h"
#include "vector/ManeuverGenerator.h"
#include "vector/MvtTile.h"
#include "vector/RoadGraph.h"
#include "vector/RoutePlanner.h"

#include <QCoreApplication>
#include <QElapsedTimer>
#include <QSet>
#include <QTextStream>
#include <QtMath>

#include <algorithm>
#include <cmath>

using namespace libmapa;

namespace {

QTextStream &out()
{
    static QTextStream s(stdout, QIODevice::WriteOnly);
    return s;
}

QString tipoManiobra(ManeuverType t)
{
    switch (t) {
    case ManeuverType::Depart: return QStringLiteral("Salida");
    case ManeuverType::Continue: return QStringLiteral("Seguir");
    case ManeuverType::TurnSlightLeft: return QStringLiteral("Giro leve a la izquierda");
    case ManeuverType::TurnLeft: return QStringLiteral("Giro a la izquierda");
    case ManeuverType::TurnSharpLeft: return QStringLiteral("Giro cerrado a la izquierda");
    case ManeuverType::TurnSlightRight: return QStringLiteral("Giro leve a la derecha");
    case ManeuverType::TurnRight: return QStringLiteral("Giro a la derecha");
    case ManeuverType::TurnSharpRight: return QStringLiteral("Giro cerrado a la derecha");
    case ManeuverType::UTurn: return QStringLiteral("Cambio de sentido");
    case ManeuverType::RoundaboutEnter: return QStringLiteral("Entrada a rotonda");
    case ManeuverType::RoundaboutExit: return QStringLiteral("Salida de rotonda");
    case ManeuverType::Arrive: return QStringLiteral("Llegada");
    }
    return QStringLiteral("?");
}

QString minutos(double segundos)
{
    const int m = int(segundos / 60.0 + 0.5);
    return QString::number(m / 60) + QStringLiteral(" h ") + QString::number(m % 60)
           + QStringLiteral(" min");
}

// Inventario de claves de la capa `transportation` en las teselas del rectangulo de
// la ruta: dice que atributos trae el dato de verdad (surface? bicycle? junction?).
void inventarioClaves(const TileDataset &ds, const QGeoCoordinate &from, const QGeoCoordinate &to)
{
    const int z = qBound(ds.minZoom, 14, ds.maxZoom);
    const double n = double(1 << z);
    const auto tx = [&](double lon) { return int(std::floor((lon + 180.0) / 360.0 * n)); };
    const auto ty = [&](double lat) {
        const double rad = qDegreesToRadians(WebMercator::clampLatitude(lat));
        return int(std::floor((1.0 - std::asinh(std::tan(rad)) / 3.14159265358979323846) / 2.0 * n));
    };
    const int x0 = qMax(0, qMin(tx(from.longitude()), tx(to.longitude())) - 1);
    const int x1 = qMin(int(n) - 1, qMax(tx(from.longitude()), tx(to.longitude())) + 1);
    const int y0 = qMax(0, qMin(ty(from.latitude()), ty(to.latitude())) - 1);
    const int y1 = qMin(int(n) - 1, qMax(ty(from.latitude()), ty(to.latitude())) + 1);
    TileDataset conn = ds;
    conn.id = QStringLiteral("inventario:") + ds.filePath;
    RMapsTileSource src(conn);
    if (!src.open()) {
        out() << "  (no se pudo abrir para el inventario)\n";
        return;
    }
    QSet<QString> claves;
    QHash<QString, int> conClave;
    int entidades = 0, teselas = 0;
    const QStringList soloVias{ QLatin1String(roadgraph::kLayer) };
    for (int y = y0; y <= y1; ++y) {
        const QHash<TileKey, QByteArray> fila = src.fetchRange(z, x0, x1, y, y);
        for (auto it = fila.constBegin(); it != fila.constEnd(); ++it) {
            mvt::Tile tile;
            if (it.value().isEmpty() || !mvt::decode(it.value(), &tile, nullptr, soloVias))
                continue;
            ++teselas;
            const mvt::Layer *layer = tile.layer(QLatin1String(roadgraph::kLayer));
            if (!layer)
                continue;
            for (const QString &k : layer->keys)
                claves.insert(k);
            for (const mvt::Feature &f : layer->features) {
                ++entidades;
                for (const QString &k : layer->keys)
                    if (layer->value(f, k).isValid())
                        conClave[k] += 1;
            }
        }
    }
    out() << "  Teselas con transportation: " << teselas << ", entidades: " << entidades << "\n";
    out() << "  Claves de la capa: " << QStringList(claves.values()).join(QStringLiteral(", ")) << "\n";
    for (const QString &k : { QStringLiteral("surface"), QStringLiteral("bicycle"), QStringLiteral("foot"),
                              QStringLiteral("service"), QStringLiteral("toll"), QStringLiteral("ramp"),
                              QStringLiteral("junction"), QStringLiteral("oneway"), QStringLiteral("access") })
        out() << "    " << k << ": " << conClave.value(k, 0) << " entidades\n";
}

void muestraRuta(const TileDataset &ds, const QGeoCoordinate &from, const QGeoCoordinate &to,
                 RouteProfile perfil, const QString &nombre)
{
    QElapsedTimer tm;
    tm.start();
    const RouteResult r = routeplanner::findRoute(ds, from, to, perfil);
    const qint64 ms = tm.elapsed();
    out() << "--- " << nombre << " (" << ms << " ms, " << r.tiles << " teselas, " << r.nodes << " nodos)\n";
    if (!r.ok()) {
        out() << "  SIN RUTA: " << r.error << "\n";
        return;
    }
    out() << "  Distancia: " << QString::number(r.distanceM / 1000.0, 'f', 2) << " km"
          << "  Duracion estimada: " << minutos(r.durationS)
          << "  (enganche " << qRound(r.snapFromM) << " m + " << qRound(r.snapToM) << " m)\n";
    out() << "  Por tipo de via:";
    for (const auto &c : r.byClass)
        out() << " " << c.first << " " << QString::number(c.second / 1000.0, 'f', 2) << " km;";
    out() << "\n";
    const QVector<Maneuver> m = routeplanner::maneuvers(ds, r);
    out() << "  Maniobras: " << m.size() << "\n";
    const int ejemplos = qMin(3, m.size());
    for (int i = 0; i < ejemplos; ++i) {
        const Maneuver &man = m[i];
        out() << "    [" << i << "] " << tipoManiobra(man.type) << " a los "
              << qRound(man.distanceM) << " m";
        if (man.turnAngleDeg != 0.0)
            out() << " (giro " << qRound(man.turnAngleDeg) << " grados)";
        if (!man.street.isEmpty())
            out() << " por " << man.street;
        if (!man.ref.isEmpty())
            out() << " (" << man.ref << ")";
        out() << " | tramo siguiente " << qRound(man.legLengthM) << " m\n";
    }
    if (m.size() > ejemplos)
        out() << "    ... y " << (m.size() - ejemplos) << " mas; la ultima es "
              << tipoManiobra(m.last().type) << " a los " << qRound(m.last().distanceM) << " m\n";
    int conNombre = 0;
    for (int i = 0; i < m.size() && conNombre < 3; ++i) {
        const Maneuver &man = m[i];
        if (man.street.isEmpty())
            continue;
        ++conNombre;
        out() << "    [nombre " << conNombre << "] " << tipoManiobra(man.type) << " a los "
              << qRound(man.distanceM) << " m";
        if (man.turnAngleDeg != 0.0)
            out() << " (giro " << qRound(man.turnAngleDeg) << " grados)";
        out() << " por " << man.street;
        if (!man.ref.isEmpty())
            out() << " (" << man.ref << ")";
        out() << " | tramo siguiente " << qRound(man.legLengthM) << " m\n";
    }
}

} // namespace

int main(int argc, char **argv)
{
    QCoreApplication app(argc, argv);
    const QString mbtiles = argc > 1 ? QString::fromLocal8Bit(argv[1])
                                     : QStringLiteral(NAVEGACION_DATOS_PATH)
                                           + QStringLiteral("/habana-centro.mbtiles");
    QString error;
    const TileDataset ds = MBTiles::fromFile(mbtiles, QString(), &error);
    if (!error.isEmpty() || !ds.isValid()) {
        out() << "No se puede usar " << mbtiles << ": " << error << "\n";
        return 1;
    }
    out() << ds.displayName << ": z" << ds.minZoom << "-" << ds.maxZoom
          << (ds.vector ? ", vectorial (MVT)\n" : ", raster (no sirve)\n");
    if (!ds.vector)
        return 1;

    // Capitolio (23.1353, -82.3597) -> Aeropuerto Jose Marti T3 (22.9886, -82.4089).
    const QGeoCoordinate capitolio(23.1353, -82.3597), aeropuerto(22.9886, -82.4089);
    out() << "Capitolio -> Aeropuerto Jose Marti T3\n";
    muestraRuta(ds, capitolio, aeropuerto, RouteProfile::Car, QStringLiteral("Coche"));
    muestraRuta(ds, capitolio, aeropuerto, RouteProfile::Bicycle, QStringLiteral("Bicicleta"));
    muestraRuta(ds, capitolio, aeropuerto, RouteProfile::Foot, QStringLiteral("A pie"));
    out() << "--- Inventario de claves de la capa transportation (rectangulo de la ruta)\n";
    inventarioClaves(ds, capitolio, aeropuerto);
    return 0;
}
