#ifndef NAVEGACIONCUBA_GPSFALSO_H_
#define NAVEGACIONCUBA_GPSFALSO_H_

// GPS simulado (Sprint 4, Fase 2): para probar la vista de conduccion en el
// Mac y en la VM sin hardware de GPS.
//
// Avanza por el trazado de la ruta a la velocidad del perfil, con un
// temporizador, y emite posicion + rumbo en cada paso. La vista lo usa como
// si fuera el GPS real: actualiza el proximo giro, la distancia restante y
// dispara la voz. Tambien sirve para probar el recalculo: si se para el
// simulador y se mueve la posicion fuera de ruta, la vista debe recalcular.
//
// La velocidad por defecto de cada perfil es la misma que usa el planificador
// para estimar tiempos (RoadGraph: coche/moto por via rapida ~50 km/h de
// media en ciudad, bici 15 km/h, pie 5 km/h). No es un limite de velocidad:
// es la marcha media a la que se simula el avance. Se puede multiplicar con
// factorVelocidad (p. ej. x10 para recorrer una ruta de 20 km en 2 minutos
// durante una prueba) sin tocar el codigo.

#include <QGeoCoordinate>
#include <QObject>
#include <QTimer>
#include <QVector>

#include "libmapa/Places.h"

namespace navegacion {

//! GPS simulado que recorre el trazado de una ruta.
class GpsFalso : public QObject {
    Q_OBJECT
public:
    explicit GpsFalso(QObject *parent = nullptr);

    //! Empieza a avanzar por el trazado desde su primer punto.
    //! Si velocidadKmh es 0 se usa la velocidad por defecto del perfil.
    //! factorVelocidad multiplica la marcha (1.0 = real, 10.0 = diez veces
    //! mas rapido, util en pruebas). Un trazado con menos de 2 puntos no
    //! arranca: no hay por donde avanzar.
    void iniciar(const QVector<QGeoCoordinate> &trazado,
                 libmapa::RouteProfile perfil,
                 double velocidadKmh = 0.0, double factorVelocidad = 1.0);
    void parar();
    bool activo() const { return m_activo; }

    //! Posicion actual (el primer punto del trazado antes de iniciar).
    QGeoCoordinate posicion() const { return m_posicion; }
    //! Rumbo actual en grados (0 = norte, 90 = este). 0 antes de iniciar.
    double rumbo() const { return m_rumbo; }
    //! Velocidad simulada en km/h (0 si no esta activo).
    double velocidadKmh() const { return m_activo ? m_velocidadKmh * m_factor : 0.0; }
    //! Metros recorridos desde el inicio del trazado.
    double distanciaRecorridaM() const { return m_recorridoM; }
    //! Metros totales del trazado.
    double distanciaTotalM() const { return m_totalM; }

    //! Cambia el factor de velocidad en caliente, sin reiniciar el recorrido
    //! (lo usa el combo x1/x5/x10/x50 de la vista). Se recorta al rango valido.
    void setFactorVelocidad(double factor);
    //! Avanza N metros por el trazado (lo usa el temporizador y tambien las
    //! pruebas, que asi avanzan sin esperar al reloj). Al llegar al final
    //! emite llegadoADestino() una sola vez y se para.
    void avanzar(double metros);

signals:
    //! Nueva posicion y rumbo (cada paso del temporizador).
    void posicionActualizada(const QGeoCoordinate &posicion, double rumboGrados);
    //! Se llego al ultimo punto del trazado.
    void llegadoADestino();

private slots:
    void onTemporizador();

private:
    //! Velocidad por defecto del perfil en km/h (marcha media, no limite).
    static double velocidadPorDefectoKmh(libmapa::RouteProfile perfil);
    //! Longitud total del trazado en metros (haversine punto a punto).
    static double longitudTrazadoM(const QVector<QGeoCoordinate> &trazado);

    QTimer m_temporizador;
    QVector<QGeoCoordinate> m_trazado;
    int m_tramo = 0;              //!< Indice del tramo actual (entre [i] e [i+1]).
    double m_enTramoM = 0.0;      //!< Metros ya andados dentro del tramo actual.
    double m_recorridoM = 0.0;    //!< Metros totales andados.
    double m_totalM = 0.0;
    double m_velocidadKmh = 0.0;  //!< Velocidad base (sin factor).
    double m_factor = 1.0;
    QGeoCoordinate m_posicion;
    double m_rumbo = 0.0;
    bool m_activo = false;
    bool m_llegadoEmitido = false;
};

}  // namespace navegacion

#endif  // NAVEGACIONCUBA_GPSFALSO_H_
