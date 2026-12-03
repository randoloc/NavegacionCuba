TEMPLATE = app
TARGET = tst_routeprofiles
CONFIG += console c++17
CONFIG -= app_bundle
QT += testlib
include(libmapa-core.pri)
SOURCES += tst_routeprofiles.cpp
