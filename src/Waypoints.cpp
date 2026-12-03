#include "Waypoints.h"

namespace navegacion {

RutaCalculada Waypoints::rutaConWaypoints(libmapa::MapWidget *mapa,
                                          const QVector<QGeoCoordinate> &puntos,
                                          libmapa::RouteProfile perfil)
{
    RutaCalculada salida;
    if (!mapa) {
        salida.error = QStringLiteral("Sin mapa: no se puede calcular la ruta.");
        return salida;
    }
    if (puntos.size() < 2) {
        salida.error = QStringLiteral("Hacen falta al menos dos puntos para calcular una ruta.");
        return salida;
    }

    MotorRutas motor(mapa);
    // Distancia ya recorrida antes del tramo actual: es el desplazamiento que
    // se suma a la distanceM de cada maniobra del tramo, para que queden
    // medidas desde el inicio de la ruta completa y no desde su tramo.
    double distanciaAcumuladaM = 0.0;

    for (int i = 0; i + 1 < puntos.size(); ++i) {
        const RutaCalculada tramo = motor.ruta(puntos.at(i), puntos.at(i + 1), perfil);
        if (!tramo.ok()) {
            // Se informa el tramo que fallo (1 = el primero) y el motivo que
            // dio la libreria; los tramos anteriores se descartan: una ruta
            // a medias no es una ruta.
            salida.error = QStringLiteral("Tramo %1 (punto %2 → punto %3): %4")
                               .arg(i + 1)
                               .arg(i + 1)
                               .arg(i + 2)
                               .arg(tramo.error);
            return salida;
        }

        // Trazado: el primer punto de cada tramo es el ultimo del anterior
        // (el punto de union), asi que no se duplica.
        if (salida.ruta.path.isEmpty())
            salida.ruta.path = tramo.ruta.path;
        else
            salida.ruta.path += tramo.ruta.path.mid(1);

        salida.ruta.legs += tramo.ruta.legs;
        salida.ruta.distanceM += tramo.ruta.distanceM;
        salida.ruta.durationS += tramo.ruta.durationS;
        salida.ruta.tiles += tramo.ruta.tiles;
        salida.ruta.nodes += tramo.ruta.nodes;
        if (i == 0)
            salida.ruta.snapFromM = tramo.ruta.snapFromM;
        salida.ruta.snapToM = tramo.ruta.snapToM;

        // Metros por tipo de via: se suman los del tramo a los que ya habia.
        for (const auto &par : tramo.ruta.byClass) {
            bool encontrado = false;
            for (auto &acumulado : salida.ruta.byClass) {
                if (acumulado.first == par.first) {
                    acumulado.second += par.second;
                    encontrado = true;
                    break;
                }
            }
            if (!encontrado)
                salida.ruta.byClass.append(par);
        }

        // Maniobras: cada una lleva su distanceM medida desde el inicio de
        // SU tramo (la libreria lo garantiza: "desde el inicio de la ruta"),
        // asi que se le suma lo ya recorrido para medirla desde el inicio de
        // la ruta completa.
        for (libmapa::Maneuver maniobra : tramo.maniobras) {
            maniobra.distanceM += distanciaAcumuladaM;
            salida.maniobras.append(maniobra);
        }
        distanciaAcumuladaM += tramo.ruta.distanceM;
    }

    salida.ruta.error.clear();
    return salida;
}

}  // namespace navegacion
