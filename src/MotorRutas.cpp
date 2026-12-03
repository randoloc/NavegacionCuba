#include "MotorRutas.h"

namespace navegacion {

QString nombrePerfil(libmapa::RouteProfile perfil)
{
    switch (perfil) {
    case libmapa::RouteProfile::Car:
        return QStringLiteral("Coche");
    case libmapa::RouteProfile::Moto:
        return QStringLiteral("Moto");
    case libmapa::RouteProfile::Bicycle:
        return QStringLiteral("Bici");
    case libmapa::RouteProfile::Foot:
        return QStringLiteral("Pie");
    }
    return QStringLiteral("Coche");
}

MotorRutas::MotorRutas(libmapa::MapWidget *mapa) : m_mapa(mapa)
{
}

RutaCalculada MotorRutas::ruta(const QGeoCoordinate &origen,
                               const QGeoCoordinate &destino,
                               libmapa::RouteProfile perfil)
{
    RutaCalculada salida;
    if (!m_mapa) {
        salida.error = QStringLiteral("Sin mapa: no se puede calcular la ruta.");
        return salida;
    }
    salida.ruta = m_mapa->findRoute(origen, destino, perfil);
    if (!salida.ruta.ok()) {
        salida.error = salida.ruta.error;
        return salida;
    }
    // Las maniobras son un post-proceso de la ruta: se leen de las teselas de
    // la capa transportation_name que cubren el trazado.
    salida.maniobras = m_mapa->routeManeuvers(salida.ruta);
    return salida;
}

}  // namespace navegacion
