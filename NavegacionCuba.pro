QT       += core gui widgets sql positioning printsupport network

CONFIG += c++17

TARGET = NavegacionCuba
TEMPLATE = app

# The following define makes your compiler emit warnings if you use
# any Qt feature that has been marked deprecated (the exact warnings
# depend on your compiler). Please consult the documentation of the
# deprecated API in order to know how to port your code away from it.
DEFINES += QT_DEPRECATED_WARNINGS

# libmapa se compila estatica DENTRO de la app: la macro de export queda vacia.
# Patron copiado de SASN-3.pro (2026-12-01, upstream 0e67603): mismo nucleo,
# mismo widget, mismo miniz y mismo QCustomPlot. La app NO necesita serialport.
DEFINES  += LIBMAPA_STATIC

LIBMAPA   = $$PWD/libmapa
INCLUDEPATH += \
    $$LIBMAPA/include \
    $$LIBMAPA/src \
    $$LIBMAPA/third_party/miniz \
    $$LIBMAPA/third_party/qcustomplot

INCLUDEPATH += src/

# --- libmapa: nucleo (datos, geodesia, teselas, SQLite, .geo) ---------------
# Lista = qmake/libmapa/core/core.pro de upstream 0e67603 (2026-12-01), igual
# que en SASN-3.pro. Verificada fichero a fichero contra esta copia.
SOURCES += \
    $$LIBMAPA/src/core/Logging.cpp \
    $$LIBMAPA/src/geo/WebMercator.cpp \
    $$LIBMAPA/src/geo/TileMatrix.cpp \
    $$LIBMAPA/src/geo/Coordinates.cpp \
    $$LIBMAPA/src/geo/MapDecor.cpp \
    $$LIBMAPA/src/geo/ZoneMonitor.cpp \
    $$LIBMAPA/src/geo/Proximity.cpp \
    $$LIBMAPA/src/geo/ProximityMonitor.cpp \
    $$LIBMAPA/src/db/SqliteConnectionPool.cpp \
    $$LIBMAPA/src/db/Schema.cpp \
    $$LIBMAPA/src/db/VectorRepository.cpp \
    $$LIBMAPA/src/tiles/TileDataset.cpp \
    $$LIBMAPA/src/tiles/MBTiles.cpp \
    $$LIBMAPA/src/tiles/RMapsTileSource.cpp \
    $$LIBMAPA/src/tiles/TileDatasetProbe.cpp \
    $$LIBMAPA/src/tiles/TileCache.cpp \
    $$LIBMAPA/src/tiles/TilePlanner.cpp \
    $$LIBMAPA/src/tiles/TileLoader.cpp \
    $$LIBMAPA/src/tiles/TileService.cpp \
    $$LIBMAPA/src/vector/FeatureQuery.cpp \
    $$LIBMAPA/src/vector/Gzip.cpp \
    $$LIBMAPA/src/vector/LandMask.cpp \
    $$LIBMAPA/src/vector/MvtTile.cpp \
    $$LIBMAPA/src/vector/PoiSearch.cpp \
    $$LIBMAPA/src/vector/RoadGraph.cpp \
    $$LIBMAPA/src/vector/RoutePlanner.cpp \
    $$LIBMAPA/src/vector/ManeuverGenerator.cpp \
    $$LIBMAPA/src/vector/StreetSearch.cpp \
    $$LIBMAPA/src/vector/VectorStyle.cpp \
    $$LIBMAPA/src/vector/VectorTileRenderer.cpp \
    $$LIBMAPA/src/io/GeoFile.cpp \
    $$LIBMAPA/src/io/VectorFormats.cpp \
    $$LIBMAPA/src/geo/TrackReplay.cpp \
    $$LIBMAPA/src/io/DataPackage.cpp \
    $$LIBMAPA/src/io/PackageCheck.cpp \
    $$LIBMAPA/src/io/PlaceIndex.cpp \
    $$LIBMAPA/src/dem/GridElevation.cpp \
    $$LIBMAPA/src/dem/HgtElevation.cpp \
    $$LIBMAPA/src/dem/SqliteElevation.cpp \
    $$LIBMAPA/src/dem/GeoTiff.cpp \
    $$LIBMAPA/src/dem/GeoTiffElevation.cpp \
    $$LIBMAPA/src/dem/ElevationSources.cpp \
    $$LIBMAPA/src/dem/ElevationAnalysis.cpp \
    $$LIBMAPA/src/dem/Contours.cpp

