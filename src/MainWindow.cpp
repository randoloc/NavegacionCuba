#include "MainWindow.h"

#include <QApplication>
#include <QCoreApplication>
#include <QFile>
#include <QHBoxLayout>
#include <QLocale>
#include <QSplitter>
#include <QStandardPaths>
#include <QStatusBar>
#include <QtMath>
#include <QVBoxLayout>

#include "libmapa/MapFeature.h"
#include "TextoManiobras.h"
#include "VistaConduccion.h"

namespace {

//! La Habana: centro inicial del mapa (el mismo que usa SASN-3).
const QGeoCoordinate kCentroHabana(23.1136, -82.3666);
//! Zoom inicial: el centro de La Habana cabe con sus calles principales.
const int kZoomInicial = 13;
//! Letras minimas para buscar (la libreria devuelve vacio con menos de dos).
const int kMinLetrasBusqueda = 2;
//! Resultados que se muestran como maximo en la lista.
const int kMaxResultados = 10;
//! Capa temporal donde se dibujan la ruta y sus marcadores (no se guarda).
const QString kCapaRuta = QStringLiteral("ruta");
//! Azul de la ruta dibujada, igual que el azul principal de los mapas OSM.
const QColor kColorRuta(0x15, 0x65, 0xc0);
const QColor kColorOrigen(0x2e, 0x7d, 0x32);
const QColor kColorDestino(0xd3, 0x2f, 0x2f);
//! Grosor de la linea de ruta en pixeles.
const double kAnchoRutaPx = 4.0;
//! Radio de los marcadores de origen y destino en pixeles.
const double kRadioMarcadorPx = 8.0;

//! Duracion en espanol: "45 s", "8 min" o "1 h 5 min".
QString formatearDuracion(double segundos)
{
    const int total = qRound(segundos);
    if (total < 60)
        return QStringLiteral("%1 s").arg(total);
    const int minutos = total / 60;
    if (minutos < 60)
        return QStringLiteral("%1 min").arg(minutos);
    return QStringLiteral("%1 h %2 min").arg(minutos / 60).arg(minutos % 60);
}

//! Coordenada en espanol con 4 decimales: "23,1136, -82,3666".
QString formatearCoordenada(const QGeoCoordinate &coord)
{
    const QLocale es(QLocale::Spanish);
    return QStringLiteral("%1, %2")
        .arg(es.toString(coord.latitude(), 'f', 4))
        .arg(es.toString(coord.longitude(), 'f', 4));
}

QLabel *etiquetaSeccion(const QString &texto)
{
    auto *etiqueta = new QLabel(texto);
    QFont fuente = etiqueta->font();
    fuente.setBold(true);
    etiqueta->setFont(fuente);
    return etiqueta;
}

//! Donde estan los datos (mbtiles, lugares, direcciones, mapa.json):
//! 1) junto al ejecutable (escritorio Windows/Mac/Linux, la v1); 2)
//! Documents/datos (iOS: lo que el usuario copia por Finder; en escritorio
//! casi nunca existe, asi que no cambia nada ahi). Si no hay nada en
//! ninguno, se devuelve el de junto al ejecutable para que el aviso diga
//! donde tiene que ir. En iOS el interior del .app es de solo lectura y
//! la app no puede llevar los datos dentro (el .ipa saldria de ~8 MB y el
//! mapa se quedaria congelado); por eso Documents es el sitio.
//! Se mira el mbtiles, no la carpeta: una carpeta vacia no vale.
QString resolverDirDatos()
{
    const QString junto = QCoreApplication::applicationDirPath()
        + QStringLiteral("/datos");
    if (QFile::exists(junto + QStringLiteral("/habana-centro.mbtiles")))
        return junto;
    const QString documentos = QStandardPaths::writableLocation(
        QStandardPaths::DocumentsLocation) + QStringLiteral("/datos");
    if (QFile::exists(documentos + QStringLiteral("/habana-centro.mbtiles")))
        return documentos;
    return junto;
}

}  // namespace

