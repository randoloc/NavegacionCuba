# Prueba de conduccion (Sprint 4, Fase 2): VistaConduccion + GpsFalso + Voz
# contra la ruta real Capitolio -> Aeropuerto. Corre con
# QT_QPA_PLATFORM=offscreen. El bloque qtHaveModule(texttospeech) es el
# mismo que lleva el .pro de la app: si el modulo existe, la voz es real;
# si no, compila el backend nulo (ver src/Voz.h).
TEMPLATE = app
TARGET = prueba-conduccion
CONFIG += console c++17
CONFIG -= app_bundle
QT += widgets
include(../libmapa-widget.pri)

# --- Voz opcional: igual que en NavegacionCuba.pro ---------------------------
qtHaveModule(texttospeech) {
    QT += texttospeech
    DEFINES += NAVEGACIONCUBA_TIENE_TTS
}

INCLUDEPATH += ../../src
SOURCES += \
    prueba-conduccion.cpp \
    ../../src/MotorRutas.cpp \
    ../../src/TextoManiobras.cpp \
    ../../src/GpsFalso.cpp \
    ../../src/Voz.cpp \
    ../../src/VistaConduccion.cpp
HEADERS += \
    ../../src/MotorRutas.h \
    ../../src/TextoManiobras.h \
    ../../src/GpsFalso.h \
    ../../src/Voz.h \
    ../../src/VistaConduccion.h
