#-------------------------------------------------------------------
# libmapa-core.pri - lo que necesita un proyecto qmake para compilar
# el NUCLEO de la copia de LibMapa de NavegacionCuba (sin widget).
#
# Es la lista de fuentes del nucleo de SASN-3.pro (upstream 0e67603 +
# anadidos locales SAS-3), mas src/vector/ManeuverGenerator.cpp
# (Sprint 1, maniobras). La app de navegacion debe compilar ademas
# ese fichero; ver ../LIB-CAMBIOS.md.
#-------------------------------------------------------------------

LIBMAPA_DIR = $$PWD/../libmapa

QT += core gui sql positioning printsupport
CONFIG += c++17
DEFINES += LIBMAPA_STATIC QT_DEPRECATED_WARNINGS

INCLUDEPATH += $$LIBMAPA_DIR/include $$LIBMAPA_DIR/src $$LIBMAPA_DIR/third_party $$LIBMAPA_DIR/third_party/miniz
DEPENDPATH += $$LIBMAPA_DIR/include $$LIBMAPA_DIR/src

# Ruta de los datos de prueba (habana-centro.mbtiles) y del fichero completo:
# el .pro las deja en macros para que los tests las encuentren sin depender del cwd.
# (El quoting con \" es necesario: sin el, el shell se come las comillas y el
# preprocesador ve la ruta como codigo.)
DEFINES += NAVEGACION_DATOS_PATH=\"\\\"$$PWD/../datos\\\"\" \
           NAVEGACION_COMPLETO_PATH=\"\\\"$$PWD/../../user/files/cuba-osm-z16.mbtiles\\\"\"

# --- libmapa: nucleo (datos, geodesia, teselas, SQLite, .geo) ---------------
SOURCES += \
    $$LIBMAPA_DIR/src/core/Logging.cpp \
    $$LIBMAPA_DIR/src/geo/WebMercator.cpp \
    $$LIBMAPA_DIR/src/geo/TileMatrix.cpp \
    $$LIBMAPA_DIR/src/geo/Coordinates.cpp \
    $$LIBMAPA_DIR/src/geo/MapDecor.cpp \
    $$LIBMAPA_DIR/src/geo/ZoneMonitor.cpp \
    $$LIBMAPA_DIR/src/geo/Proximity.cpp \
    $$LIBMAPA_DIR/src/geo/ProximityMonitor.cpp \
    $$LIBMAPA_DIR/src/db/SqliteConnectionPool.cpp \
    $$LIBMAPA_DIR/src/db/Schema.cpp \
    $$LIBMAPA_DIR/src/db/VectorRepository.cpp \
    $$LIBMAPA_DIR/src/tiles/TileDataset.cpp \
    $$LIBMAPA_DIR/src/tiles/MBTiles.cpp \
    $$LIBMAPA_DIR/src/tiles/RMapsTileSource.cpp \
    $$LIBMAPA_DIR/src/tiles/TileDatasetProbe.cpp \
    $$LIBMAPA_DIR/src/tiles/TileCache.cpp \
    $$LIBMAPA_DIR/src/tiles/TilePlanner.cpp \
    $$LIBMAPA_DIR/src/tiles/TileLoader.cpp \
    $$LIBMAPA_DIR/src/tiles/TileService.cpp \
    $$LIBMAPA_DIR/src/vector/FeatureQuery.cpp \
    $$LIBMAPA_DIR/src/vector/Gzip.cpp \
    $$LIBMAPA_DIR/src/vector/LandMask.cpp \
    $$LIBMAPA_DIR/src/vector/MvtTile.cpp \
    $$LIBMAPA_DIR/src/vector/PoiSearch.cpp \
    $$LIBMAPA_DIR/src/vector/RoadGraph.cpp \
    $$LIBMAPA_DIR/src/vector/RoutePlanner.cpp \
    $$LIBMAPA_DIR/src/vector/ManeuverGenerator.cpp \
    $$LIBMAPA_DIR/src/vector/StreetSearch.cpp \
    $$LIBMAPA_DIR/src/vector/VectorStyle.cpp \
    $$LIBMAPA_DIR/src/vector/VectorTileRenderer.cpp \
    $$LIBMAPA_DIR/src/io/GeoFile.cpp \
    $$LIBMAPA_DIR/src/io/VectorFormats.cpp \
    $$LIBMAPA_DIR/src/geo/TrackReplay.cpp \
    $$LIBMAPA_DIR/src/io/DataPackage.cpp \
    $$LIBMAPA_DIR/src/io/PackageCheck.cpp \
    $$LIBMAPA_DIR/src/io/PlaceIndex.cpp \
    $$LIBMAPA_DIR/src/dem/GridElevation.cpp \
    $$LIBMAPA_DIR/src/dem/HgtElevation.cpp \
    $$LIBMAPA_DIR/src/dem/SqliteElevation.cpp \
    $$LIBMAPA_DIR/src/dem/GeoTiff.cpp \
    $$LIBMAPA_DIR/src/dem/GeoTiffElevation.cpp \
    $$LIBMAPA_DIR/src/dem/ElevationSources.cpp \
    $$LIBMAPA_DIR/src/dem/ElevationAnalysis.cpp \
    $$LIBMAPA_DIR/src/dem/Contours.cpp

# --- miniz: deflate/inflate en gzip (dominio publico) ------------------------
SOURCES += \
    $$LIBMAPA_DIR/third_party/miniz/miniz.c

# Headers con Q_OBJECT: qmake les pasa el MOC (sin esto, las senales
# errorOccurred de TileService/VectorRepository quedan sin definir).
HEADERS += \
    $$LIBMAPA_DIR/src/db/VectorRepository.h \
    $$LIBMAPA_DIR/src/tiles/TileLoader.h \
    $$LIBMAPA_DIR/src/tiles/TileService.h