MainWindow::MainWindow(QWidget *parent) : QMainWindow(parent)
{
    setWindowTitle(tr("NavegacionCuba — MVP"));
    resize(1100, 700);

    // --- Paquete de datos: datos/ junto al ejecutable en escritorio,
    // Documents/datos en iOS (ver resolverDirDatos). Si el fichero no
    // esta, la app NO se cierra: abre con el mapa base vacio y lo dice en
    // el aviso de arriba (ver actualizarAvisoDatos).
    m_datosDir = resolverDirDatos();
    const QString datosDir = m_datosDir;
    const QString mbtiles = datosDir + QStringLiteral("/habana-centro.mbtiles");
    const QString lugaresDb = datosDir + QStringLiteral("/lugares.sqlitedb");
    const QString direccionesDb = datosDir + QStringLiteral("/direcciones.sqlitedb");

    libmapa::MapConfig cfg;
    cfg.dataDir = datosDir;  // mapa.json declara base, overlay y lugares.
    cfg.initialCenter = kCentroHabana;
    cfg.initialZoom = kZoomInicial;
    // Sin autoguardado de entidades: la app no dibuja nada persistente (la
    // ruta va en una capa temporal); asi no aparece una BD de entidades nueva
    // en cada arranque, como le pasaba a SASN-3 (ver su comentario en
    // cuiprincipal.cpp). El guardado explicito seguiria funcionando.
    cfg.autosaveFeatures = false;
    if (QFile::exists(lugaresDb))
        cfg.placesDbFile = lugaresDb;  // Tiene prioridad sobre la del paquete.

    m_mapa = new libmapa::MapWidget(cfg, this);
    m_motor = new navegacion::MotorRutas(m_mapa);

    // Geocodificador FTS5 (Sprint 3): solo si el indice existe y abre.
    // Sin el, la busqueda cae al camino de la v1 (lugares, luego calles).
    // El paso lugar delega en searchPlaces del mapa, que es el mismo
    // indice de lugares que ya usaba la v1.
    if (QFile::exists(direccionesDb)) {
        m_geo.reset(new navegacion::Geocodificador(direccionesDb));
        if (m_geo->listo()) {
            m_geo->setBuscadorLugares([this](const QString &t, int l) {
                return m_mapa->searchPlaces(t, l);
            });
        }
    }

    // Capa temporal para la ruta: se crea una sola vez; dibujarRuta la rellena.
    m_mapa->addFeatureLayer(kCapaRuta, tr("Ruta"));
    m_mapa->setFeatureLayerTransient(kCapaRuta, true);

    // --- Ventana: aviso + mapa a la izquierda y panel a la derecha -----------
    auto *central = new QWidget(this);
    auto *layoutCentral = new QVBoxLayout(central);
    layoutCentral->setContentsMargins(0, 0, 0, 0);
    layoutCentral->setSpacing(0);

    m_aviso = new QLabel(central);
    m_aviso->setWordWrap(true);
    m_aviso->setMargin(6);
    m_aviso->setStyleSheet(QStringLiteral(
        "background-color: #fff3cd; color: #664d03; border-bottom: 1px solid #ffecb5;"));
    m_aviso->hide();
    layoutCentral->addWidget(m_aviso);

    auto *splitter = new QSplitter(Qt::Horizontal, central);
    splitter->addWidget(m_mapa);
    auto *panel = new QWidget(splitter);
    crearPanel(panel);
    splitter->addWidget(panel);
    splitter->setStretchFactor(0, 1);
    splitter->setStretchFactor(1, 0);
    splitter->setSizes({800, 300});
    layoutCentral->addWidget(splitter);
    setCentralWidget(central);

    connect(m_mapa, &libmapa::MapWidget::centerChanged,
            this, &MainWindow::onCentroCambiado);
    onCentroCambiado(m_mapa->center());

    actualizarAvisoDatos();
    statusBar()->showMessage(m_mapa->isReady() ? tr("Mapa listo.")
                                               : tr("Mapa sin datos: falta el extracto vectorial."));
}

