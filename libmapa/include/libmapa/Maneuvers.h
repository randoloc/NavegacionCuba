#ifndef LIBMAPA_MANEUVERS_H_
#define LIBMAPA_MANEUVERS_H_

#include "libmapa/libmapa_export.h"

#include <QGeoCoordinate>
#include <QString>
#include <QVector>

namespace libmapa {

//! Un giro (o la salida/llegada) de una ruta, como dato estructurado, sin texto.
//!
//! El núcleo devuelve el QUÉ (tipo de giro, ángulo, calle de salida, distancias) y la
//! aplicación pone el texto en el idioma del usuario («Gira a la derecha en Obispo»).
//! Así la librería no lleva cadenas de interfaz dentro.
enum class ManeuverType {
    Depart,             //!< Salida: primera maniobra, en el origen.
    Continue,           //!< Seguir (recto o por la misma calle que cambia de nombre).
    TurnSlightLeft,     //!< Giro leve a la izquierda.
    TurnLeft,           //!< Giro a la izquierda.
    TurnSharpLeft,      //!< Giro cerrado a la izquierda.
    TurnSlightRight,    //!< Giro leve a la derecha.
    TurnRight,          //!< Giro a la derecha.
    TurnSharpRight,     //!< Giro cerrado a la derecha.
    UTurn,              //!< Cambio de sentido.
    RoundaboutEnter,    //!< Entrada a una rotonda (reservado: ver ManeuverGenerator).
    RoundaboutExit,     //!< Salida de una rotonda (reservado: ver ManeuverGenerator).
    Arrive              //!< Llegada: última maniobra, en el destino.
};

/*!
 * \brief Una maniobra giro a giro de una ruta (sale de \c MapWidget::routeManeuvers).
 *
 * La primera maniobra es siempre Depart y la última siempre Arrive. Las intermedias
 * caen donde la ruta cambia de calle o gira de forma apreciable en un cruce.
 */
struct LIBMAPA_EXPORT Maneuver
{
    ManeuverType type = ManeuverType::Continue;
    double turnAngleDeg = 0.0;  //!< Ángulo de giro en el cruce: > 0 a la derecha, < 0 a la izquierda.
    QString street;             //!< Calle de salida (nombre o ref); vacía si no se conoce.
    QString ref;                //!< Referencia de la calle de salida ("A1"); puede estar vacía.
    double distanceM = 0.0;     //!< Distancia desde el inicio de la ruta hasta la maniobra.
    double legLengthM = 0.0;    //!< Longitud del tramo que sigue a la maniobra (0 en Arrive).
    QGeoCoordinate position;    //!< Dónde ocurre (el cruce).
};

} // namespace libmapa

#endif // LIBMAPA_MANEUVERS_H_
