# prueba-motor: consola que verifica las rutas reales por el mismo camino
# que usa la app (MapWidget + MotorRutas + Waypoints). No es parte de la app.
QT       += core gui widgets sql positioning printsupport network
CONFIG   += c++17 console
TARGET    = prueba-motor
TEMPLATE  = app

DEFINES += QT_DEPRECATED_WARNINGS

include(libmapa-widget.pri)

INCLUDEPATH += ../src

SOURCES += \
    prueba-motor.cpp \
    ../src/MotorRutas.cpp \
    ../src/Waypoints.cpp \
    ../src/TextoManiobras.cpp

HEADERS += \
    ../src/MotorRutas.h \
    ../src/Waypoints.h \
    ../src/TextoManiobras.h