void MainWindow::crearPanel(QWidget *panel)
{
    auto *layout = new QVBoxLayout(panel);
    layout->setContentsMargins(8, 8, 8, 8);

    // --- Origen: el centro del mapa ------------------------------------------
    layout->addWidget(etiquetaSeccion(tr("Origen")));
    m_lblOrigen = new QLabel(panel);
    layout->addWidget(m_lblOrigen);
    auto *ayudaOrigen = new QLabel(tr("El origen es el centro del mapa: mueve el mapa "
                                      "hasta el punto de partida."), panel);
    ayudaOrigen->setWordWrap(true);
    layout->addWidget(ayudaOrigen);

    // --- Destino: busqueda por nombre ----------------------------------------
    layout->addWidget(etiquetaSeccion(tr("Destino")));
    m_txtDestino = new QLineEdit(panel);
    // Con el geocodificador FTS5 (Sprint 3) se puede escribir una direccion
    // como se dice en Cuba: numero («Calle 23 #456») o interseccion
    // («23 e/ 12 y 14»). Sin el indice, queda la busqueda de la v1.
    m_txtDestino->setPlaceholderText((m_geo && m_geo->listo())
        ? tr("Buscar dirección, calle o lugar…")
        : m_mapa->hasPlaces()
        ? tr("Buscar ciudad, pueblo, aeropuerto…")
        : tr("Buscar calle…"));
    m_txtDestino->setClearButtonEnabled(true);
    layout->addWidget(m_txtDestino);
    connect(m_txtDestino, &QLineEdit::textChanged,
            this, &MainWindow::onTextoDestinoCambiado);
    connect(m_txtDestino, &QLineEdit::returnPressed, [this] {
        buscarDestino(m_txtDestino->text());
    });

    m_listaResultados = new QListWidget(panel);
    layout->addWidget(m_listaResultados);
    connect(m_listaResultados, &QListWidget::itemClicked,
            this, &MainWindow::onResultadoElegido);

    m_lblDestino = new QLabel(tr("Destino: —"), panel);
    m_lblDestino->setWordWrap(true);
    layout->addWidget(m_lblDestino);

    // --- Perfil: los cuatro, con las velocidades y restricciones de cada uno.
    layout->addWidget(etiquetaSeccion(tr("Perfil")));
    m_cmbPerfil = new QComboBox(panel);
    for (libmapa::RouteProfile perfil :
         {libmapa::RouteProfile::Car, libmapa::RouteProfile::Moto,
          libmapa::RouteProfile::Bicycle, libmapa::RouteProfile::Foot}) {
        m_cmbPerfil->addItem(navegacion::nombrePerfil(perfil),
                             static_cast<int>(perfil));
    }
    layout->addWidget(m_cmbPerfil);

    auto *btnRuta = new QPushButton(tr("Calcular ruta"), panel);
    btnRuta->setDefault(true);
    layout->addWidget(btnRuta);
    connect(btnRuta, &QPushButton::clicked, this, &MainWindow::onCalcularRuta);

    // Conducir (Sprint 4): abre la vista de conduccion con la ruta calculada.
    // Empieza desactivado: sin ruta no hay nada que seguir.
    m_btnConducir = new QPushButton(tr("Conducir"), panel);
    m_btnConducir->setEnabled(false);
    layout->addWidget(m_btnConducir);
    connect(m_btnConducir, &QPushButton::clicked, this, &MainWindow::onConducir);

    // --- Resultado de la ruta -------------------------------------------------
    m_lblInfo = new QLabel(tr("Sin ruta calculada."), panel);
    m_lblInfo->setWordWrap(true);
    layout->addWidget(m_lblInfo);

    // --- Maniobras: se llenan al calcular la ruta ------------------------------
    layout->addWidget(etiquetaSeccion(tr("Maniobras")));
    m_listaManiobras = new QListWidget(panel);
    auto *sinManiobras = new QListWidgetItem(tr("Las maniobras aparecerán al calcular una ruta."));
    sinManiobras->setFlags(Qt::NoItemFlags);
    m_listaManiobras->addItem(sinManiobras);
    layout->addWidget(m_listaManiobras);

    layout->addStretch(1);
}

void MainWindow::actualizarAvisoDatos()
{
    // Aviso claro, sin cerrar la app: lo que falta y donde tiene que ir.
    QStringList avisos;
    const QString mbtiles = m_datosDir + QStringLiteral("/habana-centro.mbtiles");
    if (!QFile::exists(mbtiles)) {
        avisos << tr("Falta datos/habana-centro.mbtiles: junto al ejecutable "
                     "en escritorio, o en Documents/datos en iOS (Finder > "
                     "iPhone > Archivos > NavegacionCuba). El mapa se abre "
                     "vacío. Copia ahí tu extracto vectorial de La Habana "
                     "(OpenMapTiles).");
    }
    if (!m_mapa->isReady())
        avisos << tr("El mapa no pudo abrir ninguna base de datos.");
    // Lo que la libreria encontro mal en el paquete (fichero que falta, base
    // que no abre...): el mapa arranca igual con lo que si funciona.
    for (const QString &aviso : m_mapa->dataWarnings())
        avisos << aviso;
    if (avisos.isEmpty()) {
        m_aviso->hide();
        return;
    }
    m_aviso->setText(avisos.join(QStringLiteral("\n")));
    m_aviso->show();
}

void MainWindow::onTextoDestinoCambiado(const QString &texto)
{
    if (texto.trimmed().length() < kMinLetrasBusqueda) {
        m_listaResultados->clear();
        m_resultados.clear();
        return;
    }
    buscarDestino(texto);
}

