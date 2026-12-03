#include "tiles/MBTiles.h"
#include "vector/ManeuverGenerator.h"
#include "vector/RoutePlanner.h"

#include <QFile>
#include <QtTest>

using namespace libmapa;

// Pruebas de las maniobras giro a giro (Sprint 1). La clasificacion de giros se prueba
// con trazados sinteticos de angulos conocidos y una calle fingida por tramo (test c);
// con datos reales se comprueba que salen Depart/Arrive y nombres de calle de verdad.
class TstRouteManeuvers : public QObject
{
    Q_OBJECT

private slots:
    void straightRoute();           // recto, una calle: solo Depart + Arrive
    void rightTurn();               // giro de 90 a la derecha, cambia la calle
    void leftTurn();                // giro de 90 a la izquierda
    void slightTurn();              // giro leve de 20 a la derecha
    void sharpTurn();               // giro cerrado de 150 a la izquierda
    void uTurn();                   // cambio de sentido en la misma calle
    void continueOnStreetChange();  // recto pero cambia el nombre: Continue
    void departArriveAlways();      // (d) Depart/Arrive siempre presentes
    void realRouteManeuvers();      // con datos reales: nombres de calle de verdad

private:
    QString habanaMbtiles() const
    {
        const QString p = QStringLiteral(NAVEGACION_DATOS_PATH) + QStringLiteral("/habana-centro.mbtiles");
        return QFile::exists(p) ? p : QString();
    }
};

namespace {

// Punto a (este, norte) metros de (23.0, -82.0).
QGeoCoordinate enMetros(double este, double norte)
{
    const double pi = 3.14159265358979323846;
    return QGeoCoordinate(23.0 + norte / 111320.0, -82.0 + este / (111320.0 * std::cos(23.0 * pi / 180.0)));
}

// Metros al este de (23.0, -82.0) de un punto (para decidir su calle fingida).
double esteDe(const QGeoCoordinate &p)
{
    const double pi = 3.14159265358979323846;
    return (p.longitude() + 82.0) * 111320.0 * std::cos(23.0 * pi / 180.0);
}

// Calle fingida: "Calle A" al oeste de `corte` m, "Calle B" al este.
std::function<QPair<QString, QString>(const QGeoCoordinate &)> calleCorta(double corte)
{
    return [corte](const QGeoCoordinate &p) {
        return esteDe(p) < corte ? QPair<QString, QString>{ QStringLiteral("Calle A"), QString() }
                                 : QPair<QString, QString>{ QStringLiteral("Calle B"), QString() };
    };
}

QString tipoNombre(ManeuverType t)
{
    switch (t) {
    case ManeuverType::Depart: return QStringLiteral("Depart");
    case ManeuverType::Continue: return QStringLiteral("Continue");
    case ManeuverType::TurnSlightLeft: return QStringLiteral("TurnSlightLeft");
    case ManeuverType::TurnLeft: return QStringLiteral("TurnLeft");
    case ManeuverType::TurnSharpLeft: return QStringLiteral("TurnSharpLeft");
    case ManeuverType::TurnSlightRight: return QStringLiteral("TurnSlightRight");
    case ManeuverType::TurnRight: return QStringLiteral("TurnRight");
    case ManeuverType::TurnSharpRight: return QStringLiteral("TurnSharpRight");
    case ManeuverType::UTurn: return QStringLiteral("UTurn");
    case ManeuverType::RoundaboutEnter: return QStringLiteral("RoundaboutEnter");
    case ManeuverType::RoundaboutExit: return QStringLiteral("RoundaboutExit");
    case ManeuverType::Arrive: return QStringLiteral("Arrive");
    }
    return QString();
}

} // namespace

void TstRouteManeuvers::straightRoute()
{
    const QVector<QGeoCoordinate> path = { enMetros(0, 0), enMetros(500, 0), enMetros(1000, 0) };
    const QVector<Maneuver> m = routeplanner::maneuversFromPath(path, calleCorta(2000.0));
    QCOMPARE(m.size(), 2);
    QCOMPARE(m[0].type, ManeuverType::Depart);
    QCOMPARE(m[0].street, QStringLiteral("Calle A"));
    QCOMPARE(m[0].distanceM, 0.0);
    QVERIFY2(qAbs(m[0].legLengthM - 1000.0) < 5.0, qPrintable(QString::number(m[0].legLengthM)));
    QCOMPARE(m[1].type, ManeuverType::Arrive);
    QVERIFY2(qAbs(m[1].distanceM - 1000.0) < 5.0, qPrintable(QString::number(m[1].distanceM)));
    QCOMPARE(m[1].legLengthM, 0.0);
}

