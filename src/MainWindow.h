#ifndef NAVEGACIONCUBA_MAINWINDOW_H_
#define NAVEGACIONCUBA_MAINWINDOW_H_

// Ventana principal (MVP): mapa a la izquierda, panel de control a la
// derecha. Todo en codigo, sin .ui: menos piezas que mantener.
//
// El origen de la ruta es siempre el CENTRO del mapa: el usuario mueve el
// mapa hasta el punto de partida y el panel muestra sus coordenadas en vivo.
// El destino se busca por nombre (lugares si hay indice, calles si no) y se
// elige de la lista de resultados.

#include <QLabel>
#include <QLineEdit>
#include <QListWidget>
#include <QMainWindow>
#include <QPushButton>
#include <QComboBox>

#include <memory>

#include "libmapa/MapWidget.h"
#include "libmapa/Places.h"
#include "Geocodificador.h"
#include "MotorRutas.h"

namespace navegacion {
class VistaConduccion;
}  // namespace navegacion

class MainWindow : public QMainWindow {
    Q_OBJECT
public:
    explicit MainWindow(QWidget *parent = nullptr);

private slots:
    void onTextoDestinoCambiado(const QString &texto);
    void onResultadoElegido(QListWidgetItem *item);
    void onCalcularRuta();
    void onConducir();
    void onCentroCambiado(const QGeoCoordinate &centro);

private:
    //! Un resultado de busqueda: guarda de donde salio para poder centrar el
    //! mapa en el (goToPlace / goToStreet / setCenter) al elegirlo.
    struct ResultadoBusqueda {
        enum class Tipo { Lugar, Calle, Geocodificador };
        Tipo tipo;
        int indice;  //!< Indice en m_lugares, m_calles o m_resultadosGeo.
        QString texto;
    };

    void crearPanel(QWidget *panel);
    void actualizarAvisoDatos();
    void buscarDestino(const QString &texto);
    void dibujarRuta(const navegacion::RutaCalculada &calculada,
                     const QGeoCoordinate &origen);
    void limpiarRuta();
    void mostrarInfo(const QString &texto, bool esError);

    libmapa::MapWidget *m_mapa = nullptr;
    navegacion::MotorRutas *m_motor = nullptr;

    // Geocodificador FTS5 (Sprint 3): numeros e intersecciones desde
    // datos/direcciones.sqlitedb. Nulo si el indice no existe: la busqueda
    // cae al camino de la v1 (lugares, luego calles). Se crea en el
    // constructor, despues del mapa (el paso lugar delega en searchPlaces).
    std::unique_ptr<navegacion::Geocodificador> m_geo;
    QVector<navegacion::ResultadoGeocodificador> m_resultadosGeo;

    // Carpeta de datos resuelta (ver resolverDirDatos en MainWindow.cpp):
    // junto al ejecutable en escritorio, Documents/datos en iOS.
    QString m_datosDir;

    QLabel *m_aviso = nullptr;          //!< Aviso de datos que faltan (arriba).
    QLabel *m_lblOrigen = nullptr;      //!< Coordenadas del centro del mapa.
    QLineEdit *m_txtDestino = nullptr;
    QListWidget *m_listaResultados = nullptr;
    QLabel *m_lblDestino = nullptr;
    QComboBox *m_cmbPerfil = nullptr;
    QLabel *m_lblInfo = nullptr;        //!< Distancia/tiempo o error de la ruta.
    QListWidget *m_listaManiobras = nullptr;

    QVector<libmapa::Place> m_lugares;
    QVector<libmapa::Street> m_calles;
    QVector<ResultadoBusqueda> m_resultados;

    QGeoCoordinate m_destino;           //!< Destino elegido de la lista.
    bool m_hayDestino = false;

    // Ultima ruta calculada, para abrirla en la vista de conduccion (Sprint 4).
    // Se guarda tal cual la dio MotorRutas: la vista la recibe, no la calcula.
    navegacion::RutaCalculada m_rutaActual;
    libmapa::RouteProfile m_perfilActual = libmapa::RouteProfile::Car;
    bool m_hayRuta = false;
    QPushButton *m_btnConducir = nullptr;  //!< Abre la vista; solo con ruta.
    navegacion::VistaConduccion *m_vistaConduccion = nullptr;  //!< Una sola vista a la vez.

    // Ids de las entidades de la ruta dibujada (para borrarlas al recalcular).
    qint64 m_idRuta = -1;
    qint64 m_idOrigen = -1;
    qint64 m_idDestino = -1;
};

#endif  // NAVEGACIONCUBA_MAINWINDOW_H_
