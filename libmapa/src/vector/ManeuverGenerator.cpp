#include "vector/ManeuverGenerator.h"

#include "geo/WebMercator.h"
#include "tiles/RMapsTileSource.h"
#include "vector/MvtTile.h"
#include "vector/StreetSearch.h"

#include <QtMath>

#include <algorithm>
#include <cmath>
#include <limits>

namespace libmapa {
namespace routeplanner {

namespace {

const double kPi = 3.14159265358979323846;

//! Ángulo (grados) a partir del cual un giro deja de ser «seguir recto».
const double kStraightDeg = 15.0;
//! Hasta aquí el giro es leve; a partir de aquí, normal.
const double kSlightDeg = 60.0;
//! Hasta aquí el giro es normal; a partir de aquí, cerrado.
const double kNormalDeg = 140.0;
//! Hasta aquí el giro es cerrado; a partir de aquí, cambio de sentido.
const double kSharpDeg = 170.0;
//! Un giro de al menos esto en un cruce parte la maniobra aunque no cambie la calle:
//! una calle que dobla 90º en un cruce es una decisión, no una curva.
const double kSplitDeg = 60.0;
//! Distancia mínima (m) para medir un rumbo: con menos, el ruido de los vértices
//! (las teselas redondean a ~0,6 m) falsea el ángulo del giro.
const double kMinBearingM = 15.0;
//! Distancia máxima (m) del trazado a la calle con nombre: cubre la soldadura de
//! vértices del grafo (hasta 4 m) y el redondeo de la tesela.
const double kNameTolM = 20.0;

// Diferencia de rumbos en (-180, 180]: > 0 es girar a la derecha (el azimut crece en
// sentido horario desde el norte).
double anguloGiro(double rumboAntes, double rumboDespues)
{
    double a = rumboDespues - rumboAntes;
    while (a > 180.0)
        a -= 360.0;
    while (a <= -180.0)
        a += 360.0;
    return a;
}

// Tipo de maniobra para un ángulo de giro (positivo = derecha).
ManeuverType clasifica(double anguloDeg)
{
    const double a = std::fabs(anguloDeg);
    if (a < kStraightDeg)
        return ManeuverType::Continue;
    if (a < kSlightDeg)
        return anguloDeg > 0.0 ? ManeuverType::TurnSlightRight : ManeuverType::TurnSlightLeft;
    if (a < kNormalDeg)
        return anguloDeg > 0.0 ? ManeuverType::TurnRight : ManeuverType::TurnLeft;
    if (a < kSharpDeg)
        return anguloDeg > 0.0 ? ManeuverType::TurnSharpRight : ManeuverType::TurnSharpLeft;
    return ManeuverType::UTurn;
}

// Rumbo del trazado al llegar al vértice \a j: se mide desde el punto que queda al
// menos kMinBearingM antes (no desde el vértice anterior, que puede estar a 1 m).
double rumboAntes(const QVector<QGeoCoordinate> &path, const QVector<double> &acum, int j)
{
    double queda = kMinBearingM;
    int i = j;
    while (i > 0 && queda > 0.0) {
        queda -= acum[i] - acum[i - 1];
        --i;
    }
    return path[i].azimuthTo(path[j]);
}

// Rumbo del trazado al salir del vértice \a j (simétrico al anterior).
double rumboDespues(const QVector<QGeoCoordinate> &path, const QVector<double> &acum, int j)
{
    double queda = kMinBearingM;
    int i = j;
    const int n = path.size();
    while (i + 1 < n && queda > 0.0) {
        queda -= acum[i + 1] - acum[i];
        ++i;
    }
    return path[j].azimuthTo(path[i]);
}

// Distancia (m) de un punto a una polilínea, en proyección local equirectangular.
double distAPolilinea(const QGeoCoordinate &p, const QVector<QGeoCoordinate> &l)
{
    const double k = 111320.0;
    const double cosL = std::cos(p.latitude() * kPi / 180.0);
    const double px = 0.0, py = 0.0;
    double best = std::numeric_limits<double>::infinity();
    for (int i = 0; i + 1 < l.size(); ++i) {
        const double ax = (l[i].longitude() - p.longitude()) * k * cosL;
        const double ay = (l[i].latitude() - p.latitude()) * k;
        const double bx = (l[i + 1].longitude() - p.longitude()) * k * cosL;
        const double by = (l[i + 1].latitude() - p.latitude()) * k;
        const double dx = bx - ax, dy = by - ay;
        const double len2 = dx * dx + dy * dy;
        double t = len2 > 0.0 ? (-ax * dx - ay * dy) / len2 : 0.0;
        t = std::max(0.0, std::min(1.0, t));
        best = std::min(best, std::hypot(ax + t * dx - px, ay + t * dy - py));
    }
    if (l.size() == 1)
        best = p.distanceTo(l[0]);
    return best;
}

} // namespace

QVector<Maneuver> maneuversFromPath(const QVector<QGeoCoordinate> &path,
                                    const std::function<QPair<QString, QString>(const QGeoCoordinate &)> &streetAt)
{
    QVector<Maneuver> out;
    const int n = path.size();
    if (n < 2)
        return out;

    // Longitud de cada tramo y distancia acumulada hasta cada vértice.
    QVector<double> acum(n, 0.0);
    for (int i = 1; i < n; ++i)
        acum[i] = acum[i - 1] + path[i - 1].distanceTo(path[i]);

    // Calle de cada tramo (por su punto medio: lejos del cruce, el tramo es inequívoco).
    QVector<QPair<QString, QString>> calle(n - 1);
    for (int i = 0; i + 1 < n; ++i) {
        const QGeoCoordinate medio(path[i].latitude() + 0.5 * (path[i + 1].latitude() - path[i].latitude()),
                                   path[i].longitude() + 0.5 * (path[i + 1].longitude() - path[i].longitude()));
        calle[i] = streetAt ? streetAt(medio) : QPair<QString, QString>();
    }

    // Vértices donde hay maniobra: el origen, cada cambio de calle, cada giro fuerte
    // en un cruce aunque la calle no cambie, y el destino.
    QVector<int> vertices{ 0 };
    for (int j = 1; j + 1 < n; ++j) {
        const bool cambiaCalle = calle[j] != calle[j - 1];
        const double angulo = anguloGiro(rumboAntes(path, acum, j), rumboDespues(path, acum, j));
        if (cambiaCalle || std::fabs(angulo) >= kSplitDeg)
            vertices.append(j);
    }
    vertices.append(n - 1);

    for (int k = 0; k < vertices.size(); ++k) {
        const int j = vertices[k];
        Maneuver m;
        m.position = path[j];
        m.distanceM = acum[j];
        m.legLengthM = (k + 1 < vertices.size()) ? acum[vertices[k + 1]] - acum[j] : 0.0;
        if (k == 0) {
            m.type = ManeuverType::Depart;
            m.street = calle[0].first;
            m.ref = calle[0].second;
        } else if (k == vertices.size() - 1) {
            m.type = ManeuverType::Arrive;
            m.street = QString();
            m.ref = QString();
        } else {
            m.turnAngleDeg = anguloGiro(rumboAntes(path, acum, j), rumboDespues(path, acum, j));
            m.type = clasifica(m.turnAngleDeg);
            m.street = calle[j].first;
            m.ref = calle[j].second;
        }
        out.append(m);
    }
    return out;
}

namespace {

// Índice de calles con nombre por tesela, para buscar la calle de un punto sin
// recorrer todas las de la ruta.
struct IndiceNombres
{
    int z = 14;
    double refLat = 0.0;
    QHash<TileKey, QVector<streetsearch::Segment>> porTesela;

