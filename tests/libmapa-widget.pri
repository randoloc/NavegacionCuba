#-------------------------------------------------------------------
# libmapa-widget.pri - nucleo + widget de la copia de LibMapa de
# NavegacionCuba (para el test de MapWidget::findRoute/routeManeuvers).
# Listas = SASN-3.pro (upstream 0e67603 + anadidos locales SAS-3).
#-------------------------------------------------------------------

include(libmapa-core.pri)

QT += widgets

INCLUDEPATH += $$LIBMAPA_DIR/third_party/qcustomplot

SOURCES += \
    $$LIBMAPA_DIR/src/widget/MapWidget.cpp \
    $$LIBMAPA_DIR/src/widget/MapView.cpp \
    $$LIBMAPA_DIR/src/widget/TileLayer.cpp \
    $$LIBMAPA_DIR/src/widget/FeatureLayer.cpp \
    $$LIBMAPA_DIR/src/widget/OverlayModel.cpp \
    $$LIBMAPA_DIR/src/widget/TargetModel.cpp \
    $$LIBMAPA_DIR/src/widget/TargetLayer.cpp \
    $$LIBMAPA_DIR/src/widget/CoverageLayer.cpp \
    $$LIBMAPA_DIR/src/widget/GraticuleLayer.cpp \
    $$LIBMAPA_DIR/src/widget/ScaleBarLayer.cpp \
    $$LIBMAPA_DIR/src/widget/RangeLayer.cpp \
    $$LIBMAPA_DIR/src/widget/LabelLayer.cpp \
    $$LIBMAPA_DIR/src/widget/HillshadeLayer.cpp \
    $$LIBMAPA_DIR/src/widget/TrackPlayer.cpp

# --- QCustomPlot (motor de dibujo, GPLv3) -----------------------------------
SOURCES += $$LIBMAPA_DIR/third_party/qcustomplot/qcustomplot.cpp

# Headers con Q_OBJECT: qmake les pasa el MOC.
HEADERS += \
    $$LIBMAPA_DIR/include/libmapa/MapWidget.h \
    $$LIBMAPA_DIR/include/libmapa/TrackPlayer.h \
    $$LIBMAPA_DIR/src/widget/MapView.h \
    $$LIBMAPA_DIR/src/widget/OverlayModel.h \
    $$LIBMAPA_DIR/src/widget/FeatureLayer.h \
    $$LIBMAPA_DIR/src/widget/TargetModel.h \
    $$LIBMAPA_DIR/src/widget/TargetLayer.h \
    $$LIBMAPA_DIR/src/widget/TileLayer.h \
    $$LIBMAPA_DIR/src/widget/CoverageLayer.h \
    $$LIBMAPA_DIR/src/widget/GraticuleLayer.h \
    $$LIBMAPA_DIR/src/widget/ScaleBarLayer.h \
    $$LIBMAPA_DIR/src/widget/RangeLayer.h \
    $$LIBMAPA_DIR/src/widget/LabelLayer.h \
    $$LIBMAPA_DIR/src/widget/HillshadeLayer.h \
    $$LIBMAPA_DIR/src/widget/LabelPlacement.h \
    $$LIBMAPA_DIR/src/widget/LabelPaint.h \
    $$LIBMAPA_DIR/third_party/qcustomplot/qcustomplot.h
