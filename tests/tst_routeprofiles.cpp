#include "tiles/MBTiles.h"
#include "vector/RoadGraph.h"
#include "vector/RoutePlanner.h"

#include <QFile>
#include <QtTest>

using namespace libmapa;

// Pruebas de los perfiles de ruta (Sprint 2). La red de prueba se dibuja con medidas
// conocidas en metros, como en tst_vectortiles::roadGraphRoutes (upstream): cada
// perfil tiene que elegir lo que le conviene, y el coche tiene que dar exactamente
// lo de antes (test a: el valor por defecto no cambia nada).
class TstRouteProfiles : public QObject
{
    Q_OBJECT

private slots:
    void carProfileUnchanged();     // (a) coche por defecto = coche explicito = numeros de antes
    void profileSpeeds();
    void bikeAvoidsBadSurface();    // (b) la bici rodea la tierra que el coche toma directo
    void bikeAvoidsPrimary();
    void bikePrefersBikeLane();
    void motoAvoidsTrack();
    void footUsesPathAndIgnoresOneway();
    void bikeBlockedByNoTag();
    void carRouteUnchangedOnRealData();
    void bikeRouteDiffersOnRealData();

private:
    QString habanaMbtiles() const
    {
        const QString p = QStringLiteral(NAVEGACION_DATOS_PATH) + QStringLiteral("/habana-centro.mbtiles");
        return QFile::exists(p) ? p : QString();
    }
};

namespace {

// Punto a (este, norte) metros de (23.0, -82.0): para dibujar redes de prueba con medidas conocidas.
QGeoCoordinate enMetros(double este, double norte)
{
    const double pi = 3.14159265358979323846;
    return QGeoCoordinate(23.0 + norte / 111320.0, -82.0 + este / (111320.0 * std::cos(23.0 * pi / 180.0)));
}

// Un tramo de vía con sus vértices en metros y sus atributos de perfil.
roadgraph::Segment via(const QString &clase, const QVector<QPointF> &pts, int sentido = 0, bool cerrada = false,
                       const QString &surface = QString(), const QString &bicycle = QString(),
                       const QString &foot = QString(), const QString &service = QString())
{
    roadgraph::Segment s;
    s.cls = clase;
    s.oneway = sentido;
    s.blocked = cerrada;
    s.surface = surface;
    s.bicycle = bicycle;
    s.foot = foot;
    s.service = service;
    for (const QPointF &p : pts)
        s.line.append(enMetros(p.x(), p.y()));
    return s;
}

} // namespace

// (a) El coche por defecto da los numeros de siempre: S(0,0) -> T(1000,0). Directo por una
// calle de 1000 m a 30 km/h: 120 s. Rodeando por una carretera principal de 1400 m (sube 200 m
// en calle, 1000 m de principal, baja 200 m en calle): ~108 s, mas rapido y mas largo.
void TstRouteProfiles::carProfileUnchanged()
{
    roadgraph::Graph g(23.0);   // sin perfil: el de siempre
    g.add({ via(QStringLiteral("minor"), { { 0, 0 }, { 500, 0 }, { 1000, 0 } }),
            via(QStringLiteral("minor"), { { 0, 0 }, { 0, 200 } }),
            via(QStringLiteral("primary"), { { 0, 200 }, { 500, 200 }, { 1000, 200 } }),
            via(QStringLiteral("minor"), { { 1000, 200 }, { 1000, 0 } }) });
    const RouteResult r = g.route(enMetros(0, 0), enMetros(1000, 0));
    QVERIFY2(r.ok(), qPrintable(r.error));
    QVERIFY2(qAbs(r.distanceM - 1400.0) < 20.0, qPrintable(QString::number(r.distanceM)));
    QVERIFY2(qAbs(r.durationS - 108.0) < 3.0, qPrintable(QString::number(r.durationS)));

    // El perfil Car explicito da EXACTAMENTE lo mismo que el valor por defecto.
    roadgraph::Graph gCar(23.0, RouteProfile::Car);
    gCar.add({ via(QStringLiteral("minor"), { { 0, 0 }, { 500, 0 }, { 1000, 0 } }),
               via(QStringLiteral("minor"), { { 0, 0 }, { 0, 200 } }),
               via(QStringLiteral("primary"), { { 0, 200 }, { 500, 200 }, { 1000, 200 } }),
               via(QStringLiteral("minor"), { { 1000, 200 }, { 1000, 0 } }) });
    const RouteResult rCar = gCar.route(enMetros(0, 0), enMetros(1000, 0));
    QVERIFY(rCar.ok());
    QCOMPARE(rCar.distanceM, r.distanceM);
    QCOMPARE(rCar.durationS, r.durationS);
    QCOMPARE(rCar.path.size(), r.path.size());
}

