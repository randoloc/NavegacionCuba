#ifndef NAVEGACIONCUBA_VOZ_H_
#define NAVEGACIONCUBA_VOZ_H_

// Voz en espanol para la vista de conduccion (Sprint 4, Fase 2).
//
// Lee en voz alta el texto de cada maniobra al acercarse a ella
// («Gira a la derecha en Calle 23»). El texto lo genera TextoManiobras;
// aqui solo se lee.
//
// OJO — el modulo Qt TextToSpeech puede NO estar instalado: el Qt5 de la VM
// (apt) no lo trae por defecto, y en el Mac con Qt 6.5.3 si existe. Por eso
// la voz es OPCIONAL por compilacion condicional:
//
//   * Si el .pro define NAVEGACIONCUBA_TIENE_TTS (porque
//     qtHaveModule(texttospeech) encontro el modulo), se usa el QTextToSpeech
//     real con locale espanol.
//   * Si no, compila un backend nulo: decir() solo guarda el texto y emite
//     textoLeido(), sin sonar. La app compila y funciona igual en la VM; la
//     voz real se prueba en el Mac, no en la VM.
//
// La API es la misma en los dos casos, asi que VistaConduccion no se entera
// de cual hay detras. QTextToSpeech existe con la misma API basica
// (say/setLocale/setRate/setPitch) en Qt 5.14 y en Qt 6.5.3, asi que no hace
// falta guarda de version aqui.

#include <QObject>
#include <QString>

#ifdef NAVEGACIONCUBA_TIENE_TTS
#include <QTextToSpeech>
#endif

namespace navegacion {

//! Voz en espanol (real o nula segun NAVEGACIONCUBA_TIENE_TTS).
class Voz : public QObject {
    Q_OBJECT
public:
    explicit Voz(QObject *parent = nullptr);

    //! true si hay motor de voz real detras (false = backend nulo, solo texto).
    bool disponible() const;

    //! Lee el texto en voz alta (o lo registra, si no hay motor).
    //! Los textos vacios se ignoran: no hay nada que decir.
    void decir(const QString &texto);

    //! Corta la frase que se esta leyendo, si la hay.
    void parar();

    //! Ultimo texto que se pidio leer (real o nulo). Sirve para verificar en
    //! la VM, donde no suena nada, que el texto de voz se genera bien.
    QString ultimoTexto() const { return m_ultimoTexto; }

signals:
    //! Se emite cada vez que se pide leer un texto (real o nulo).
    void textoLeido(const QString &texto);

private:
#ifdef NAVEGACIONCUBA_TIENE_TTS
    QTextToSpeech *m_motor = nullptr;  //!< Motor real; nulo si no se pudo crear.
#endif
    QString m_ultimoTexto;
};

}  // namespace navegacion

#endif  // NAVEGACIONCUBA_VOZ_H_