void MainWindow::buscarDestino(const QString &texto)
{
    m_listaResultados->clear();
    m_resultados.clear();
    m_lugares.clear();
    m_calles.clear();
    m_resultadosGeo.clear();

    const QString limpio = texto.trimmed();
    if (limpio.length() < kMinLetrasBusqueda)
        return;

    // Con el geocodificador FTS5 (Sprint 3) una sola llamada cubre numero,
    // interseccion, calle y lugar, en ese orden: es la busqueda que pide
    // el MVP («Calle 23 #456», «23 e/ 12 y 14»). Sin indice, queda el
    // camino de la v1: lugares si hay indice; si no, calles del vectorial.
    if (m_geo && m_geo->listo()) {
        m_resultadosGeo = m_geo->buscar(limpio, kMaxResultados);
        for (int i = 0; i < m_resultadosGeo.size(); ++i) {
            const navegacion::ResultadoGeocodificador &r = m_resultadosGeo.at(i);
            m_resultados.append({ResultadoBusqueda::Tipo::Geocodificador, i, r.texto});
            m_listaResultados->addItem(r.texto);
        }
    } else if (m_mapa->hasPlaces()) {
        m_lugares = m_mapa->searchPlaces(limpio, kMaxResultados);
        for (int i = 0; i < m_lugares.size(); ++i) {
            const libmapa::Place &lugar = m_lugares.at(i);
            const QString textoResultado = QStringLiteral("%1 (%2)")
                .arg(lugar.name, lugar.typeLabel());
            m_resultados.append({ResultadoBusqueda::Tipo::Lugar, i, textoResultado});
            m_listaResultados->addItem(textoResultado);
        }
    } else if (m_mapa->canSearchStreets()) {
        m_calles = m_mapa->searchStreets(limpio, kMaxResultados);
        for (int i = 0; i < m_calles.size(); ++i) {
            const libmapa::Street &calle = m_calles.at(i);
            const QString textoResultado = QStringLiteral("%1 (%2)")
                .arg(calle.name, calle.typeLabel());
            m_resultados.append({ResultadoBusqueda::Tipo::Calle, i, textoResultado});
            m_listaResultados->addItem(textoResultado);
        }
    }

    if (m_resultados.isEmpty()) {
        auto *vacio = new QListWidgetItem(
            m_mapa->hasPlaces() || m_mapa->canSearchStreets()
                ? tr("Sin resultados para «%1».").arg(limpio)
                : tr("Búsqueda no disponible: falta el índice de lugares "
                     "y el mapa vectorial."));
        vacio->setFlags(Qt::NoItemFlags);
        m_listaResultados->addItem(vacio);
    }
}

void MainWindow::onResultadoElegido(QListWidgetItem *item)
{
    const int fila = m_listaResultados->row(item);
    if (fila < 0 || fila >= m_resultados.size())
        return;  // El item "sin resultados" no es elegible.
    const ResultadoBusqueda resultado = m_resultados.at(fila);
    if (resultado.tipo == ResultadoBusqueda::Tipo::Geocodificador) {
        // Numero, interseccion, calle o lugar del FTS5: la posicion ya
        // viene resuelta; solo hay que centrar el mapa en ella.
        const navegacion::ResultadoGeocodificador &r = m_resultadosGeo.at(resultado.indice);
        m_destino = r.posicion;
        m_lblDestino->setText(tr("Destino: %1").arg(r.texto));
        m_mapa->setCenter(r.posicion);
    } else if (resultado.tipo == ResultadoBusqueda::Tipo::Lugar) {
        const libmapa::Place &lugar = m_lugares.at(resultado.indice);
        m_destino = lugar.coordinate;
        m_lblDestino->setText(tr("Destino: %1 (%2)").arg(lugar.name, lugar.typeLabel()));
        m_mapa->goToPlace(lugar);
    } else {
        const libmapa::Street &calle = m_calles.at(resultado.indice);
        m_destino = calle.nearest;
        m_lblDestino->setText(tr("Destino: %1 (%2)").arg(calle.name, calle.typeLabel()));
        m_mapa->goToStreet(calle);
    }
    m_hayDestino = true;
}