void TstRouteProfiles::profileSpeeds()
{
    QCOMPARE(roadgraph::carSpeedKmh(QStringLiteral("motorway")), 90.0);  // sin tocar
    QCOMPARE(roadgraph::carSpeedKmh(QStringLiteral("primary")), 60.0);
    QCOMPARE(roadgraph::carSpeedKmh(QStringLiteral("minor")), 30.0);
    QCOMPARE(roadgraph::carSpeedKmh(QStringLiteral("path")), 0.0);
    QCOMPARE(roadgraph::profileSpeedKmh(RouteProfile::Car, QStringLiteral("motorway")), 90.0);
    QCOMPARE(roadgraph::profileSpeedKmh(RouteProfile::Moto, QStringLiteral("primary")), 60.0);
    QCOMPARE(roadgraph::profileSpeedKmh(RouteProfile::Bicycle, QStringLiteral("motorway")), 0.0);
    QCOMPARE(roadgraph::profileSpeedKmh(RouteProfile::Bicycle, QStringLiteral("primary")), 18.0);
    QCOMPARE(roadgraph::profileSpeedKmh(RouteProfile::Bicycle, QStringLiteral("minor")), 15.0);
    QCOMPARE(roadgraph::profileSpeedKmh(RouteProfile::Bicycle, QStringLiteral("path")), 12.0);
    QCOMPARE(roadgraph::profileSpeedKmh(RouteProfile::Foot, QStringLiteral("motorway")), 0.0);
    QCOMPARE(roadgraph::profileSpeedKmh(RouteProfile::Foot, QStringLiteral("minor")), 5.0);
    QCOMPARE(roadgraph::profileSpeedKmh(RouteProfile::Foot, QStringLiteral("path")), 5.0);
}

// (b) Directo por calle de tierra de 1000 m, rodeo por calle asfaltada de 1400 m.
// Coche: directo 120 s, rodeo 168 s -> directo. Bici: directo 480 s (penalizada x2),
// rodeo 336 s -> rodea.
void TstRouteProfiles::bikeAvoidsBadSurface()
{
    const QVector<roadgraph::Segment> red = {
        via(QStringLiteral("minor"), { { 0, 0 }, { 1000, 0 } }, 0, false, QStringLiteral("unpaved")),
        via(QStringLiteral("minor"), { { 0, 0 }, { 0, 200 } }),
        via(QStringLiteral("minor"), { { 0, 200 }, { 1000, 200 } }),
        via(QStringLiteral("minor"), { { 1000, 200 }, { 1000, 0 } }),
    };
    roadgraph::Graph gCoche(23.0, RouteProfile::Car);
    gCoche.add(red);
    const RouteResult rCoche = gCoche.route(enMetros(0, 0), enMetros(1000, 0));
    QVERIFY(rCoche.ok());
    QVERIFY2(qAbs(rCoche.distanceM - 1000.0) < 20.0, qPrintable(QString::number(rCoche.distanceM)));

    roadgraph::Graph gBici(23.0, RouteProfile::Bicycle);
    gBici.add(red);
    const RouteResult rBici = gBici.route(enMetros(0, 0), enMetros(1000, 0));
    QVERIFY(rBici.ok());
    QVERIFY2(qAbs(rBici.distanceM - 1400.0) < 20.0, qPrintable(QString::number(rBici.distanceM)));
    QVERIFY(rBici.durationS > rCoche.durationS);   // la bici tarda mas, aunque rodee
}

// Directo por principal de 1000 m, rodeo por calle de 1400 m.
// Coche: directo 60 s -> directo. Bici: directo 500 s (principal x2,5), rodeo 336 s -> rodea.
void TstRouteProfiles::bikeAvoidsPrimary()
{
    const QVector<roadgraph::Segment> red = {
        via(QStringLiteral("primary"), { { 0, 0 }, { 1000, 0 } }),
        via(QStringLiteral("minor"), { { 0, 0 }, { 0, 200 } }),
        via(QStringLiteral("minor"), { { 0, 200 }, { 1000, 200 } }),
        via(QStringLiteral("minor"), { { 1000, 200 }, { 1000, 0 } }),
    };
    roadgraph::Graph gCoche(23.0, RouteProfile::Car);
    gCoche.add(red);
    QVERIFY(qAbs(gCoche.route(enMetros(0, 0), enMetros(1000, 0)).distanceM - 1000.0) < 20.0);

    roadgraph::Graph gBici(23.0, RouteProfile::Bicycle);
    gBici.add(red);
    const RouteResult rBici = gBici.route(enMetros(0, 0), enMetros(1000, 0));
    QVERIFY(rBici.ok());
    QVERIFY2(qAbs(rBici.distanceM - 1400.0) < 20.0, qPrintable(QString::number(rBici.distanceM)));
}