    // Tesela (x, y) de un punto, a zoom z.
    void teselaDe(const QGeoCoordinate &p, int *x, int *y) const
    {
        const double n = double(1 << z);
        *x = int(std::floor((p.longitude() + 180.0) / 360.0 * n));
        const double rad = qDegreesToRadians(WebMercator::clampLatitude(p.latitude()));
        *y = int(std::floor((1.0 - std::asinh(std::tan(rad)) / kPi) / 2.0 * n));
    }

    // Calle (nombre, ref) más cercana al punto, hasta kNameTolM; vacía si no hay ninguna.
    QPair<QString, QString> calleEn(const QGeoCoordinate &p) const
    {
        int tx = 0, ty = 0;
        teselaDe(p, &tx, &ty);
        QPair<QString, QString> mejor;
        double mejorD = kNameTolM;
        for (int dx = -1; dx <= 1; ++dx)
            for (int dy = -1; dy <= 1; ++dy) {
                const auto it = porTesela.constFind(TileKey{ z, tx + dx, ty + dy });
                if (it == porTesela.constEnd())
                    continue;
                for (const streetsearch::Segment &s : it.value()) {
                    const double d = distAPolilinea(p, s.line);
                    if (d < mejorD) {
                        mejorD = d;
                        mejor = { s.name, s.ref };
                    }
                }
            }
        return mejor;
    }
};

} // namespace

QVector<Maneuver> maneuvers(const TileDataset &dataset, const RouteResult &route,
                            const std::function<bool(int, int)> &progress)
{
    QVector<Maneuver> out;
    if (!route.ok() || !dataset.vector)
        return out;
    const int z = qBound(dataset.minZoom, 14, dataset.maxZoom);

    // Los tramos de enganche (del punto pedido a la vía) no son carretera: su dirección
    // es «en línea recta hasta la vía» y el «giro» al llegar a ella no existe. Se
    // recortan antes de clasificar y se vuelven a sumar como distancia andada: la
    // salida queda en el origen y la llegada en el destino, con sus distancias reales.
    QVector<QGeoCoordinate> camino = route.path;
    const bool recortaOrigen = route.snapFromM > 0.5;
    const bool recortaDestino = route.snapToM > 0.5;
    if (recortaOrigen)
        camino.removeFirst();
    if (recortaDestino)
        camino.removeLast();
    if (camino.size() < 2)
        camino = route.path;

    // Rectángulo de teselas que cubre la ruta, con una tesela de margen (la calle con
    // nombre puede vivir en la tesela vecina, por el margen que trae el MVT).
    double n = route.path.first().latitude(), s = n;
    double w = route.path.first().longitude(), e = w;
    for (const QGeoCoordinate &p : route.path) {
        n = std::max(n, p.latitude());
        s = std::min(s, p.latitude());
        w = std::min(w, p.longitude());
        e = std::max(e, p.longitude());
    }
    const double tn = double(1 << z);
    const auto tx = [&](double lon) { return int(std::floor((lon + 180.0) / 360.0 * tn)); };
    const auto ty = [&](double lat) {
        const double rad = qDegreesToRadians(WebMercator::clampLatitude(lat));
        return int(std::floor((1.0 - std::asinh(std::tan(rad)) / kPi) / 2.0 * tn));
    };
    const int x0 = qMax(0, tx(w) - 1), x1 = qMin(int(tn) - 1, tx(e) + 1);
    const int y0 = qMax(0, ty(n) - 1), y1 = qMin(int(tn) - 1, ty(s) + 1);

    TileDataset conn = dataset;
    conn.id = QStringLiteral("maniobras:") + dataset.filePath;   // conexión propia de este hilo
    RMapsTileSource src(conn);
    if (!src.open())
        return out;
    IndiceNombres indice;
    indice.z = z;
    const QStringList soloNombres{ QLatin1String(streetsearch::kLayer) };
    const int filas = y1 - y0 + 1;
    for (int y = y0; y <= y1; ++y) {
        if (progress && !progress(y - y0, filas))
            return QVector<Maneuver>();     // cálculo cancelado
        const QHash<TileKey, QByteArray> fila = src.fetchRange(z, x0, x1, y, y);
        for (auto it = fila.constBegin(); it != fila.constEnd(); ++it) {
            mvt::Tile tile;
            if (!it.value().isEmpty() && mvt::decode(it.value(), &tile, nullptr, soloNombres))
                indice.porTesela[it.key()] = streetsearch::inTile(tile, it.key());
        }
    }
    if (progress)
        progress(filas, filas);
    QVector<Maneuver> m = maneuversFromPath(camino, [&](const QGeoCoordinate &p) { return indice.calleEn(p); });
    if (m.isEmpty())
        return m;
    // Re-anclaje: las distancias se miden desde el origen pedido, no desde la vía.
    // (Si no se recortó nada, snapFromM/snapToM son 0 y no cambia nada.) Primero se
    // desplazan todas las distancias y luego se recomponen los tramos, para no mezclar
    // valores ya desplazados con otros sin desplazar.
    const double andaOrigen = recortaOrigen ? route.snapFromM : 0.0;
    const double andaDestino = recortaDestino ? route.snapToM : 0.0;
    for (int i = 0; i < m.size(); ++i) {
        m[i].distanceM += andaOrigen;
        if (i == m.size() - 1)
            m[i].distanceM += andaDestino;
    }
    // La salida es el punto de partida: distancia 0, aunque haya que andar hasta la vía.
    m.first().distanceM = 0.0;
    for (int i = 0; i < m.size(); ++i)
        m[i].legLengthM = (i + 1 < m.size()) ? m[i + 1].distanceM - m[i].distanceM : 0.0;
    if (recortaOrigen)
        m.first().position = route.path.first();    // la salida es el origen pedido
    if (recortaDestino)
        m.last().position = route.path.last();      // la llegada es el destino pedido
    return m;
}

} // namespace routeplanner
} // namespace libmapa