// (c) Este y luego sur: giro de +90 (derecha), y cambia la calle en el cruce.
void TstRouteManeuvers::rightTurn()
{
    const QVector<QGeoCoordinate> path = { enMetros(0, 0), enMetros(500, 0), enMetros(500, -500) };
    const QVector<Maneuver> m = routeplanner::maneuversFromPath(path, calleCorta(500.0));
    QCOMPARE(m.size(), 3);
    QCOMPARE(m[0].type, ManeuverType::Depart);
    QCOMPARE(m[1].type, ManeuverType::TurnRight);
    QVERIFY2(qAbs(m[1].turnAngleDeg - 90.0) < 1.0, qPrintable(QString::number(m[1].turnAngleDeg)));
    QCOMPARE(m[1].street, QStringLiteral("Calle B"));
    QVERIFY2(qAbs(m[1].distanceM - 500.0) < 5.0, qPrintable(QString::number(m[1].distanceM)));
    QVERIFY2(qAbs(m[1].legLengthM - 500.0) < 5.0, qPrintable(QString::number(m[1].legLengthM)));
    QCOMPARE(m[2].type, ManeuverType::Arrive);
}

// Este y luego norte: giro de -90 (izquierda).
void TstRouteManeuvers::leftTurn()
{
    const QVector<QGeoCoordinate> path = { enMetros(0, 0), enMetros(500, 0), enMetros(500, 500) };
    const QVector<Maneuver> m = routeplanner::maneuversFromPath(path, calleCorta(500.0));
    QCOMPARE(m.size(), 3);
    QCOMPARE(m[1].type, ManeuverType::TurnLeft);
    QVERIFY2(qAbs(m[1].turnAngleDeg + 90.0) < 1.0, qPrintable(QString::number(m[1].turnAngleDeg)));
    QCOMPARE(m[1].street, QStringLiteral("Calle B"));
}

// Este y luego rumbo 110 (20 a la derecha): giro leve.
void TstRouteManeuvers::slightTurn()
{
    const QVector<QGeoCoordinate> path = { enMetros(0, 0), enMetros(500, 0), enMetros(970, -171) };
    const QVector<Maneuver> m = routeplanner::maneuversFromPath(path, calleCorta(500.0));
    QCOMPARE(m.size(), 3);
    QCOMPARE(m[1].type, ManeuverType::TurnSlightRight);
    QVERIFY2(qAbs(m[1].turnAngleDeg - 20.0) < 2.0, qPrintable(QString::number(m[1].turnAngleDeg)));
}

// Este y luego rumbo -60 (150 a la izquierda): giro cerrado.
void TstRouteManeuvers::sharpTurn()
{
    const QVector<QGeoCoordinate> path = { enMetros(0, 0), enMetros(500, 0), enMetros(67, 250) };
    const QVector<Maneuver> m = routeplanner::maneuversFromPath(path, calleCorta(500.0));
    QCOMPARE(m.size(), 3);
    QCOMPARE(m[1].type, ManeuverType::TurnSharpLeft);
    QVERIFY2(qAbs(m[1].turnAngleDeg + 150.0) < 2.0, qPrintable(QString::number(m[1].turnAngleDeg)));
}

// Este 500 m y vuelta por la misma calle: cambio de sentido, aunque no cambie el nombre.
void TstRouteManeuvers::uTurn()
{
    const QVector<QGeoCoordinate> path = { enMetros(0, 0), enMetros(500, 0), enMetros(0, 0) };
    const QVector<Maneuver> m = routeplanner::maneuversFromPath(path, calleCorta(2000.0));
    QCOMPARE(m.size(), 3);
    QCOMPARE(m[1].type, ManeuverType::UTurn);
    QVERIFY2(qAbs(std::fabs(m[1].turnAngleDeg) - 180.0) < 1.0, qPrintable(QString::number(m[1].turnAngleDeg)));
    QVERIFY2(qAbs(m[1].distanceM - 500.0) < 5.0, qPrintable(QString::number(m[1].distanceM)));
}