// Dos calles paralelas de 1000 m: una con carril bici, otra sin el. La bici tiene que
// coger la del carril (1000 m a 15 km/h con bonificacion x0,7: 168 s, no 240 s).
void TstRouteProfiles::bikePrefersBikeLane()
{
    roadgraph::Graph g(23.0, RouteProfile::Bicycle);
    g.add({ via(QStringLiteral("minor"), { { 0, 0 }, { 1000, 0 } }, 0, false, QString(), QStringLiteral("designated")),
            via(QStringLiteral("minor"), { { 0, 0 }, { 0, 200 } }),
            via(QStringLiteral("minor"), { { 0, 200 }, { 1000, 200 } }),
            via(QStringLiteral("minor"), { { 1000, 200 }, { 1000, 0 } }) });
    const RouteResult r = g.route(enMetros(0, 0), enMetros(1000, 0));
    QVERIFY(r.ok());
    QVERIFY2(qAbs(r.distanceM - 1000.0) < 20.0, qPrintable(QString::number(r.distanceM)));
    QVERIFY2(qAbs(r.durationS - 168.0) < 5.0, qPrintable(QString::number(r.durationS)));
}

// Directo por camino de 800 m, rodeo por calle de 2000 m.
// Coche: directo 192 s, rodeo 240 s -> directo. Moto: directo 384 s (camino x2),
// rodeo 240 s -> rodea.
void TstRouteProfiles::motoAvoidsTrack()
{
    const QVector<roadgraph::Segment> red = {
        via(QStringLiteral("track"), { { 0, 0 }, { 800, 0 } }),
        via(QStringLiteral("minor"), { { 0, 0 }, { 0, 600 } }),
        via(QStringLiteral("minor"), { { 0, 600 }, { 800, 600 } }),
        via(QStringLiteral("minor"), { { 800, 600 }, { 800, 0 } }),
    };
    roadgraph::Graph gCoche(23.0, RouteProfile::Car);
    gCoche.add(red);
    const RouteResult rCoche = gCoche.route(enMetros(0, 0), enMetros(800, 0));
    QVERIFY(rCoche.ok());
    QVERIFY2(qAbs(rCoche.distanceM - 800.0) < 20.0, qPrintable(QString::number(rCoche.distanceM)));

    roadgraph::Graph gMoto(23.0, RouteProfile::Moto);
    gMoto.add(red);
    const RouteResult rMoto = gMoto.route(enMetros(0, 0), enMetros(800, 0));
    QVERIFY(rMoto.ok());
    QVERIFY2(qAbs(rMoto.distanceM - 2000.0) < 20.0, qPrintable(QString::number(rMoto.distanceM)));
}

// Un sendero solo lo usa el pie (el coche no); y a pie el sentido unico no aplica:
// se puede ir en contra de una principal de sentido unico.
void TstRouteProfiles::footUsesPathAndIgnoresOneway()
{
    roadgraph::Graph gCoche(23.0, RouteProfile::Car);
    gCoche.add({ via(QStringLiteral("path"), { { 0, 0 }, { 1000, 0 } }) });
    QVERIFY(!gCoche.route(enMetros(0, 0), enMetros(1000, 0)).ok());

    roadgraph::Graph gPie(23.0, RouteProfile::Foot);
    gPie.add({ via(QStringLiteral("path"), { { 0, 0 }, { 1000, 0 } }) });
    const RouteResult r = gPie.route(enMetros(0, 0), enMetros(1000, 0));
    QVERIFY2(r.ok(), qPrintable(r.error));
    QVERIFY2(qAbs(r.distanceM - 1000.0) < 20.0, qPrintable(QString::number(r.distanceM)));
    QVERIFY2(qAbs(r.durationS - 720.0) < 10.0, qPrintable(QString::number(r.durationS)));   // 5 km/h

    roadgraph::Graph gPie2(23.0, RouteProfile::Foot);
    gPie2.add({ via(QStringLiteral("primary"), { { 0, 0 }, { 1000, 0 } }, 1) });   // sentido unico
    QVERIFY(gPie2.route(enMetros(1000, 0), enMetros(0, 0)).ok());                    // a pie, en contra vale
    roadgraph::Graph gCoche2(23.0, RouteProfile::Car);
    gCoche2.add({ via(QStringLiteral("primary"), { { 0, 0 }, { 1000, 0 } }, 1) });
    QVERIFY(!gCoche2.route(enMetros(1000, 0), enMetros(0, 0)).ok());                 // en coche, no
}

