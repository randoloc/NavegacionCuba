#ifndef NAVEGACIONCUBA_VISTACONDUCCION_H_
#define NAVEGACIONCUBA_VISTACONDUCCION_H_

// Vista de conduccion (Sprint 4, Fase 2): la pantalla que se mira conduciendo.
//
// Muestra EN GRANDE el proximo giro (distancia, calle y flecha dibujada con
// QPainter, sin emoji), la lista de maniobras que quedan, la distancia y el
// tiempo restantes, y un boton de salir. NO calcula rutas: recibe una ruta
// ya calculada (de MainWindow, via MotorRutas) y solo la sigue.
//
// Seguimiento: en esta version la posicion viene del GPS simulado
// (GpsFalso), que avanza por el trazado. Cuando haya GPS real, se conecta la
// misma ranura onPosicionActualizada a la fuente real y nada mas cambia.
// Si la posicion se aleja del trazado mas de kUmbralFueraDeRutaM, la vista
// avisa y recalcula la ruta desde la posicion actual con MotorRutas (el
// mismo motor que usa MainWindow: no se duplica la logica de ruta).
//
// La voz (Voz) lee cada maniobra al acercarse a menos de kUmbralVozM.
// En la VM el modulo texttospeech no existe y la voz es nula: el texto se
// genera y se muestra igual, solo no suena (ver Voz.h).

#include <QDateTime>
#include <QLabel>
#include <QListWidget>
#include <QPushButton>
#include <QWidget>

#include "GpsFalso.h"
#include "MotorRutas.h"
#include "Voz.h"
#include "libmapa/Maneuvers.h"

namespace navegacion {

//! Flecha de giro dibujada con QPainter (nada de emoji ni imagenes).
//! La flecha apunta hacia arriba (recto) y se dobla segun el angulo de la
//! maniobra: a la derecha si el angulo es positivo, a la izquierda si es
//! negativo. La salida es una flecha recta y la llegada un punto de destino.
class FlechaGiro : public QWidget {
    Q_OBJECT
public:
    explicit FlechaGiro(QWidget *parent = nullptr);

    //! La maniobra que dibuja (tipo + angulo). Repinta al cambiar.
    void setManiobra(libmapa::ManeuverType tipo, double anguloGrados);

protected:
    void paintEvent(QPaintEvent *event) override;

private:
    libmapa::ManeuverType m_tipo = libmapa::ManeuverType::Continue;
    double m_anguloGrados = 0.0;
};

//! Panel de conduccion: proximo giro grande + resto de maniobras + salir.
class VistaConduccion : public QWidget {
    Q_OBJECT
public:
    explicit VistaConduccion(MotorRutas *motor, QWidget *parent = nullptr);

    //! Empieza a guiar con una ruta ya calculada. destino es el destino
    //! final (para recalcular si uno se sale); perfil, el de la ruta.
    //! factorVelocidad multiplica la marcha del GPS simulado (1.0 = real).
    void iniciar(const RutaCalculada &ruta, libmapa::RouteProfile perfil,
                 const QGeoCoordinate &destino, double factorVelocidad = 1.0);
    //! Deja de guiar (para el GPS simulado y la voz).
    void detener();

    //! Proxima maniobra (nullptr si no hay ruta o ya se llego).
    const libmapa::Maneuver *proximaManiobra() const;
    //! Metros hasta la proxima maniobra (-1 si no hay).
    double distanciaAProximaM() const;
    //! Metros recorridos del trazado actual.
    double recorridoM() const { return m_recorridoM; }
    //! Metros que quedan hasta el destino.
    double distanciaRestanteM() const;
    //! Cuantas veces se recalculo la ruta por salirse (para pruebas).
    int vecesRecalculada() const { return m_vecesRecalculada; }
    //! Ruta que se esta siguiendo ahora (la original o la recalculada).
    const RutaCalculada &rutaActual() const { return m_ruta; }
    //! Pausa el GPS simulado sin perder la ruta (lo usa el test, que
    //! alimenta posiciones a mano con simularPosicion). Reanudarlo con
    //! true REINICIA el simulador desde el inicio del trazado: no es una
    //! reanudacion a mitad de camino (el GPS real no se pausa, asi que la
    //! vista no necesita reanudar a mitad de ruta).
    void setGpsActivo(bool activo);
    //! Ultimo texto que se pidio leer en voz (real o nula).
    QString ultimoTextoVoz() const { return m_voz.ultimoTexto(); }

    //! Gancho de pruebas: alimenta una posicion como si viniera del GPS
    //! (real o falso). La vista actualiza el giro, la voz y el recalculo
    //! con ella, igual que con la del simulador.
    void simularPosicion(const QGeoCoordinate &posicion, double rumboGrados);

signals:
    //! El usuario pulso Salir (MainWindow vuelve al mapa).
    void salirSolicitado();

private slots:
    void onPosicionActualizada(const QGeoCoordinate &posicion, double rumboGrados);
    void onLlegadoADestino();
    void onSalir();
    void onFactorCambiado(int indice);

private:
    //! Donde cae la posicion sobre el trazado: distancia a el y metros
    //! recorridos hasta ese punto. Es la medida que decide el proximo giro
    //! y si uno esta fuera de ruta.
    struct Proyeccion {
        double distanciaATrazadoM = 0.0;  //!< 0 = sobre el trazado.
        double recorridoM = 0.0;          //!< Metros desde el inicio.
    };
    Proyeccion proyectarSobreTrazado(const QGeoCoordinate &posicion) const;

    void actualizarProximaManiobra();
    void actualizarLista();
    void actualizarRestantes();
    void anunciarSiToca();
    void recalcularSiFueraDeRuta(const QGeoCoordinate &posicion);
    void mostrarAviso(const QString &texto, bool esError);

    MotorRutas *m_motor = nullptr;  //!< No es mio; vive en MainWindow.
    GpsFalso m_gps;                 //!< GPS simulado (fuente de posicion).
    Voz m_voz;                      //!< Voz en espanol (real o nula).

    RutaCalculada m_ruta;           //!< Ruta que se esta siguiendo.
    libmapa::RouteProfile m_perfil = libmapa::RouteProfile::Car;
    QGeoCoordinate m_destino;
    bool m_hayRuta = false;
    bool m_llegado = false;

    double m_recorridoM = 0.0;      //!< Metros andados del trazado actual.
    int m_indiceProxima = -1;       //!< Indice de la proxima maniobra (-1 = ninguna).
    int m_indiceAnunciado = -1;     //!< Maniobra ya leida en voz (-1 = ninguna).
    QDateTime m_ultimoRecalculo;    //!< Para no recalcular en bucle.
    int m_vecesRecalculada = 0;

    FlechaGiro *m_flecha = nullptr;
    QLabel *m_lblDistanciaGiro = nullptr;  //!< Distancia al proximo giro, grande.
    QLabel *m_lblCalle = nullptr;          //!< Calle del proximo giro, grande.
    QLabel *m_lblManiobra = nullptr;       //!< Texto de la proxima maniobra.
    QLabel *m_lblRestantes = nullptr;      //!< Distancia y tiempo que quedan.
    QLabel *m_lblAviso = nullptr;          //!< Avisos (recalculo, llegada...).
    QLabel *m_lblVoz = nullptr;            //!< Estado de la voz.
    QListWidget *m_listaManiobras = nullptr;
};

}  // namespace navegacion

#endif  // NAVEGACIONCUBA_VISTACONDUCCION_H_
