TEMPLATE = app
TARGET = tst_mapwidget_routes
CONFIG += console c++17
CONFIG -= app_bundle
QT += testlib
include(libmapa-widget.pri)
SOURCES += tst_mapwidget_routes.cpp
