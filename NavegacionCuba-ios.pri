# NavegacionCuba-ios.pri — Ajustes SOLO para iOS (Sprint 0: .ipa por GitHub Actions)
#
# INTEGRACIÓN (coordinador, NO está hecho aquí a propósito): añadir UNA línea
# al final de NavegacionCuba.pro:
#     include(NavegacionCuba-ios.pri)
# Sin esa línea el workflow de GitHub Actions FALLA en el paso "Verificar
# integración iOS" con un mensaje que lo dice, en vez de compilar un .ipa
# con el bundle id o el deployment target equivocados. El .pro NO se toca
# en este fichero: todo lo de aquí vive dentro de ios { ... }, así que los
# builds de escritorio (Qt 5.14 Windows, Qt 6.5.3 macOS) no cambian nada.
#
# POR QUÉ un .pri aparte y no editar el .pro: el .pro es el mismo para
# escritorio y móvil; los ajustes iOS solo tienen sentido con
# -spec macx-ios-clang y no deben contaminar la compilación de escritorio.

ios {
    # Versión de la app. El .pro no define VERSION; sin ella qmake pone 1.0
    # en todas partes y el CFBundleShortVersionString quedaba ambiguo.
    VERSION = 1.0.0

    # iOS mínimo 16.0: es el deployment target del diseño (Xcode 14.2 en su
    # Mac, iPhone 13 con iOS 27) y el que usa MapaOSM. En Qt 6 esta variable
    # es la forma documentada de fijarlo (ver QMAKE_IOS_DEPLOYMENT_TARGET en
    # el manual de qmake). El workflow además lo pasa por línea de comando
    # como cinturón y tirantes.
    QMAKE_IOS_DEPLOYMENT_TARGET = 16.0

    # Bundle id: com.navegacioncuba.app (el mismo esquema que MapaOSM:
    # com.mapaosm.app). OJO, verificado contra el manual de qmake de Qt 6:
    # qmake NO tiene variable para fijar el bundle id libremente; lo calcula
    # como QMAKE_TARGET_BUNDLE_PREFIX + "." + QMAKE_BUNDLE, y QMAKE_BUNDLE
    # deriva de TARGET (= NavegacionCuba). Eso daría
    # com.navegacioncuba.NavegacionCuba, que NO es el id pedido. Por eso:
    #   - aquí se fija el prefijo (lo más cerca que llega qmake), y
    #   - el id exacto va como literal en ios/Info.plist (CFBundleIdentifier),
    #     que es el valor que Sideloadly lee del .ipa.
    # El workflow verifica tras compilar que el .app lleva exactamente
    # com.navegacioncuba.app y falla si Xcode/qmake lo sustituye. Si eso
    # pasara, el arreglo es aceptar com.navegacioncuba.NavegacionCuba como
    # id (cambiar el literal del plist y el LEEME-IPA.md), NO inventar otra
    # variable: QMAKE_BUNDLE_IDENTIFIER no existe en el manual de qmake.
    QMAKE_TARGET_BUNDLE_PREFIX = com.navegacioncuba

    # Nombre visible en el iPhone: lo fija CFBundleDisplayName en el plist
    # ("NavegacionCuba"). TARGET sigue siendo NavegacionCuba, así que el
    # ejecutable y el .app no cambian de nombre.

    # Info.plist propio (ver ios/Info.plist): claves de ubicación (el .pro
    # enlaza positioning), UIFileSharingEnabled para que Documents aparezca
    # en Finder, y el bundle id literal. Sin esta línea qmake usaría su
    # plist por defecto y el mapa no se podría copiar por Finder.
    QMAKE_INFO_PLIST = $$PWD/ios/Info.plist

    # --- El mapa va FUERA del .ipa, a propósito (como MapaOSM v3.1) --------
    # NO se añade ningún QMAKE_BUNDLE_DATA para datos/: qmake no copia
    # datos/ al bundle por sí solo (el .pro no lo referencia), así que el
    # .ipa sale de ~2 MB y el mapa se copia después por Finder. El workflow
    # lo comprueba: si el .ipa contuviera un .mbtiles, la compilación falla.
    # Dónde debe quedar el mapa en el teléfono (Finder > iPhone > Archivos
    # > NavegacionCuba):
    #     datos/habana-centro.mbtiles
    #     datos/lugares.sqlitedb
    #     datos/mapa.json
    # es decir, una carpeta datos/ con los 3 ficheros dentro de Documents.
    #
    # PENDIENTE BLOQUEANTE (código, fuera del alcance de este .pri): la v1
    # busca los datos SOLO junto al ejecutable
    # (MainWindow.cpp: applicationDirPath() + "/datos"), que en iOS es el
    # interior del .app, de solo lectura. Sin un parche pequeño la app
    # instalada abrirá con el aviso "Mapa sin datos" aunque el mapa esté
    # copiado en Documents. El parche (fase siguiente, 1 fichero): probar
    # primero Documents/datos y si no existe, el datos/ del bundle:
    #     QStandardPaths::writableLocation(QStandardPaths::DocumentsLocation)
    #     + "/datos"  ->  si existe habana-centro.mbtiles ahí, usarlo.
    # Hasta que ese parche exista, el .ipa compila pero NO muestra el mapa.
    # Plan B si el parche se retrasa: inyectar datos/ dentro del .app justo
    # antes de empaquetar el Payload (un cp en el workflow); con eso la v1
    # funciona tal cual, a cambio de un .ipa de ~8 MB en vez de ~2 MB.

    # Sin iconos todavía: el proyecto no tiene AppIcon ni Assets.xcassets,
    # así que NO hay paso "Regenerate app icons" en el workflow (en MapaOSM
    # sí lo había porque sus PNG no se podían subir al repo). La app saldrá
    # con el icono por defecto de Qt. Pendiente: generar el juego de iconos
    # y añadir QMAKE_ASSET_CATALOGS += ios/Assets.xcassets aquí.
}
