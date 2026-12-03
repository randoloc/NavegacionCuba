#include "VistaConduccion.h"

#include <QComboBox>
#include <QHBoxLayout>
#include <QPainter>
#include <QPainterPath>
#include <QVBoxLayout>
#include <QtMath>

#include "TextoManiobras.h"

namespace navegacion {

namespace {
//! Distancia a la que se lee la maniobra en voz alta. 200 m dan tiempo a
//! prepararse en ciudad sin que la indicacion llegue tan pronto que se
//! olvide; en carretera sobran, pero esta app nace para ciudad.
const double kUmbralVozM = 200.0;
//! Distancia al trazado que se tolera antes de dar por perdido el camino.
//! 50 m cubren el error del GPS en ciudad y los carriles anchos, sin dejar
//! que uno se aleje calles enteras antes de recalcular.
const double kUmbralFueraDeRutaM = 50.0;
//! Tiempo minimo entre dos recalculos. Sin el, un GPS ruidoso o una ruta
//! que no encuentra camino recalcularia en bucle, una vez por segundo.
const int kIntervaloMinimoRecalculoS = 30;
//! Margen para dar una maniobra por superada: si ya se paso su punto por
//! mas de esto, la proxima es la siguiente. Evita que la vista se quede
//! senalando un giro que quedo atras por el error del GPS.
const double kMargenManiobraSuperadaM = 10.0;
//! Distancia a la que se da por llegado al destino y se anuncia la llegada.
const double kUmbralLlegadaM = 50.0;
//! Metros por grado de latitud (aprox. esferica, suficiente para proyectar
//! puntos sobre tramos de decenas de metros).
const double kMetrosPorGrado = 111320.0;

//! Texto con la primera letra en minuscula («Gira...» -> «gira...»), para
//! empalmarlo tras «En 200 m, ...» sin que suene a frase nueva. Solo toca
//! la primera letra: los nombres de calle conservan su mayuscula.
QString conMinusculaInicial(const QString &texto)
{
    if (texto.isEmpty())
        return texto;
    QString salida = texto;
    salida[0] = salida.at(0).toLower();
    return salida;
}

//! «En 200 m, gira a la derecha en Calle 23»: la frase que lee la voz.
//! Lleva la distancia por delante para que el conductor sepa CUANTO falta,
//! no solo QUE tiene que hacer.
QString textoVozManiobra(const libmapa::Maneuver &maniobra, double distanciaM)
{
    return QStringLiteral("En %1, %2")
        .arg(formatearDistancia(distanciaM), conMinusculaInicial(textoManiobra(maniobra)));
}

}  // namespace

// --- FlechaGiro ---------------------------------------------------------------

FlechaGiro::FlechaGiro(QWidget *parent) : QWidget(parent)
{
    setMinimumSize(140, 140);
    setSizePolicy(QSizePolicy::Fixed, QSizePolicy::Fixed);
}

void FlechaGiro::setManiobra(libmapa::ManeuverType tipo, double anguloGrados)
{
    if (tipo == m_tipo && qFuzzyCompare(anguloGrados + 1.0, m_anguloGrados + 1.0))
        return;
    m_tipo = tipo;
    m_anguloGrados = anguloGrados;
    update();
}

void FlechaGiro::paintEvent(QPaintEvent * /*event*/)
{
    QPainter p(this);
    p.setRenderHint(QPainter::Antialiasing);
    // Flecha azul gruesa sobre fondo claro: se ve de un vistazo conduciendo.
    // El color es el mismo azul de la ruta del mapa principal.
    const QColor colorFlecha(0x15, 0x65, 0xc0);
    p.setPen(QPen(colorFlecha, 14, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
    p.setBrush(colorFlecha);

    const double cx = width() / 2.0;
    const double cy = height() / 2.0;
    const double radio = qMin(width(), height()) * 0.38;

    if (m_tipo == libmapa::ManeuverType::Arrive) {
        // Llegada: un punto de destino (circulo con centro), no una flecha.
        p.setPen(QPen(colorFlecha, 6));
        p.setBrush(Qt::NoBrush);
        p.drawEllipse(QPointF(cx, cy), radio, radio);
        p.setBrush(colorFlecha);
        p.drawEllipse(QPointF(cx, cy), 10, 10);
        return;
    }
    if (m_tipo == libmapa::ManeuverType::RoundaboutEnter
        || m_tipo == libmapa::ManeuverType::RoundaboutExit) {
        // Rotonda: circulo con punta de flecha. Reservado (la libreria no las
        // emite todavia), pero la flecha ya queda lista.
        p.setPen(QPen(colorFlecha, 10, Qt::SolidLine, Qt::RoundCap));
        p.setBrush(Qt::NoBrush);
        p.drawArc(QRectF(cx - radio, cy - radio, 2 * radio, 2 * radio), 30 * 16, 270 * 16);
        QPolygonF punta;
        punta << QPointF(cx + radio, cy) << QPointF(cx + radio - 18, cy - 8)
              << QPointF(cx + radio - 18, cy + 8);
        p.setBrush(colorFlecha);
        p.drawPolygon(punta);
        return;
    }

    // Giro normal: el trazado sale de abajo, sube hasta el centro y se dobla
    // en la direccion del angulo (positivo = derecha, negativo = izquierda).
    // El cambio de sentido dibuja la U entera en vez de una flecha doblada.
    const double angulo = m_tipo == libmapa::ManeuverType::UTurn
        ? 180.0 : qBound(-170.0, m_anguloGrados, 170.0);
    const double rad = qDegreesToRadians(angulo);
    // Direccion final: el vector (0,-1) (hacia arriba) girado el angulo.
    const double dx = qSin(rad);
    const double dy = -qCos(rad);
    const QPointF inicio(cx, cy + radio);
    const QPointF codo(cx, cy);
    const QPointF puntaFlecha(cx + dx * radio, cy + dy * radio);

    QPainterPath camino;
    camino.moveTo(inicio);
    camino.lineTo(codo);
    if (m_tipo == libmapa::ManeuverType::UTurn) {
        // La U: del codo se va a la izquierda y se baja, para que se vea el
        // giro de 180 grados y no una flecha recta hacia abajo.
        camino.lineTo(QPointF(cx - radio * 0.7, cy));
        camino.lineTo(QPointF(cx - radio * 0.7, cy + radio));
    } else {
        camino.lineTo(puntaFlecha);
    }
    p.drawPath(camino);

    // Punta de flecha (triangulo) orientada en la direccion final.
    const double largoPunta = 26.0;
    const double anchoPunta = 22.0;
    // Base de la punta: un poco antes del extremo, sobre el ultimo tramo.
    QPointF dirFinal;
    if (m_tipo == libmapa::ManeuverType::UTurn)
        dirFinal = QPointF(0.0, 1.0);  // La U acaba bajando.
    else
        dirFinal = QPointF(dx, dy);
    const QPointF extremo = m_tipo == libmapa::ManeuverType::UTurn
        ? QPointF(cx - radio * 0.7, cy + radio) : puntaFlecha;
    const QPointF base = extremo - dirFinal * largoPunta;
    const QPointF perp(-dirFinal.y(), dirFinal.x());
    QPolygonF triangulo;
    triangulo << extremo << (base + perp * anchoPunta / 2.0)
              << (base - perp * anchoPunta / 2.0);
    p.setPen(Qt::NoPen);
    p.drawPolygon(triangulo);
}

// --- VistaConduccion ----------------------------------------------------------

VistaConduccion::VistaConduccion(MotorRutas *motor, QWidget *parent)
    : QWidget(parent), m_motor(motor)
{
    setWindowTitle(tr("NavegacionCuba — Conduciendo"));
    setWindowFlags(Qt::Window);  // Ventana propia, no un panel incrustado.
    resize(480, 640);

    auto *layout = new QVBoxLayout(this);

    m_lblAviso = new QLabel(this);
    m_lblAviso->setWordWrap(true);
    m_lblAviso->hide();
    layout->addWidget(m_lblAviso);

    // --- Proximo giro, EN GRANDE ---------------------------------------------
    auto *filaGiro = new QHBoxLayout();
    m_flecha = new FlechaGiro(this);
    filaGiro->addWidget(m_flecha);
    auto *colGiro = new QVBoxLayout();
    m_lblDistanciaGiro = new QLabel(tr("—"), this);
    QFont fuenteDistancia = m_lblDistanciaGiro->font();
    fuenteDistancia.setPointSize(36);
    fuenteDistancia.setBold(true);
    m_lblDistanciaGiro->setFont(fuenteDistancia);
    colGiro->addWidget(m_lblDistanciaGiro);
    m_lblCalle = new QLabel(tr("—"), this);
    QFont fuenteCalle = m_lblCalle->font();
    fuenteCalle.setPointSize(24);
    fuenteCalle.setBold(true);
    m_lblCalle->setFont(fuenteCalle);
    m_lblCalle->setWordWrap(true);
    colGiro->addWidget(m_lblCalle);
    m_lblManiobra = new QLabel(tr("Sin ruta."), this);
    m_lblManiobra->setWordWrap(true);
    QFont fuenteManiobra = m_lblManiobra->font();
    fuenteManiobra.setPointSize(16);
    m_lblManiobra->setFont(fuenteManiobra);
    colGiro->addWidget(m_lblManiobra);
    colGiro->addStretch(1);
    filaGiro->addLayout(colGiro);
    filaGiro->addStretch(1);
    layout->addLayout(filaGiro);

    // --- Lo que queda ---------------------------------------------------------
    m_lblRestantes = new QLabel(tr("—"), this);
    QFont fuenteRestantes = m_lblRestantes->font();
    fuenteRestantes.setPointSize(16);
    fuenteRestantes.setBold(true);
    m_lblRestantes->setFont(fuenteRestantes);
    layout->addWidget(m_lblRestantes);

    m_lblVoz = new QLabel(this);
    layout->addWidget(m_lblVoz);

    // --- Maniobras que quedan --------------------------------------------------
    auto *tituloLista = new QLabel(tr("Maniobras restantes"), this);
    QFont fuenteTitulo = tituloLista->font();
    fuenteTitulo.setBold(true);
    tituloLista->setFont(fuenteTitulo);
    layout->addWidget(tituloLista);
    m_listaManiobras = new QListWidget(this);
    layout->addWidget(m_listaManiobras);

    // --- Controles --------------------------------------------------------------
    auto *filaControles = new QHBoxLayout();
    auto *lblSimulacion = new QLabel(tr("GPS simulado:"), this);
    filaControles->addWidget(lblSimulacion);
    auto *cmbFactor = new QComboBox(this);
    // Multiplicar la marcha sirve para probar rutas largas sin esperar: a
    // x10 una ruta de 23 min se recorre en ~2 min. El valor por defecto es
    // la marcha real (x1).
    cmbFactor->addItem(tr("x1 (real)"), 1.0);
    cmbFactor->addItem(tr("x5"), 5.0);
    cmbFactor->addItem(tr("x10"), 10.0);
    cmbFactor->addItem(tr("x50"), 50.0);
    filaControles->addWidget(cmbFactor);
    connect(cmbFactor, QOverload<int>::of(&QComboBox::currentIndexChanged),
            this, &VistaConduccion::onFactorCambiado);
    filaControles->addStretch(1);
    auto *btnSalir = new QPushButton(tr("Salir"), this);
    btnSalir->setMinimumHeight(48);
    connect(btnSalir, &QPushButton::clicked, this, &VistaConduccion::onSalir);
    filaControles->addWidget(btnSalir);
    layout->addLayout(filaControles);

    connect(&m_gps, &GpsFalso::posicionActualizada,
            this, &VistaConduccion::onPosicionActualizada);
    connect(&m_gps, &GpsFalso::llegadoADestino,
            this, &VistaConduccion::onLlegadoADestino);
}

void VistaConduccion::iniciar(const RutaCalculada &ruta, libmapa::RouteProfile perfil,
                              const QGeoCoordinate &destino, double factorVelocidad)
{
    detener();
    if (!ruta.ok()) {
        mostrarAviso(tr("No se puede conducir sin una ruta valida."), true);
        return;
    }
    m_ruta = ruta;
    m_perfil = perfil;
    m_destino = destino;
    m_hayRuta = true;
    m_llegado = false;
    m_recorridoM = 0.0;
    m_indiceProxima = -1;
    m_indiceAnunciado = -1;
    m_vecesRecalculada = 0;
    m_ultimoRecalculo = QDateTime();
    m_lblAviso->hide();
    m_lblVoz->setText(m_voz.disponible()
        ? tr("Voz: activa (español).")
        : tr("Voz: no disponible en este equipo; las indicaciones se muestran en pantalla."));
    actualizarProximaManiobra();
    actualizarLista();
    actualizarRestantes();
    // El GPS simulado arranca en el origen del trazado y avanza solo.
    m_gps.iniciar(ruta.ruta.path, perfil, 0.0, factorVelocidad);
}

void VistaConduccion::setGpsActivo(bool activo)
{
    if (!m_hayRuta)
        return;
    if (activo)
        m_gps.iniciar(m_ruta.ruta.path, m_perfil);
    else
        m_gps.parar();
}

void VistaConduccion::detener()
{
    m_gps.parar();
    m_voz.parar();
    m_hayRuta = false;
}

const libmapa::Maneuver *VistaConduccion::proximaManiobra() const
{
    if (!m_hayRuta || m_indiceProxima < 0
        || m_indiceProxima >= m_ruta.maniobras.size())
        return nullptr;
    return &m_ruta.maniobras.at(m_indiceProxima);
}

double VistaConduccion::distanciaAProximaM() const
{
    const libmapa::Maneuver *proxima = proximaManiobra();
    if (!proxima)
        return -1.0;
    return qMax(0.0, proxima->distanceM - m_recorridoM);
}

double VistaConduccion::distanciaRestanteM() const
{
    if (!m_hayRuta)
        return -1.0;
    return qMax(0.0, m_ruta.ruta.distanceM - m_recorridoM);
}

void VistaConduccion::simularPosicion(const QGeoCoordinate &posicion, double rumboGrados)
{
    onPosicionActualizada(posicion, rumboGrados);
}

void VistaConduccion::onPosicionActualizada(const QGeoCoordinate &posicion,
                                            double /*rumboGrados*/)
{
    if (!m_hayRuta || m_llegado)
        return;
    // 1) Donde estoy sobre el trazado (o lejos de el).
    const Proyeccion proy = proyectarSobreTrazado(posicion);
    m_recorridoM = proy.recorridoM;
    // 2) Si me sali, recalcular (con pausa entre intentos). Si el recalculo
    // sale bien, la ruta cambia y el recorrido se resetea al nuevo trazado.
    if (proy.distanciaATrazadoM > kUmbralFueraDeRutaM) {
        recalcularSiFueraDeRuta(posicion);
        if (!m_hayRuta)
            return;
        // Tras recalcular, la posicion se vuelve a proyectar sobre el nuevo
        // trazado para no arrastrar el recorrido de la ruta vieja.
        m_recorridoM = proyectarSobreTrazado(posicion).recorridoM;
    }
    // 3) Proximo giro, lista, restantes y voz con la posicion actualizada.
    actualizarProximaManiobra();
    actualizarLista();
    actualizarRestantes();
    anunciarSiToca();
    if (distanciaRestanteM() <= kUmbralLlegadaM)
        onLlegadoADestino();
}

void VistaConduccion::onLlegadoADestino()
{
    if (!m_hayRuta || m_llegado)
        return;
    m_llegado = true;
    m_gps.parar();
    m_lblDistanciaGiro->setText(tr("Llegada"));
    m_lblCalle->setText(tr("Destino"));
    m_lblManiobra->setText(tr("Has llegado a tu destino."));
    m_flecha->setManiobra(libmapa::ManeuverType::Arrive, 0.0);
    m_voz.decir(QStringLiteral("Has llegado a tu destino."));
    mostrarAviso(tr("Has llegado a tu destino."), false);
}

void VistaConduccion::onSalir()
{
    detener();
    emit salirSolicitado();
    close();
}

void VistaConduccion::onFactorCambiado(int indice)
{
    Q_UNUSED(indice);
    // El combo guarda el factor en sus datos; se aplica en caliente al GPS
    // simulado, sin reiniciar la ruta ni perder el recorrido.
    const auto *combo = qobject_cast<QComboBox *>(sender());
    if (!combo || !m_gps.activo())
        return;
    m_gps.setFactorVelocidad(combo->currentData().toDouble());
}

VistaConduccion::Proyeccion VistaConduccion::proyectarSobreTrazado(
    const QGeoCoordinate &posicion) const
{
    Proyeccion mejor;
    mejor.distanciaATrazadoM = 1e12;  // Sin trazado no hay proyeccion valida.
    const QVector<QGeoCoordinate> &trazado = m_ruta.ruta.path;
    if (trazado.size() < 2)
        return mejor;
    // Proyeccion punto-segmento en coordenadas planas locales: se busca el
    // punto del trazado mas cercano y los metros andados hasta el. Medir
    // solo a los vertices fallaria en tramos largos (la posicion cae en
    // medio del tramo, lejos de ambos extremos).
    const double latRef = posicion.latitude();
    const double kx = kMetrosPorGrado * qCos(qDegreesToRadians(latRef));
    const double px = posicion.longitude() * kx;
    const double py = posicion.latitude() * kMetrosPorGrado;
    double acumuladoM = 0.0;
    for (int i = 0; i + 1 < trazado.size(); ++i) {
        const QGeoCoordinate &a = trazado.at(i);
        const QGeoCoordinate &b = trazado.at(i + 1);
        const double ax = a.longitude() * kx;
        const double ay = a.latitude() * kMetrosPorGrado;
        const double bx = b.longitude() * kx;
        const double by = b.latitude() * kMetrosPorGrado;
        const double vx = bx - ax;
        const double vy = by - ay;
        const double largo2 = vx * vx + vy * vy;
        // Fraccion del punto proyectado sobre el segmento (0 = a, 1 = b),
        // recortada al segmento: fuera de el, lo mas cercano es un extremo.
        double f = 0.0;
        if (largo2 > 0.0)
            f = qBound(0.0, ((px - ax) * vx + (py - ay) * vy) / largo2, 1.0);
        const double qx = ax + f * vx;
        const double qy = ay + f * vy;
        const double dist = qSqrt((px - qx) * (px - qx) + (py - qy) * (py - qy));
        if (dist < mejor.distanciaATrazadoM) {
            mejor.distanciaATrazadoM = dist;
            mejor.recorridoM = acumuladoM + f * qSqrt(largo2);
        }
        acumuladoM += qSqrt(largo2);
    }
    return mejor;
}

void VistaConduccion::actualizarProximaManiobra()
{
    // La proxima es la primera maniobra cuyo punto queda por delante del
    // recorrido, con margen: un giro que quedo 10 m atras ya no es proximo.
    int indice = -1;
    for (int i = 0; i < m_ruta.maniobras.size(); ++i) {
        if (m_ruta.maniobras.at(i).distanceM > m_recorridoM - kMargenManiobraSuperadaM) {
            indice = i;
            break;
        }
    }
    m_indiceProxima = indice;
    const libmapa::Maneuver *proxima = proximaManiobra();
    if (!proxima) {
        m_lblDistanciaGiro->setText(tr("—"));
        m_lblCalle->setText(tr("—"));
        m_lblManiobra->setText(tr("Sin maniobras por delante."));
        return;
    }
    const double falta = distanciaAProximaM();
    m_lblDistanciaGiro->setText(formatearDistancia(falta));
    const QString calle = proxima->street.isEmpty() ? proxima->ref : proxima->street;
    m_lblCalle->setText(calle.isEmpty() ? tr("Calle sin nombre") : calle);
    m_lblManiobra->setText(textoManiobra(*proxima));
    m_flecha->setManiobra(proxima->type, proxima->turnAngleDeg);
}

void VistaConduccion::actualizarLista()
{
    // La lista muestra solo lo que queda, con la distancia QUE FALTA para
    // cada maniobra (no su distancia desde el origen, que ya no sirve
    // conduciendo). La primera fila es la proxima y va en negrita.
    m_listaManiobras->clear();
    if (!m_hayRuta || m_indiceProxima < 0) {
        auto *vacio = new QListWidgetItem(tr("Sin maniobras restantes."));
        vacio->setFlags(Qt::NoItemFlags);
        m_listaManiobras->addItem(vacio);
        return;
    }
    for (int i = m_indiceProxima; i < m_ruta.maniobras.size(); ++i) {
        const libmapa::Maneuver &maniobra = m_ruta.maniobras.at(i);
        const double falta = qMax(0.0, maniobra.distanceM - m_recorridoM);
        auto *item = new QListWidgetItem(
            QStringLiteral("%1 — %2").arg(formatearDistancia(falta),
                                          textoManiobra(maniobra)));
        if (i == m_indiceProxima) {
            QFont fuente = item->font();
            fuente.setBold(true);
            item->setFont(fuente);
        }
        m_listaManiobras->addItem(item);
    }
}

void VistaConduccion::actualizarRestantes()
{
    if (!m_hayRuta)
        return;
    const double restanteM = distanciaRestanteM();
    // Tiempo que queda: el tiempo estimado de la ruta repartido segun lo
    // que falta por andar. Es una estimacion, como la de la ruta entera.
    double restanteS = 0.0;
    if (m_ruta.ruta.distanceM > 0.0 && m_ruta.ruta.durationS > 0.0)
        restanteS = m_ruta.ruta.durationS * restanteM / m_ruta.ruta.distanceM;
    const int totalS = qRound(restanteS);
    const QString tiempo = totalS < 60
        ? QStringLiteral("%1 s").arg(totalS)
        : totalS < 3600
            ? QStringLiteral("%1 min").arg(totalS / 60)
            : QStringLiteral("%1 h %2 min").arg(totalS / 3600).arg((totalS % 3600) / 60);
    m_lblRestantes->setText(tr("Quedan %1 · %2")
                                .arg(formatearDistancia(restanteM), tiempo));
}

void VistaConduccion::anunciarSiToca()
{
    const libmapa::Maneuver *proxima = proximaManiobra();
    if (!proxima)
        return;
    if (m_indiceProxima == m_indiceAnunciado)
        return;  // Cada maniobra se lee una sola vez.
    const double falta = distanciaAProximaM();
    if (falta < 0.0 || falta > kUmbralVozM)
        return;  // Todavia lejos: no se anuncia.
    if (proxima->type == libmapa::ManeuverType::Depart
        || proxima->type == libmapa::ManeuverType::Arrive)
        return;  // La salida ya paso y la llegada tiene su propio anuncio.
    m_indiceAnunciado = m_indiceProxima;
    m_voz.decir(textoVozManiobra(*proxima, falta));
}

void VistaConduccion::recalcularSiFueraDeRuta(const QGeoCoordinate &posicion)
{
    // Pausa entre intentos: sin ella, un GPS ruidoso recalcularia cada
    // segundo y la vista no dejaria de parpadear.
    if (m_ultimoRecalculo.isValid()
        && m_ultimoRecalculo.secsTo(QDateTime::currentDateTime())
               < kIntervaloMinimoRecalculoS)
        return;
    m_ultimoRecalculo = QDateTime::currentDateTime();
    if (!m_motor) {
        mostrarAviso(tr("Fuera de ruta y sin motor para recalcular."), true);
        return;
    }
    mostrarAviso(tr("Te saliste de la ruta: recalculando…"), false);
    // El recalculo usa el MISMO motor que MainWindow: origen = posicion
    // actual, destino = el destino final, mismo perfil. No hay logica de
    // ruta duplicada aqui.
    const RutaCalculada nueva = m_motor->ruta(posicion, m_destino, m_perfil);
    if (!nueva.ok()) {
        mostrarAviso(tr("No se pudo recalcular la ruta: %1").arg(nueva.error), true);
        return;
    }
    ++m_vecesRecalculada;
    m_ruta = nueva;
    m_recorridoM = 0.0;
    m_indiceProxima = -1;
    m_indiceAnunciado = -1;
    m_llegado = false;
    // El GPS simulado sigue el trazado nuevo desde la posicion actual.
    m_gps.iniciar(nueva.ruta.path, m_perfil);
    mostrarAviso(tr("Ruta recalculada: %1 restantes.")
                     .arg(formatearDistancia(nueva.ruta.distanceM)), false);
    m_voz.decir(QStringLiteral("Ruta recalculada."));
}

void VistaConduccion::mostrarAviso(const QString &texto, bool esError)
{
    m_lblAviso->setText(texto);
    m_lblAviso->setStyleSheet(esError
        ? QStringLiteral("background-color: #fdecea; color: #b3261e; padding: 6px;")
        : QStringLiteral("background-color: #e8f5e9; color: #2e7d32; padding: 6px;"));
    m_lblAviso->show();
}

}  // namespace navegacion