// Una calle con `bicycle=no` no sirve para la bici (y si es la unica via, no hay ruta),
// pero el coche la usa sin problema.
void TstRouteProfiles::bikeBlockedByNoTag()
{
    roadgraph::Graph gBici(23.0, RouteProfile::Bicycle);
    gBici.add({ via(QStringLiteral("minor"), { { 0, 0 }, { 1000, 0 } }, 0, false, QString(), QStringLiteral("no")) });
    QVERIFY(!gBici.route(enMetros(0, 0), enMetros(1000, 0)).ok());

    roadgraph::Graph gCoche(23.0, RouteProfile::Car);
    gCoche.add({ via(QStringLiteral("minor"), { { 0, 0 }, { 1000, 0 } }, 0, false, QString(), QStringLiteral("no")) });
    QVERIFY(gCoche.route(enMetros(0, 0), enMetros(1000, 0)).ok());
}

// (a, con datos reales) Capitolio -> Aeropuerto: el perfil por defecto y el Car
// explicito dan la misma ruta, al metro y al segundo.
void TstRouteProfiles::carRouteUnchangedOnRealData()
{
    const QString mbtiles = habanaMbtiles();
    if (mbtiles.isEmpty())
        QSKIP("Sin habana-centro.mbtiles: no hay datos reales para este test");
    QString error;
    const TileDataset ds = MBTiles::fromFile(mbtiles, QString(), &error);
    QVERIFY2(error.isEmpty(), qPrintable(error));
    QVERIFY(ds.vector);
    const QGeoCoordinate capitolio(23.1353, -82.3597), aeropuerto(22.9886, -82.4089);
    const RouteResult rDef = routeplanner::findRoute(ds, capitolio, aeropuerto);
    QVERIFY2(rDef.ok(), qPrintable(rDef.error));
    const RouteResult rCar = routeplanner::findRoute(ds, capitolio, aeropuerto, RouteProfile::Car);
    QVERIFY(rCar.ok());
    QCOMPARE(rCar.distanceM, rDef.distanceM);
    QCOMPARE(rCar.durationS, rDef.durationS);
    QCOMPARE(rCar.path.size(), rDef.path.size());
    qInfo() << "Coche Capitolio->Aeropuerto:" << rCar.distanceM << "m," << rCar.durationS << "s,"
            << rCar.path.size() << "puntos";
}

// (b, con datos reales) La misma ruta en bici tiene que costar distinto que en coche
// (mas tiempo, y otra distancia si el perfil la desvia).
void TstRouteProfiles::bikeRouteDiffersOnRealData()
{
    const QString mbtiles = habanaMbtiles();
    if (mbtiles.isEmpty())
        QSKIP("Sin habana-centro.mbtiles: no hay datos reales para este test");
    QString error;
    const TileDataset ds = MBTiles::fromFile(mbtiles, QString(), &error);
    QVERIFY2(error.isEmpty(), qPrintable(error));
    const QGeoCoordinate capitolio(23.1353, -82.3597), aeropuerto(22.9886, -82.4089);
    const RouteResult rCar = routeplanner::findRoute(ds, capitolio, aeropuerto, RouteProfile::Car);
    QVERIFY2(rCar.ok(), qPrintable(rCar.error));
    const RouteResult rBici = routeplanner::findRoute(ds, capitolio, aeropuerto, RouteProfile::Bicycle);
    QVERIFY2(rBici.ok(), qPrintable(rBici.error));
    qInfo() << "Bici Capitolio->Aeropuerto:" << rBici.distanceM << "m," << rBici.durationS << "s";
    QVERIFY2(rBici.durationS > rCar.durationS, "la bici tarda mas que el coche");
    QVERIFY2(qAbs(rBici.distanceM - rCar.distanceM) > 100.0 || qAbs(rBici.durationS - rCar.durationS) > 60.0,
             "el perfil bici cambia la ruta o el coste");
}

QTEST_MAIN(TstRouteProfiles)
#include "tst_routeprofiles.moc"
