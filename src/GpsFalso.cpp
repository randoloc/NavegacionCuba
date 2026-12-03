#include "GpsFalso.h"

#include <QtMath>

namespace navegacion {

namespace {
//! Cada cuanto avanza el simulador (ms). 1 s es suficiente: a 50 km/h son
//! ~14 m por paso, menos que la distancia entre maniobras cercanas, y no
//! satura la vista con actualizaciones.
const int kIntervaloMs = 1000;
//! Velocidad media por defecto en ciudad (km/h). Coche y moto ruedan igual
//! de media en ciudad segun el planificador (la moto no va mas rapido, solo
//! sufre menos en tierra); la bici va a 15 y a pie a 5, como en RoadGraph.
const double kVelocidadCocheKmh = 50.0;
const double kVelocidadMotoKmh = 50.0;
const double kVelocidadBiciKmh = 15.0;
const double kVelocidadPieKmh = 5.0;
//! Factor minimo y maximo de velocidad: por debajo de 0 no tiene sentido y
//! por encima de 100 el simulador saltaria maniobras enteras entre pasos.
const double kFactorMinimo = 0.1;
const double kFactorMaximo = 100.0;

//! Punto interpolado entre a y b a la fraccion f (0 = a, 1 = b). Lineal en
//! lat/lon: los tramos del trazado son cortos (decenas de metros) y a esa
//! escala la Tierra es plana a efectos practicos (error < 1 cm).
QGeoCoordinate interpolar(const QGeoCoordinate &a, const QGeoCoordinate &b,
                          double f)
{
    return QGeoCoordinate(a.latitude() + (b.latitude() - a.latitude()) * f,
                          a.longitude() + (b.longitude() - a.longitude()) * f);
}

}  // namespace

GpsFalso::GpsFalso(QObject *parent) : QObject(parent)
{
    m_temporizador.setInterval(kIntervaloMs);
    connect(&m_temporizador, &QTimer::timeout, this, &GpsFalso::onTemporizador);
}

double GpsFalso::velocidadPorDefectoKmh(libmapa::RouteProfile perfil)
{
    switch (perfil) {
    case libmapa::RouteProfile::Car:
        return kVelocidadCocheKmh;
    case libmapa::RouteProfile::Moto:
        return kVelocidadMotoKmh;
    case libmapa::RouteProfile::Bicycle:
        return kVelocidadBiciKmh;
    case libmapa::RouteProfile::Foot:
        return kVelocidadPieKmh;
    }
    return kVelocidadCocheKmh;
}

double GpsFalso::longitudTrazadoM(const QVector<QGeoCoordinate> &trazado)
{
    double total = 0.0;
    for (int i = 1; i < trazado.size(); ++i)
        total += trazado.at(i - 1).distanceTo(trazado.at(i));
    return total;
}

void GpsFalso::iniciar(const QVector<QGeoCoordinate> &trazado,
                       libmapa::RouteProfile perfil,
                       double velocidadKmh, double factorVelocidad)
{
    parar();
    if (trazado.size() < 2)
        return;  // Sin trazado no hay por donde avanzar.
    m_trazado = trazado;
    m_totalM = longitudTrazadoM(trazado);
    m_velocidadKmh = velocidadKmh > 0.0 ? velocidadKmh
                                        : velocidadPorDefectoKmh(perfil);
    m_factor = qBound(kFactorMinimo, factorVelocidad, kFactorMaximo);
    m_tramo = 0;
    m_enTramoM = 0.0;
    m_recorridoM = 0.0;
    m_posicion = trazado.first();
    // Rumbo inicial: el del primer tramo, para que la flecha no nazca a 0.
    m_rumbo = trazado.at(0).azimuthTo(trazado.at(1));
    m_llegadoEmitido = false;
    m_activo = true;
    m_temporizador.start();
    emit posicionActualizada(m_posicion, m_rumbo);
}

void GpsFalso::setFactorVelocidad(double factor)
{
    m_factor = qBound(kFactorMinimo, factor, kFactorMaximo);
}

void GpsFalso::parar()
{
    m_temporizador.stop();
    m_activo = false;
}

void GpsFalso::onTemporizador()
{
    // Metros por paso = velocidad (m/s) x intervalo (s). Con el factor, una
    // ruta de 20 km a x10 se recorre en ~2 min en vez de 23.
    const double metrosPorPaso = m_velocidadKmh * m_factor / 3.6
                                 * (kIntervaloMs / 1000.0);
    avanzar(metrosPorPaso);
}

void GpsFalso::avanzar(double metros)
{
    if (!m_activo || metros <= 0.0)
        return;
    double quedan = metros;
    while (quedan > 0.0 && m_tramo < m_trazado.size() - 1) {
        const QGeoCoordinate &a = m_trazado.at(m_tramo);
        const QGeoCoordinate &b = m_trazado.at(m_tramo + 1);
        const double tramoM = a.distanceTo(b);
        if (tramoM <= 0.0) {
            // Dos vertices iguales seguidos (el dato a veces los trae): se
            // salta el tramo sin quedarse atascado en el.
            ++m_tramo;
            m_enTramoM = 0.0;
            continue;
        }
        const double libreEnTramo = tramoM - m_enTramoM;
        if (quedan < libreEnTramo) {
            m_enTramoM += quedan;
            m_recorridoM += quedan;
            quedan = 0.0;
        } else {
            quedan -= libreEnTramo;
            m_recorridoM += libreEnTramo;
            ++m_tramo;
            m_enTramoM = 0.0;
        }
    }
    if (m_tramo >= m_trazado.size() - 1) {
        // Fin del trazado: se queda en el destino y se para. La llegada se
        // emite una sola vez aunque avanzar() se llame de nuevo.
        m_posicion = m_trazado.last();
        m_recorridoM = m_totalM;
        m_activo = false;
        m_temporizador.stop();
        emit posicionActualizada(m_posicion, m_rumbo);
        if (!m_llegadoEmitido) {
            m_llegadoEmitido = true;
            emit llegadoADestino();
        }
        return;
    }
    const QGeoCoordinate &a = m_trazado.at(m_tramo);
    const QGeoCoordinate &b = m_trazado.at(m_tramo + 1);
    const double tramoM = a.distanceTo(b);
    m_posicion = interpolar(a, b, tramoM > 0.0 ? m_enTramoM / tramoM : 0.0);
    m_rumbo = a.azimuthTo(b);
    emit posicionActualizada(m_posicion, m_rumbo);
}

}  // namespace navegacion