void MainWindow::onCalcularRuta()
{
    if (!m_hayDestino) {
        mostrarInfo(tr("Elige un destino de la lista de resultados."), true);
        return;
    }
    const QGeoCoordinate origen = m_mapa->center();
    const auto perfil = static_cast<libmapa::RouteProfile>(
        m_cmbPerfil->currentData().toInt());
    const navegacion::RutaCalculada calculada = m_motor->ruta(origen, m_destino, perfil);
    if (!calculada.ok()) {
        limpiarRuta();
        m_hayRuta = false;
        m_btnConducir->setEnabled(false);
        mostrarInfo(tr("No hay ruta: %1").arg(calculada.error), true);
        return;
    }
    // La ruta queda guardada para la vista de conduccion (Sprint 4): el
    // boton Conducir la abre tal cual, sin recalcularla.
    m_rutaActual = calculada;
    m_perfilActual = perfil;
    m_hayRuta = true;
    m_btnConducir->setEnabled(true);
    dibujarRuta(calculada, origen);
    mostrarInfo(tr("Distancia: %1 · Tiempo estimado: %2")
                    .arg(navegacion::formatearDistancia(calculada.ruta.distanceM),
                         formatearDuracion(calculada.ruta.durationS)),
                false);
    // Maniobras: el texto en espanol se genera en la app (TextoManiobras) a
    // partir de la maniobra estructurada; las muy juntas se muestran tal cual.
    m_listaManiobras->clear();
    if (calculada.maniobras.isEmpty()) {
        auto *sinManiobras = new QListWidgetItem(tr("Sin maniobras."));
        sinManiobras->setFlags(Qt::NoItemFlags);
        m_listaManiobras->addItem(sinManiobras);
    } else {
        for (const libmapa::Maneuver &maniobra : calculada.maniobras)
            m_listaManiobras->addItem(navegacion::textoManiobra(maniobra));
    }
}

void MainWindow::onConducir()
{
    if (!m_hayRuta)
        return;
    // Una sola vista de conduccion a la vez: si ya esta abierta, se trae al
    // frente en vez de abrir otra encima.
    if (m_vistaConduccion) {
        m_vistaConduccion->show();
        m_vistaConduccion->raise();
        m_vistaConduccion->activateWindow();
        return;
    }
    auto *vista = new navegacion::VistaConduccion(m_motor, this);
    m_vistaConduccion = vista;
    connect(vista, &navegacion::VistaConduccion::salirSolicitado, this, [this, vista] {
        m_vistaConduccion = nullptr;
        vista->deleteLater();  // La vista ya se cerro en onSalir; aqui solo se libera.
    });
    vista->iniciar(m_rutaActual, m_perfilActual, m_destino);
    vista->show();
}

void MainWindow::onCentroCambiado(const QGeoCoordinate &centro)
{
    m_lblOrigen->setText(tr("Centro del mapa: %1").arg(formatearCoordenada(centro)));
}

void MainWindow::dibujarRuta(const navegacion::RutaCalculada &calculada,
                             const QGeoCoordinate &origen)
{
    limpiarRuta();

    libmapa::MapFeature ruta;
    ruta.layerId = kCapaRuta;
    ruta.kind = libmapa::GeometryKind::Polyline;
    ruta.type = QStringLiteral("ruta");
    ruta.name = tr("Ruta");
    ruta.geometry = calculada.ruta.path;
    ruta.style.lineColor = kColorRuta;
    ruta.style.lineWidth = kAnchoRutaPx;
    m_idRuta = m_mapa->addFeature(ruta);

    libmapa::MapFeature marcadorOrigen;
    marcadorOrigen.layerId = kCapaRuta;
    marcadorOrigen.kind = libmapa::GeometryKind::Point;
    marcadorOrigen.type = QStringLiteral("origen");
    marcadorOrigen.name = tr("Origen");
    marcadorOrigen.geometry = {origen};
    marcadorOrigen.style.lineColor = kColorOrigen;
    marcadorOrigen.style.pointRadiusPx = kRadioMarcadorPx;
    m_idOrigen = m_mapa->addFeature(marcadorOrigen);

    libmapa::MapFeature marcadorDestino;
    marcadorDestino.layerId = kCapaRuta;
    marcadorDestino.kind = libmapa::GeometryKind::Point;
    marcadorDestino.type = QStringLiteral("destino");
    marcadorDestino.name = tr("Destino");
    marcadorDestino.geometry = {m_destino};
    marcadorDestino.style.lineColor = kColorDestino;
    marcadorDestino.style.pointRadiusPx = kRadioMarcadorPx;
    m_idDestino = m_mapa->addFeature(marcadorDestino);
}

void MainWindow::limpiarRuta()
{
    // -1 = no hay nada que borrar (addFeature devuelve -1 si falla).
    if (m_idRuta >= 0)
        m_mapa->removeFeature(m_idRuta);
    if (m_idOrigen >= 0)
        m_mapa->removeFeature(m_idOrigen);
    if (m_idDestino >= 0)
        m_mapa->removeFeature(m_idDestino);
    m_idRuta = m_idOrigen = m_idDestino = -1;
}

void MainWindow::mostrarInfo(const QString &texto, bool esError)
{
    m_lblInfo->setText(texto);
    m_lblInfo->setStyleSheet(esError ? QStringLiteral("color: #b3261e;")
                                     : QString());
}
