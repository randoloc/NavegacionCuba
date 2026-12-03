// Prueba de conduccion (Sprint 4, Fase 2): VistaConduccion + GpsFalso + Voz
// contra la ruta real Capitolio -> Aeropuerto (coche) del extracto.
//
// Corre con QT_QPA_PLATFORM=offscreen. No espera al temporizador: pausa el
// GPS simulado y alimenta posiciones a mano por el trazado con
// simularPosicion(), como si el coche avanzara. Comprueba:
//   1. La vista abre sin romperse y muestra la primera maniobra.
//   2. Al avanzar por el trazado, el proximo giro cambia y la distancia a el
//      baja; la distancia restante baja con el recorrido.
//   3. Al acercarse a una maniobra a menos de 200 m, se genera el texto de
//      voz (en la VM la voz es nula: se comprueba el texto, no el sonido).
//   4. Una posicion a ~500 m del trazado dispara UN recalculo (y el segundo
//      intento seguido no recalcula: hay pausa de 30 s entre intentos).
//   5. GpsFalso avanza por el trazado y emite llegada al final.
//
// Salida: una linea PASA/FALLA por comprobacion; codigo 0 si todo pasa.

#include <QApplication>
#include <QFile>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QTemporaryDir>
#include <QTextStream>

#include "libmapa/MapWidget.h"
#include "tiles/MBTiles.h"
#include "tiles/TileDataset.h"

#include "GpsFalso.h"
#include "MotorRutas.h"
#include "TextoManiobras.h"
#include "VistaConduccion.h"

using namespace libmapa;

namespace {

QTextStream out(stdout);
int fallas = 0;

void comprobar(bool condicion, const QString &nombre)
{
    out << (condicion ? QStringLiteral("PASA: ") : QStringLiteral("FALLA: "))
        << nombre << Qt::endl;
    if (!condicion)
        ++fallas;
}

//! Punto del trazado a N metros desde su inicio (interpolado en el tramo).
QGeoCoordinate puntoA(const QVector<QGeoCoordinate> &trazado, double metros)
{
    double quedan = metros;
    for (int i = 1; i < trazado.size(); ++i) {
        const double tramo = trazado.at(i - 1).distanceTo(trazado.at(i));
        if (quedan <= tramo && tramo > 0.0) {
            const double f = quedan / tramo;
            return QGeoCoordinate(
                trazado.at(i - 1).latitude()
                    + (trazado.at(i).latitude() - trazado.at(i - 1).latitude()) * f,
                trazado.at(i - 1).longitude()
                    + (trazado.at(i).longitude() - trazado.at(i - 1).longitude()) * f);
        }
        quedan -= tramo;
    }
    return trazado.last();
}

}  // namespace

