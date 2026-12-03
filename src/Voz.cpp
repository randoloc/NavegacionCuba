#include "Voz.h"

#include <QDebug>
#include <QLocale>

namespace navegacion {

namespace {
//! Velocidad de lectura: 1.0 es la normal. Algo mas lenta que 1.0 se entiende
//! mejor conduciendo, con ruido de calle; 0.9 es un punto medio sin sonar
//! arrastrada.
const double kVelocidadLectura = 0.9;
//! Tono: 1.0 es el neutro. No se toca: un tono alterado suena raro en
//! indicaciones cortas.
const double kTono = 1.0;
}  // namespace

Voz::Voz(QObject *parent) : QObject(parent)
{
#ifdef NAVEGACIONCUBA_TIENE_TTS
    // QTextToSpeech con locale espanol: si el sistema no tiene voz en
    // espanol instalada, Qt usa la voz por defecto del sistema y el texto
    // sigue siendo espanol (se oye con acento extranjero, pero se entiende).
    // Se intenta el espanol generico antes que una variante concreta para
    // no atarse a un pais.
    m_motor = new QTextToSpeech(this);
    m_motor->setLocale(QLocale(QLocale::Spanish));
    m_motor->setRate(kVelocidadLectura);
    m_motor->setPitch(kTono);
    if (m_motor->locale().language() != QLocale::Spanish) {
        qWarning() << "Voz: no hay voz en espanol instalada; se usa la voz por defecto del sistema:"
                   << m_motor->locale().name();
    }
#else
    // Backend nulo: sin motor, decir() solo registra. No es un error: es el
    // modo en que la app compila en la VM sin el modulo texttospeech.
    qInfo() << "Voz: modulo texttospeech no disponible en esta compilacion; "
               "las indicaciones se registran pero no suenan.";
#endif
}

bool Voz::disponible() const
{
#ifdef NAVEGACIONCUBA_TIENE_TTS
    // QTextToSpeech existe aunque no haya ninguna voz instalada: en ese caso
    // state() es BackendError. disponible() dice si de verdad puede sonar.
    return m_motor != nullptr && m_motor->state() != QTextToSpeech::BackendError;
#else
    return false;
#endif
}

void Voz::decir(const QString &texto)
{
    if (texto.isEmpty())
        return;
    m_ultimoTexto = texto;
    emit textoLeido(texto);
#ifdef NAVEGACIONCUBA_TIENE_TTS
    if (m_motor)
        m_motor->say(texto);
#endif
    // Sin motor no hay nada mas que hacer: el texto ya quedo registrado y
    // emitido, y la vista lo muestra en pantalla de todos modos.
}

void Voz::parar()
{
#ifdef NAVEGACIONCUBA_TIENE_TTS
    if (m_motor)
        m_motor->stop();
#endif
}

}  // namespace navegacion
