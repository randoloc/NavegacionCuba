#include "libmapa/MapWidget.h"
#include "tiles/MBTiles.h"
#include "tiles/TileDataset.h"

#include <QFile>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QTemporaryDir>
#include <QtTest>

using namespace libmapa;

// Pruebas de la API publica del widget (Sprint 1 + 2): MapWidget::findRoute con
// perfil y MapWidget::routeManeuvers, contra el extracto real de La Habana.
// Corre con QT_QPA_PLATFORM=offscreen (como tst_mapwidget upstream).
class TstMapWidgetRoutes : public QObject
{
    Q_OBJECT

private slots:
    void initTestCase();
    void findRouteDefaultIsCar();
    void findRouteBikeDiffers();
    void routeManeuversThroughWidget();

private:
    QString m_mbtiles;
    QString m_jsonPath;
    QTemporaryDir m_tmp;
};

void TstMapWidgetRoutes::initTestCase()
{
    QVERIFY(m_tmp.isValid());
    m_mbtiles = QStringLiteral(NAVEGACION_DATOS_PATH) + QStringLiteral("/habana-centro.mbtiles");
    if (!QFile::exists(m_mbtiles))
        QSKIP("Sin habana-centro.mbtiles: no hay datos reales para este test");

    // datasets.json con el extracto como base vectorial (igual que lo haria la app):
    // el descriptor sale de MBTiles::fromFile, que detecta el layout y lo vectorial.
    QString error;
    TileDataset d = MBTiles::fromFile(m_mbtiles, QStringLiteral("habana"), &error);
    QVERIFY2(error.isEmpty(), qPrintable(error));
    QVERIFY(d.vector);
    d.displayName = QStringLiteral("Habana centro (prueba)");
    QJsonArray arr;
    arr.append(d.toJson());
    QJsonObject root;
    root[QStringLiteral("version")] = 1;
    root[QStringLiteral("datasets")] = arr;
    m_jsonPath = m_tmp.filePath(QStringLiteral("datasets.json"));
    QFile f(m_jsonPath);
    QVERIFY(f.open(QIODevice::WriteOnly));
    f.write(QJsonDocument(root).toJson());
}

static MapWidget *nuevoWidget(const QString &json)
{
    MapConfig cfg;
    cfg.datasetsFile = json;
    cfg.initialCenter = QGeoCoordinate(23.1353, -82.3597);   // Capitolio
    cfg.initialZoom = 14;
    cfg.cacheMiB = 32;
    cfg.debounceMs = 0;
    return new MapWidget(cfg);
}

void TstMapWidgetRoutes::findRouteDefaultIsCar()
{
    QScopedPointer<MapWidget> w(nuevoWidget(m_jsonPath));
    QVERIFY2(w->isReady(), qPrintable(w->lastError()));
    const QGeoCoordinate capitolio(23.1353, -82.3597), aeropuerto(22.9886, -82.4089);
    const RouteResult rDef = w->findRoute(capitolio, aeropuerto);
    QVERIFY2(rDef.ok(), qPrintable(rDef.error));
    const RouteResult rCar = w->findRoute(capitolio, aeropuerto, RouteProfile::Car);
    QVERIFY(rCar.ok());
    QCOMPARE(rCar.distanceM, rDef.distanceM);
    QCOMPARE(rCar.durationS, rDef.durationS);
    QCOMPARE(rCar.path.size(), rDef.path.size());
}

void TstMapWidgetRoutes::findRouteBikeDiffers()
{
    QScopedPointer<MapWidget> w(nuevoWidget(m_jsonPath));
    QVERIFY2(w->isReady(), qPrintable(w->lastError()));
    const QGeoCoordinate capitolio(23.1353, -82.3597), aeropuerto(22.9886, -82.4089);
    const RouteResult rCar = w->findRoute(capitolio, aeropuerto, RouteProfile::Car);
    QVERIFY2(rCar.ok(), qPrintable(rCar.error));
    const RouteResult rBici = w->findRoute(capitolio, aeropuerto, RouteProfile::Bicycle);
    QVERIFY2(rBici.ok(), qPrintable(rBici.error));
    QVERIFY2(rBici.durationS > rCar.durationS, "la bici tarda mas que el coche");
    qInfo() << "Widget: coche" << rCar.distanceM << "m" << rCar.durationS << "s; bici"
            << rBici.distanceM << "m" << rBici.durationS << "s";
}

void TstMapWidgetRoutes::routeManeuversThroughWidget()
{
    QScopedPointer<MapWidget> w(nuevoWidget(m_jsonPath));
    QVERIFY2(w->isReady(), qPrintable(w->lastError()));
    const QGeoCoordinate capitolio(23.1353, -82.3597), aeropuerto(22.9886, -82.4089);
    const RouteResult r = w->findRoute(capitolio, aeropuerto);
    QVERIFY2(r.ok(), qPrintable(r.error));
    const QVector<Maneuver> m = w->routeManeuvers(r);
    QVERIFY(m.size() >= 2);
    QCOMPARE(m.first().type, ManeuverType::Depart);
    QCOMPARE(m.last().type, ManeuverType::Arrive);
    int conNombre = 0;
    for (const Maneuver &man : m)
        if (!man.street.isEmpty())
            ++conNombre;
    QVERIFY2(conNombre > 0, "ninguna maniobra con nombre de calle");
    qInfo() << "Widget: maniobras" << m.size() << "con nombre:" << conNombre;
    // Sin ruta no hay maniobras (y no rompe).
    QVERIFY(w->routeManeuvers(RouteResult()).isEmpty());
}

QTEST_MAIN(TstMapWidgetRoutes)
#include "tst_mapwidget_routes.moc"
