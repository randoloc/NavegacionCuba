#ifndef NAVEGACIONCUBA_WAYPOINTS_H_
#define NAVEGACIONCUBA_WAYPOINTS_H_

// Waypoints (Sprint 3): una ruta con paradas intermedias.
//
// No depende de las extensiones de la libreria (maniobras ni perfiles): solo
// encadena findRoute entre puntos consecutivos y presenta UNA ruta. Por eso
// se pudo hacer entero en Fase 1.

#include <QGeoCoordinate>
#include <QVector>

#include "libmapa/MapWidget.h"
#include "MotorRutas.h"

namespace navegacion {

//! Calcula rutas con puntos intermedios encadenando tramos de MotorRutas.
class Waypoints {
public:
    //! Ruta de puntos[0] a puntos[n-1] pasando por todos los intermedios.
    //! El resultado es UNA ruta: path concatenado (sin duplicar el punto de
    //! union), legs concatenados, distancia y duracion sumadas, snapFromM del
    //! primer tramo y snapToM del ultimo. Si un tramo falla, error dice cual
    //! fue (el primero que falla) y el motivo, y el resto no vale.
    RutaCalculada rutaConWaypoints(libmapa::MapWidget *mapa,
                                   const QVector<QGeoCoordinate> &puntos,
                                   libmapa::RouteProfile perfil);
};

}  // namespace navegacion

#endif  // NAVEGACIONCUBA_WAYPOINTS_H_
