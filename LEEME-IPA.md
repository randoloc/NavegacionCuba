# NavegacionCuba — .ipa por GitHub Actions (Sprint 0)

Flujo verificado con MapaOSM el 2026-12-02 (ver
`~/workspace/user/files/ipa-github-actions-2026-12-02.md`): en GitHub Actions
se compila un **.ipa SIN firmar** y se instala en el iPhone con **Sideloadly**
usando un Apple ID gratis. Firmar dentro de CI con un Apple ID gratis no
funciona (el certificado dura 7 días y no hay forma de renovarlo desde CI).

Diferencia con MapaOSM: esto es **Qt con qmake, no Swift**. El workflow
(`.github/workflows/ios.yml`) instala Qt 6.5.3 para iOS, genera el
`.xcodeproj` con qmake (`-spec macx-ios-clang`) y compila con
`xcodebuild -target` (sin scheme: qmake no genera uno compartido).
Los ajustes iOS viven en `NavegacionCuba-ios.pri` (bundle id
`com.navegacioncuba.app`, iOS mínimo 16.0, `ios/Info.plist` propio) y el
coordinador debe integrarlo añadiendo `include(NavegacionCuba-ios.pri)` al
final de `NavegacionCuba.pro`; sin esa línea el workflow falla con un
mensaje que lo dice.

## 1. Crear el repo (lo haces TÚ en la web)

La App de Muse NO puede crear repos en GitHub (403 verificado con MapaOSM:
solo puede actuar sobre repos ya instalados). Por eso:

1. Crea el repositorio **`NavegacionCuba`**, **público**, vacío, sin README,
   sin .gitignore, sin licencia: https://github.com/new
   - Público a propósito: en repos públicos los minutos de macOS de GitHub
     Actions son gratis; en uno privado gastarían 10x (2000 min/mes).
2. Dale acceso a la App de Muse:
   https://github.com/apps/meta-muse-ai/installations/new → elige el repo
   `NavegacionCuba`.
3. Di **«reintenta»** y se sube todo el código (lista exacta en
   `~/workspace/navegacion/manifest-texto.nul`). El workflow corre solo al
   hacer push a `main`; también se puede lanzar a mano en Actions →
   Build unsigned IPA → Run workflow.

## 2. Descargar el .ipa

1. En el repositorio → pestaña Actions → la corrida con el check verde.
2. Abajo, en Artifacts, descarga `NavegacionCuba-unsigned` (es un .zip;
   descomprímelo y queda `NavegacionCuba.ipa`).
3. El artefacto se guarda 14 días en GitHub. El .ipa pesa ~2 MB porque
   **no lleva el mapa dentro** (el workflow lo comprueba y falla si se
   cuela un .mbtiles).

## 3. Instalarlo en el iPhone 13 con Sideloadly

1. Descarga Sideloadly en tu Mac: https://sideloadly.io (gratis,
   compatible con macOS 12.7.6).
2. Conecta el iPhone 13 por cable, desbloquéalo y toca «Confiar en este
   ordenador».
3. Abre Sideloadly, arrastra el `NavegacionCuba.ipa`, pon tu Apple ID y
   pulsa Start. Te pedirá la contraseña (y el código de dos factores si lo
   tienes activado).
4. En el iPhone, la primera vez:
   - Ajustes → Privacidad y seguridad → Modo de desarrollador → activar
     (el iPhone se reinicia; en iOS 16+ es obligatorio).
   - Ajustes → General → VPN y gestión de dispositivos → toca tu Apple ID
     → «Confiar en [tu correo]».
5. Abre la app.

**Apple ID para firmar: crea uno NUEVO solo para firmar (pendiente).**
No uses el bloqueado (desde el 3 nov): si la firma falla por el Apple ID,
nada de lo anterior sirve. Con cuenta gratis el certificado dura **7 días**:
cada semana hay que volver a firmar el mismo .ipa con Sideloadly (no hace
falta recompilar en GitHub, el .ipa sirve). Máximo **3 apps** instaladas por
sideload a la vez, y máximo 10 App IDs nuevos por semana: no cambies el
bundle id (`com.navegacioncuba.app`).

