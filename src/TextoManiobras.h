#ifndef NAVEGACIONCUBA_TEXTOMANIOBRAS_H_
#define NAVEGACIONCUBA_TEXTOMANIOBRAS_H_

// Texto de maniobras en espanol, generado EN LA APP.
//
// La libreria devuelve maniobras ESTRUCTURADAS (tipo, angulo, calle, sin
// texto); aqui se convierten en la frase que ve el usuario: «Gira a la
// derecha en Calle 23», «Continúa 450 m por Avenida 26», «Llegada a destino».
// Si la calle no tiene nombre (un service/driveway sin nombre en OSM, como el
// enganche del Capitolio), la frase sale sin calle: es lo correcto, no un
// fallo. Las maniobras muy juntas (cruces escalonados) NO se fusionan: se
// muestran tal cual las da la libreria.

#include <QString>

#include "libmapa/Maneuvers.h"

namespace navegacion {

//! Distancia en espanol: "450 m" o "3,2 km".
QString formatearDistancia(double metros);

//! La frase de una maniobra, p. ej. «Gira a la derecha en Calle 23».
QString textoManiobra(const libmapa::Maneuver &maniobra);

}  // namespace navegacion

#endif  // NAVEGACIONCUBA_TEXTOMANIOBRAS_H_
