# Pruebas del Geocodificador FTS5 (Sprint 3, fase 2).
# No necesita el widget: Geocodificador abre su propio SQLite y el paso
# lugar usa PlaceIndex (el nucleo), asi que basta libmapa-core.pri.
TEMPLATE = app
TARGET = tst_geocodificador
CONFIG += console c++17
CONFIG -= app_bundle
QT += testlib sql positioning
include(libmapa-core.pri)
INCLUDEPATH += ../src
SOURCES += tst_geocodificador.cpp ../src/Geocodificador.cpp
HEADERS += ../src/Geocodificador.h
