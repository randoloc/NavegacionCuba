TEMPLATE = app
TARGET = tst_routemaneuvers
CONFIG += console c++17
CONFIG -= app_bundle
QT += testlib
include(libmapa-core.pri)
SOURCES += tst_routemaneuvers.cpp