// Recto pero cambia el nombre a mitad: Continue con la calle nueva.
void TstRouteManeuvers::continueOnStreetChange()
{
    const QVector<QGeoCoordinate> path = { enMetros(0, 0), enMetros(500, 0), enMetros(1000, 0) };
    const QVector<Maneuver> m = routeplanner::maneuversFromPath(path, calleCorta(500.0));
    QCOMPARE(m.size(), 3);
    QCOMPARE(m[1].type, ManeuverType::Continue);
    QVERIFY2(qAbs(m[1].turnAngleDeg) < 1.0, qPrintable(QString::number(m[1].turnAngleDeg)));
    QCOMPARE(m[1].street, QStringLiteral("Calle B"));
}

// (d) Hasta con dos puntos hay Depart y Arrive; y sin trazado no hay nada que decir.
void TstRouteManeuvers::departArriveAlways()
{
    const QVector<Maneuver> m = routeplanner::maneuversFromPath({ enMetros(0, 0), enMetros(100, 0) },
                                                                 calleCorta(2000.0));
    QCOMPARE(m.size(), 2);
    QCOMPARE(m[0].type, ManeuverType::Depart);
    QCOMPARE(m[1].type, ManeuverType::Arrive);
    QVERIFY(routeplanner::maneuversFromPath({}, calleCorta(2000.0)).isEmpty());
    QVERIFY(routeplanner::maneuversFromPath({ enMetros(0, 0) }, calleCorta(2000.0)).isEmpty());
}

// Con datos reales: Capitolio -> Aeropuerto en coche. Depart primero, Arrive ultimo,
// distancias crecientes, y al menos una calle con nombre de verdad.
void TstRouteManeuvers::realRouteManeuvers()
{
    const QString mbtiles = habanaMbtiles();
    if (mbtiles.isEmpty())
        QSKIP("Sin habana-centro.mbtiles: no hay datos reales para este test");
    QString error;
    const TileDataset ds = MBTiles::fromFile(mbtiles, QString(), &error);
    QVERIFY2(error.isEmpty(), qPrintable(error));
    const QGeoCoordinate capitolio(23.1353, -82.3597), aeropuerto(22.9886, -82.4089);
    const RouteResult r = routeplanner::findRoute(ds, capitolio, aeropuerto, RouteProfile::Car);
    QVERIFY2(r.ok(), qPrintable(r.error));
    const QVector<Maneuver> m = routeplanner::maneuvers(ds, r);
    QVERIFY(m.size() >= 2);
    QCOMPARE(m.first().type, ManeuverType::Depart);
    QCOMPARE(m.last().type, ManeuverType::Arrive);
    // La distancia de la ultima maniobra es la del trazado en haversine; la de la ruta
    // es la del grafo en equirectangular (111320 m/grado): difieren ~0,1 % en 21 km.
    QVERIFY2(qAbs(m.last().distanceM - r.distanceM) < 100.0,
             qPrintable(QString::number(m.last().distanceM) + " vs " + QString::number(r.distanceM)));
    double sumaTramos = 0.0;
    int conNombre = 0;
    for (int i = 0; i < m.size(); ++i) {
        if (!m[i].street.isEmpty())
            ++conNombre;
        if (i > 0)
            QVERIFY(m[i].distanceM >= m[i - 1].distanceM);
        sumaTramos += m[i].legLengthM;
    }
    QVERIFY2(qAbs(sumaTramos - m.last().distanceM) < 1.0, qPrintable(QString::number(sumaTramos)));
    QVERIFY2(conNombre > 0, "ninguna maniobra con nombre de calle");
    qInfo() << "Maniobras Capitolio->Aeropuerto:" << m.size() << "con nombre:" << conNombre;
    for (int i = 0; i < qMin(3, m.size()); ++i)
        qInfo() << "  " << tipoNombre(m[i].type) << "a los" << qRound(m[i].distanceM) << "m:"
                << m[i].street << "giro" << qRound(m[i].turnAngleDeg) << "grados";
}

QTEST_MAIN(TstRouteManeuvers)
#include "tst_routemaneuvers.moc"
