#ifndef NAVEGACIONCUBA_MOTORRUTAS_H_
#define NAVEGACIONCUBA_MOTORRUTAS_H_

// MotorRutas: envoltorio fino de MapWidget::findRoute + routeManeuvers.
//
// Es el unico sitio de la app que llama a findRoute: si mañana el motor
// cambia (otro planificador, rutas con peajes...), se cambia aqui y la
// ventana y los waypoints no se enteran. Por eso la clase recibe el mapa
// en el constructor y expone una sola operacion: ruta().
//
// Fase 2: usa los tipos reales de la libreria (libmapa::RouteProfile y
// libmapa::Maneuver). Los espejos de la Fase 1 ya no existen.

#include <QGeoCoordinate>
#include <QString>
#include <QVector>

#include "libmapa/MapWidget.h"
#include "libmapa/Maneuvers.h"
#include "libmapa/Places.h"

namespace navegacion {

//! Una ruta calculada: el resultado de la libreria + las maniobras + el error.
//! Si ok() es false, error dice por que (y el resto no vale).
struct RutaCalculada {
    libmapa::RouteResult ruta;
    QVector<libmapa::Maneuver> maniobras;  //!< Giro a giro, de Depart a Arrive.
    QString error;                         //!< Vacio si la ruta es valida.

    bool ok() const { return error.isEmpty() && ruta.ok(); }
};

//! Nombre del perfil en espanol para la interfaz ("Coche", "Moto"...).
QString nombrePerfil(libmapa::RouteProfile perfil);

//! Motor de rutas: delega en MapWidget::findRoute con el perfil pedido y
//! completa las maniobras con MapWidget::routeManeuvers.
class MotorRutas {
public:
    explicit MotorRutas(libmapa::MapWidget *mapa);

    //! La ruta mas rapida de origen a destino con el perfil pedido.
    RutaCalculada ruta(const QGeoCoordinate &origen,
                       const QGeoCoordinate &destino,
                       libmapa::RouteProfile perfil);

private:
    libmapa::MapWidget *m_mapa = nullptr;  //!< No es mio; vive en la ventana.
};

}  // namespace navegacion

#endif  // NAVEGACIONCUBA_MOTORRUTAS_H_