# --- miniz: deflate/inflate en gzip (dominio público) -------------------------
# Da la descompresión gzip de las teselas vectoriales sin zlib externa.
# Upstream 0e67603 trae miniz amalgamado en un solo miniz.c.
SOURCES += \
    $$LIBMAPA/third_party/miniz/miniz.c

# --- libmapa: widget (MapWidget, entidades y objetivos moviles) -------------
SOURCES += \
    $$LIBMAPA/src/widget/MapWidget.cpp \
    $$LIBMAPA/src/widget/MapView.cpp \
    $$LIBMAPA/src/widget/TileLayer.cpp \
    $$LIBMAPA/src/widget/FeatureLayer.cpp \
    $$LIBMAPA/src/widget/OverlayModel.cpp \
    $$LIBMAPA/src/widget/TargetModel.cpp \
    $$LIBMAPA/src/widget/TargetLayer.cpp \
    $$LIBMAPA/src/widget/CoverageLayer.cpp \
    $$LIBMAPA/src/widget/GraticuleLayer.cpp \
    $$LIBMAPA/src/widget/ScaleBarLayer.cpp \
    $$LIBMAPA/src/widget/RangeLayer.cpp \
    $$LIBMAPA/src/widget/LabelLayer.cpp \
    $$LIBMAPA/src/widget/HillshadeLayer.cpp \
    $$LIBMAPA/src/widget/TrackPlayer.cpp

# --- QCustomPlot (motor de dibujo, GPLv3) -----------------------------------
SOURCES += $$LIBMAPA/third_party/qcustomplot/qcustomplot.cpp

# Headers con Q_OBJECT: qmake les pasa el MOC. (Los demas se resuelven por
# INCLUDEPATH y no hace falta listarlos.)
HEADERS += \
    $$LIBMAPA/include/libmapa/MapWidget.h \
    $$LIBMAPA/include/libmapa/TrackPlayer.h \
    $$LIBMAPA/src/widget/MapView.h \
    $$LIBMAPA/src/widget/OverlayModel.h \
    $$LIBMAPA/src/widget/FeatureLayer.h \
    $$LIBMAPA/src/widget/TargetModel.h \
    $$LIBMAPA/src/widget/TargetLayer.h \
    $$LIBMAPA/src/widget/TileLayer.h \
    $$LIBMAPA/src/widget/CoverageLayer.h \
    $$LIBMAPA/src/widget/GraticuleLayer.h \
    $$LIBMAPA/src/widget/ScaleBarLayer.h \
    $$LIBMAPA/src/widget/RangeLayer.h \
    $$LIBMAPA/src/widget/LabelLayer.h \
    $$LIBMAPA/src/widget/HillshadeLayer.h \
    $$LIBMAPA/src/widget/LabelPlacement.h \
    $$LIBMAPA/src/widget/LabelPaint.h \
    $$LIBMAPA/src/tiles/TileService.h \
    $$LIBMAPA/src/tiles/TileLoader.h \
    $$LIBMAPA/src/db/VectorRepository.h \
    $$LIBMAPA/third_party/qcustomplot/qcustomplot.h

# --- Aplicacion: ventana, motor de rutas y waypoints -------------------------
SOURCES += \
    src/main.cpp \
    src/MainWindow.cpp \
    src/MotorRutas.cpp \
    src/Waypoints.cpp \
    src/TextoManiobras.cpp \
    src/Geocodificador.cpp \
    src/GpsFalso.cpp \
    src/Voz.cpp \
    src/VistaConduccion.cpp

HEADERS += \
    src/MainWindow.h \
    src/MotorRutas.h \
    src/Waypoints.h \
    src/TextoManiobras.h \
    src/Geocodificador.h \
    src/GpsFalso.h \
    src/Voz.h \
    src/VistaConduccion.h

# --- Voz: QTextToSpeech solo si el modulo existe -----------------------------
# Qt 5.15.13 en la VM lo tiene instalado (libqt5texttospeech5-dev) y Qt 6.5.3
# en el Mac tambien. Sin el modulo la app compila igual con backend nulo
# (Voz.cpp, #ifdef NAVEGACIONCUBA_TIENE_TTS): el texto de voz se genera y
# se registra, solo no suena. La voz real se prueba en el Mac.
qtHaveModule(texttospeech) {
    QT += texttospeech
    DEFINES += NAVEGACIONCUBA_TIENE_TTS
}

# --- iOS (Sprint 0): ajustes solo para iOS ----------------------------------
# Todo vive dentro de ios { } en el .pri, asi que en escritorio no cambia
# nada. Sin esta linea el workflow de GitHub Actions falla en el paso
# "Verificar integracion iOS" en vez de compilar un .ipa equivocado.
include(NavegacionCuba-ios.pri)