int main(int argc, char *argv[])
{
    QApplication app(argc, argv);

    const QString mbtiles = QStringLiteral(NAVEGACION_DATOS_PATH)
        + QStringLiteral("/habana-centro.mbtiles");
    if (!QFile::exists(mbtiles)) {
        out << "SIN DATOS: falta habana-centro.mbtiles, no se puede probar"
            << Qt::endl;
        return 2;
    }

    // Montaje del dataset igual que en tst_mapwidget_routes (el descriptor
    // sale de MBTiles::fromFile, que detecta el layout vectorial).
    QTemporaryDir tmp;
    if (!tmp.isValid()) {
        out << "FALLA: no se pudo crear el directorio temporal" << Qt::endl;
        return 2;
    }
    QString error;
    TileDataset d = MBTiles::fromFile(mbtiles, QStringLiteral("habana"), &error);
    if (!error.isEmpty() || !d.vector) {
        out << "FALLA: no se pudo abrir el extracto: " << error << Qt::endl;
        return 2;
    }
    d.displayName = QStringLiteral("Habana centro (prueba)");
    QJsonArray arr;
    arr.append(d.toJson());
    QJsonObject root;
    root[QStringLiteral("version")] = 1;
    root[QStringLiteral("datasets")] = arr;
    const QString jsonPath = tmp.filePath(QStringLiteral("datasets.json"));
    QFile f(jsonPath);
    if (!f.open(QIODevice::WriteOnly)) {
        out << "FALLA: no se pudo escribir datasets.json" << Qt::endl;
        return 2;
    }
    f.write(QJsonDocument(root).toJson());
    f.close();

    MapConfig cfg;
    cfg.datasetsFile = jsonPath;
    cfg.initialCenter = QGeoCoordinate(23.1353, -82.3597);  // Capitolio
    cfg.initialZoom = 14;
    cfg.cacheMiB = 32;
    cfg.debounceMs = 0;
    MapWidget mapa(cfg);
    if (!mapa.isReady()) {
        out << "FALLA: el mapa no abrio: " << mapa.lastError() << Qt::endl;
        return 2;
    }

    navegacion::MotorRutas motor(&mapa);
    const QGeoCoordinate capitolio(23.1353, -82.3597);
    const QGeoCoordinate aeropuerto(22.9886, -82.4089);
    const navegacion::RutaCalculada ruta =
        motor.ruta(capitolio, aeropuerto, RouteProfile::Car);
    comprobar(ruta.ok(), QStringLiteral("ruta Capitolio -> Aeropuerto (coche)"));
    if (!ruta.ok()) {
        out << "  error: " << ruta.error << Qt::endl;
        return 1;
    }
    out << "  distancia: " << navegacion::formatearDistancia(ruta.ruta.distanceM)
        << ", maniobras: " << ruta.maniobras.size() << Qt::endl;
    comprobar(ruta.maniobras.size() == 28, QStringLiteral("28 maniobras (coche)"));

    // --- 1. La vista abre con la ruta ----------------------------------------
    navegacion::VistaConduccion vista(&motor);
    vista.iniciar(ruta, RouteProfile::Car, aeropuerto);
    vista.setGpsActivo(false);  // Posiciones a mano, sin temporizador.
    vista.show();
    app.processEvents();
    const libmapa::Maneuver *primera = vista.proximaManiobra();
    comprobar(primera != nullptr, QStringLiteral("vista muestra la primera maniobra"));
    if (primera)
        out << "  proximo giro: " << navegacion::textoManiobra(*primera)
            << " a " << navegacion::formatearDistancia(vista.distanciaAProximaM())
            << Qt::endl;
    comprobar(vista.distanciaRestanteM() > 20000.0,
              QStringLiteral("distancia restante inicial ~21,7 km"));

    // --- 2. Avanzar por el trazado cambia el proximo giro --------------------
    // Se avanza en pasos de 100 m alimentando la posicion del trazado. La
    // primera maniobra con nombre esta a los 82 m; a los 500 m ya se han
    // superado varias y la proxima es otra.
    const QString textoPrimera =
        primera ? navegacion::textoManiobra(*primera) : QString();
    for (double m = 100.0; m <= 500.0; m += 100.0) {
        vista.simularPosicion(puntoA(ruta.ruta.path, m), 0.0);
        app.processEvents();
    }
    const libmapa::Maneuver *a500 = vista.proximaManiobra();
    comprobar(a500 != nullptr, QStringLiteral("sigue habiendo proximo giro a los 500 m"));
    if (a500) {
        out << "  proximo giro a los 500 m: " << navegacion::textoManiobra(*a500)
            << " a " << navegacion::formatearDistancia(vista.distanciaAProximaM())
            << Qt::endl;
        comprobar(navegacion::textoManiobra(*a500) != textoPrimera
                      || vista.distanciaAProximaM() < 500.0,
                  QStringLiteral("el proximo giro avanzo tras andar 500 m"));
    }
    comprobar(vista.distanciaRestanteM() < ruta.ruta.distanceM - 400.0
                  && vista.distanciaRestanteM() > ruta.ruta.distanceM - 600.0,
              QStringLiteral("la distancia restante baja con el recorrido (~500 m menos)"));
    comprobar(vista.recorridoM() > 400.0 && vista.recorridoM() < 600.0,
              QStringLiteral("el recorrido medido es ~500 m"));

    // --- 3. La voz genera el texto al acercarse a una maniobra ---------------
    // Se alimenta una posicion 150 m antes de una maniobra intermedia (no
    // Depart/Arrive) y se comprueba que el texto de voz generado es el de
    // LA proxima maniobra que la vista senala tras esa posicion (puede ser
    // una intermedia entre el punto y la elegida, no necesariamente ella:
    // por eso se lee proximaManiobra() DESPUES de alimentar la posicion).
    const libmapa::Maneuver *objetivo = nullptr;
    for (const libmapa::Maneuver &maniobra : ruta.maniobras) {
        if (maniobra.type != libmapa::ManeuverType::Depart
            && maniobra.type != libmapa::ManeuverType::Arrive
            && maniobra.distanceM > 2000.0) {
            objetivo = &maniobra;
            break;
        }
    }
    comprobar(objetivo != nullptr, QStringLiteral("hay una maniobra intermedia para la voz"));
    bool vozGenerada = false;
    if (objetivo) {
        vista.simularPosicion(puntoA(ruta.ruta.path, objetivo->distanceM - 150.0), 0.0);
        app.processEvents();
        const libmapa::Maneuver *proximaVoz = vista.proximaManiobra();
        const QString textoVoz = vista.ultimoTextoVoz();
        out << "  texto de voz: " << textoVoz << Qt::endl;
        // La voz dice «En 150 m, gira...»: el texto de la maniobra va con
        // la primera letra en minuscula, asi que se compara sin ella.
        vozGenerada = proximaVoz != nullptr && !textoVoz.isEmpty()
            && textoVoz.startsWith(QStringLiteral("En "))
            && textoVoz.contains(navegacion::textoManiobra(*proximaVoz).mid(1));
        comprobar(vozGenerada, QStringLiteral("texto de voz generado a 150 m de la maniobra"));
    }

    // --- 4. Fuera de ruta: recalcula una vez (y no en bucle) -----------------
    // Posicion a ~550 m al norte del trazado (0,005 grados de latitud).
    const QGeoCoordinate fuera = puntoA(ruta.ruta.path, 5000.0);
    const QGeoCoordinate desviado(fuera.latitude() + 0.005, fuera.longitude());
    const int recalcsAntes = vista.vecesRecalculada();
    vista.simularPosicion(desviado, 0.0);
    app.processEvents();
    comprobar(vista.vecesRecalculada() == recalcsAntes + 1,
              QStringLiteral("una posicion fuera de ruta dispara un recalculo"));
    // Segundo desvio, esta vez respecto al trazado NUEVO (el recalculado):
    // tambien esta fuera de ruta, pero la pausa de 30 s entre intentos tiene
    // que impedir el segundo recalculo.
    const QGeoCoordinate fuera2 = puntoA(vista.rutaActual().ruta.path, 1000.0);
    const QGeoCoordinate desviado2(fuera2.latitude() + 0.005, fuera2.longitude());
    vista.simularPosicion(desviado2, 0.0);
    app.processEvents();
    comprobar(vista.vecesRecalculada() == recalcsAntes + 1,
              QStringLiteral("el segundo desvio seguido NO recalcula (pausa de 30 s)"));
    comprobar(vista.proximaManiobra() != nullptr,
              QStringLiteral("tras recalcular sigue habiendo proximo giro"));

    // --- 5. GpsFalso: avanza y llega ------------------------------------------
    navegacion::GpsFalso gps;
    bool llegado = false;
    QObject::connect(&gps, &navegacion::GpsFalso::llegadoADestino,
                     [&llegado] { llegado = true; });
    gps.iniciar(ruta.ruta.path, RouteProfile::Car, 0.0, 50.0);
    comprobar(gps.activo(), QStringLiteral("GPS falso arranca"));
    comprobar(qFuzzyCompare(gps.velocidadKmh(), 2500.0),
              QStringLiteral("GPS falso a x50: 50 km/h x 50 = 2500 km/h"));
    gps.avanzar(1000.0);
    comprobar(gps.distanciaRecorridaM() > 900.0 && gps.distanciaRecorridaM() < 1100.0,
              QStringLiteral("GpsFalso.avanzar(1000 m) recorre ~1000 m"));
    gps.avanzar(ruta.ruta.distanceM);
    comprobar(llegado && !gps.activo(), QStringLiteral("GpsFalso llega al destino y se para"));
    comprobar(gps.posicion().distanceTo(aeropuerto) < 500.0,
              QStringLiteral("la posicion final del GPS falso es el aeropuerto (~engache)"));

    vista.detener();
    out << (fallas == 0 ? QStringLiteral("TODO PASA (0 fallas)")
                        : QStringLiteral("FALLAS: ") + QString::number(fallas))
        << Qt::endl;
    return fallas == 0 ? 0 : 1;
}