## 4. Poner el mapa en la app (una sola vez)

El `.ipa` no lleva el mapa dentro. Después de instalarlo:

1. Con el iPhone conectado al Mac, abre el Finder → elige el iPhone en la
   barra lateral → **Archivos** → **NavegacionCuba** y crea ahí una
   carpeta `datos` con estos 3 ficheros dentro (los tienes en el ZIP de la
   v1, en `datos/`):
   - `habana-centro.mbtiles` (5,1 MB, mapa VECTORIAL centro de La Habana +
     aeropuerto, z0-14) — el que sirve para calcular rutas.
   - `lugares.sqlitedb` (632 KB, índice de 7.571 lugares).
   - `mapa.json` (manifiesto del paquete).
   - Es decir: `Documents/datos/habana-centro.mbtiles` y compañía.
   - OJO: el raster `habana.mbtiles` (91 MB) NO sirve para calcular rutas;
     hace falta el vectorial.
2. Abre la app: La Habana se ve sin internet y la ruta Capitolio →
   Aeropuerto T3 debe dar coche 21,73 km / ~23 min / 28 maniobras (ver
   LEEME-2026-12-03-v1.md).

## PENDIENTE BLOQUEANTE: la v1 aún no busca el mapa en Documents

La v1 busca los datos **solo junto al ejecutable** (`MainWindow.cpp`:
`applicationDirPath() + "/datos"`), que en iOS es el interior del `.app`.
Sin un parche pequeño, la app instalada abrirá con el aviso «Mapa sin
datos» aunque copies el mapa a Documents como dice el paso 4. El parche
(fase siguiente, 1 fichero): probar primero `Documents/datos` y si no
existe, el `datos/` del bundle. Hasta que exista, el .ipa compila pero NO
muestra el mapa. Plan B si el parche se retrasa: inyectar `datos/` dentro
del `.app` justo antes de empaquetar el Payload (un `cp` en el workflow);
con eso la v1 funciona tal cual, a cambio de un .ipa de ~8 MB.

## Otros pendientes y límites conocidos

- **Iconos:** la app aún no tiene AppIcon; saldrá con el icono por defecto
  de Qt. Pendiente generar el juego de iconos (`ios/Assets.xcassets`) y
  añadirlo al `.pri` + paso de regeneración en el workflow (en MapaOSM ese
  paso existía porque sus PNG no se podían subir al repo).
- **Ficheros en `src/` no compilados:** `GpsFalso.cpp/.h`, `Voz.cpp/.h` y
  `VistaConduccion.h` están en el árbol pero el `.pro` no los referencia:
  se suben al repo tal cual, no se compilan. No es un error del workflow.
- **Qt 6.5.3 + Xcode 16 (riesgo, sin verificar):** Qt 6.5.3 es anterior a
  Xcode 16; el workflow usa el Xcode 16.x del runner `macos-15` (GitHub
  retiró macOS 13 y Xcode 14.2 en junio de 2026). Si la primera corrida
  falla por el SDK o el enlazador, la salida es subir el Qt del workflow
  (p. ej. 6.8 LTS) o fijar un Xcode más viejo, no tocar el código.
- **Xcode 14.2 no corre directo en un iPhone con iOS 27:** las pruebas
  locales en tu Mac son en el simulador iOS 16.2; al iPhone real se le
  instala el .ipa con Sideloadly (paso 3).
- **Geocodificador FTS5, UI de conducción + voz, DEM de Cuba:** fuera de
  este Sprint 0 (ver «Qué falta» en LEEME-2026-12-03-v1.md).
- **Sin firma en CI, sin secretos:** el workflow no guarda certificados ni
  contraseñas; todo lo de Apple pasa por tu Mac con Sideloadly.
