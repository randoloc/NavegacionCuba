# LIB-CAMBIOS — Sprints 1 y 2 (maniobras + perfiles) — 2026-12-03

Trabajo de la LIBRERÍA en `NavegacionCuba/libmapa/` (copia de `~/workspace/qt-sasn3/SASN-3/libmapa`,
upstream 0e67603 + añadidos locales SAS-3). No se tocó `~/workspace/LibMapaStatic/` (referencia de
solo lectura) ni `~/workspace/libmapa-inst/` ni `~/workspace/qt-sasn3/` ni `~/workspace/qt-sata/`.

Verificado con **Qt 5.15.13 en la VM** (`/usr/lib/qt5/bin/qmake -v`). NO verificado con Qt 5.14 ni
con Qt 6.5.3 (Mac del usuario): el código usa solo el subconjunto común Qt 5.14 / Qt 6.x, sin APIs
solo de Qt6, pero la compilación en su Mac queda pendiente de él.

## API nueva (firmas exactas)

```cpp
// include/libmapa/Places.h — junto a RouteResult
enum class RouteProfile { Car, Moto, Bicycle, Foot };

// include/libmapa/Maneuvers.h — NUEVO header público
enum class ManeuverType { Depart, Continue, TurnSlightLeft, TurnLeft, TurnSharpLeft,
                          TurnSlightRight, TurnRight, TurnSharpRight, UTurn,
                          RoundaboutEnter, RoundaboutExit, Arrive };
struct Maneuver {
    ManeuverType type = ManeuverType::Continue;
    double turnAngleDeg = 0.0;   // > 0 derecha, < 0 izquierda
    QString street;              // calle de salida (nombre o ref), vacía si no se conoce
    QString ref;
    double distanceM = 0.0;      // desde el inicio de la ruta hasta la maniobra
    double legLengthM = 0.0;     // longitud del tramo que sigue (0 en Arrive)
    QGeoCoordinate position;
};

// include/libmapa/MapWidget.h
RouteResult findRoute(const QGeoCoordinate &from, const QGeoCoordinate &to,
                      RouteProfile profile = RouteProfile::Car,
                      const std::function<bool(int, int)> &progress = nullptr) const;
QVector<Maneuver> routeManeuvers(const RouteResult &route,
                                 const std::function<bool(int, int)> &progress = nullptr) const;

// src/vector/RoutePlanner.h — namespace libmapa::routeplanner
RouteResult findRoute(const TileDataset &dataset, const QGeoCoordinate &from,
                      const QGeoCoordinate &to,
                      RouteProfile profile = RouteProfile::Car,
                      const std::function<bool(int, int)> &progress = nullptr);

// src/vector/ManeuverGenerator.h — NUEVO, namespace libmapa::routeplanner
QVector<Maneuver> maneuvers(const TileDataset &dataset, const RouteResult &route,
                            const std::function<bool(int, int)> &progress = nullptr);
QVector<Maneuver> maneuversFromPath(const QVector<QGeoCoordinate> &path,
    const std::function<QPair<QString, QString>(const QGeoCoordinate &)> &streetAt);

// src/vector/RoadGraph.h — namespace libmapa::roadgraph (para tests y perfiles)
double profileSpeedKmh(RouteProfile profile, const QString &cls);
double profileTimeFactor(RouteProfile profile, const Segment &seg);
bool profileAllowed(RouteProfile profile, const Segment &seg);
// Graph: Graph(double refLatDeg, RouteProfile profile = RouteProfile::Car);
```

El núcleo devuelve maniobras ESTRUCTURADAS; la app pone el texto en español (tipo + ángulo +
calle). La librería no lleva texto de instrucciones.

## Ficheros creados / modificados en `libmapa/`

| Fichero | Qué cambió y por qué |
|---|---|
| `include/libmapa/Maneuvers.h` | NUEVO. `ManeuverType` y `Maneuver` (tipo, ángulo con signo, calle/ref, distancias, posición). |
| `include/libmapa/Places.h` | NUEVO `RouteProfile { Car, Moto, Bicycle, Foot }` junto a `RouteResult`; `durationS` ahora es "tiempo estimado con las velocidades del perfil usado". |
| `src/vector/ManeuverGenerator.h` | NUEVO. `maneuvers()` (lee `transportation_name` y cruza con el trazado) y `maneuversFromPath()` (núcleo puro, sin E/S, testeable con trazados sintéticos). Documenta el límite de rotondas. |
| `src/vector/ManeuverGenerator.cpp` | NUEVO. Agrupa por calle, mide el giro con rumbos suavizados (mín. 15 m), clasifica (recto <15°, leve <60°, normal <140°, cerrado <170°, cambio de sentido ≥170°), parte también en giros fuertes aunque no cambie la calle. Recorta los tramos de enganche (su "giro" al llegar a la vía no existe) y re-ancla las distancias al origen/destino pedidos. |
| `src/vector/RoadGraph.h` | `Segment` lee además `surface`, `bicycle`, `foot`, `service`, `toll`, `ramp`; `Graph` acepta perfil (defecto Car); nuevas `profileSpeedKmh` / `profileTimeFactor` / `profileAllowed`. |
| `src/vector/RoadGraph.cpp` | `inTile` lee las 6 claves nuevas. Tablas por perfil con constantes con nombre: moto = velocidad de coche, penaliza tierra ×2 y `track` ×2; bici = tabla propia (troncal 20, primaria 18, calle 15, sendero 12…), penaliza tierra ×2 y primaria/troncal ×2,5, bonifica carril bici ×0,7, bloquea autopista y `bicycle=no/dismount`; pie = 5 km/h, bloquea autopista y troncal sin `foot=yes/designated`, ignora el sentido único, enganche a 5 km/h. **Car: velocidad 1,0 y sin penalización — idéntico a antes.** `toll`/`ramp` se leen pero no cambian el coste (el peaje va en autopistas/troncales ya tasadas por clase; tocarlas cambiaría la ruta en coche). |
| `src/vector/RoutePlanner.h/.cpp` | `findRoute` acepta `profile` (defecto Car) y lo pasa al grafo. Sin más cambios. |
| `include/libmapa/MapWidget.h` | `findRoute` con `profile` (defecto Car) antes de `progress`; nuevo `routeManeuvers`. |
| `src/widget/MapWidget.cpp` | `findRoute` pasa el perfil; `routeManeuvers` usa el mismo dataset que `findRoute`. |

**Fuentes nuevas que la app debe compilar:** `src/vector/ManeuverGenerator.cpp` (el resto son
modificaciones de ficheros que ya compilaba). Ver `tests/libmapa-core.pri` (lista del núcleo +
`ManeuverGenerator.cpp`) y `tests/libmapa-widget.pri` (núcleo + widget + QCustomPlot).

**Nota de migración:** `findRoute(from, to, progress)` pasa a ser `findRoute(from, to, profile,
progress)`. Quien pasaba `progress` como 3er argumento debe moverlo al 4º. En este workspace
ningún código fuera de libmapa llamaba a `findRoute` (verificado con grep en SASN-3 y SATA-1).

## Verificación con datos reales — Capitolio (23.1353, -82.3597) → Aeropuerto José Martí T3 (22.9886, -82.4089)

Programa: `tests/probar-ruta/probar-ruta` (núcleo solo, sin app). Mismos números con el extracto
`datos/habana-centro.mbtiles` (5,1 MB) y con el fichero completo `~/workspace/user/files/cuba-osm-z16.mbtiles`
(344 MB): misma ruta, 126 teselas en ambos.

| Perfil | Distancia | Duración estimada | Maniobras | Por tipo de vía (km) |
|---|---|---|---|---|
| Coche | 21,73 km | 0 h 23 min | 28 (22 con nombre) | trunk 14,65; primary 3,37; tertiary 1,15; secondary 1,14; track 0,89; minor 0,26; service 0,08 |
| Bicicleta | 22,13 km | 1 h 30 min | 72 | secondary 8,01; tertiary 6,47; minor 5,56; track 0,89; path 0,45; primary 0,29; trunk 0,22; service 0,05 |
| A pie | 20,61 km | 4 h 7 min | 48 | primary 9,87; secondary 5,11; minor 2,58; tertiary 1,30; track 0,89; path 0,46; service 0,22 |

Enganche: 35 m en el origen + 156 m en el destino. La bici evita la troncal (0,22 km frente a
14,65 km en coche) y va por secundarias/terciarias: **el perfil cambia la ruta, no solo el tiempo**.

3 maniobras de ejemplo (coche, con nombre de calle real):

1. Giro leve a la izquierda a los 82 m (giro -30°) por **Industria**, tramo siguiente 18 m
2. Giro a la derecha a los 101 m (giro +72°) por **Industria**, tramo siguiente 11 m
3. Giro a la derecha a los 111 m (giro +91°) por **Industria**, tramo siguiente 71 m

**Línea base coche (sin tocar):** el `vector_tile` prebuilt de upstream da 21,73 km / 23 min, idéntico
a esta copia. (El nº de nodos varía unas unidades entre corridas del mismo binario — orden de
iteración del QHash al soldar vértices — 75849/75851 en el extracto; la distancia y la duración no
cambian.)

Inventario de claves de la capa `transportation` en el rectángulo de la ruta (50 teselas, 20730
entidades): `surface` 7823, `bicycle` 453, `foot` 627, `service` 1069, `toll` 20159, `ramp` 631,
`oneway` 4159, `access` 843, **`junction` 0 entidades**. Confirmado en el dato: las rotondas NO se
pueden detectar (la capa no trae la marca), así que `RoundaboutEnter`/`RoundaboutExit` nunca se
emiten en esta versión; el enum los reserva.

## Tests (Qt 5.15.13, `QT_QPA_PLATFORM=offscreen`, 3 corridas cada uno)

| Batería | Corrida 1 | Corrida 2 | Corrida 3 |
|---|---|---|---|
| `tests/tst_routeprofiles` (nuevo: perfiles; (a) coche sin cambio, (b) bici rodea tierra/primaria, moto rodea camino, pie usa sendero e ignora sentido único, bici bloqueada por `bicycle=no`, + datos reales) | 12 PASA, 0 FALLA | 12 PASA, 0 FALLA | 12 PASA, 0 FALLA |
| `tests/tst_routemaneuvers` (nuevo: sintéticos de giro 90°/20°/150°/180°, recto, Continue, (d) Depart/Arrive siempre, + datos reales) | 11 PASA, 0 FALLA | 11 PASA, 0 FALLA | 11 PASA, 0 FALLA |
| `tests/tst_mapwidget_routes` (nuevo: API pública del widget, datos reales) | 5 PASA, 0 FALLA | 5 PASA, 0 FALLA | 5 PASA, 0 FALLA |
| `tests/build-upstream/tst_vectortiles_upstream` (batería existente upstream, SIN modificar, compilada contra esta copia) | 33 PASA, 0 FALLA | 33 PASA, 0 FALLA | 33 PASA, 0 FALLA |

Sin avisos de compilación en los ficheros nuevos/modificados (`-Wall -Wextra`).

Proyectos de prueba en `tests/`: `tst_routeprofiles.pro`, `tst_routemaneuvers.pro`,
`tst_mapwidget_routes.pro`, `probar-ruta/probar-ruta.pro`, con las listas compartidas
`libmapa-core.pri` (núcleo) y `libmapa-widget.pri` (núcleo + widget + QCustomPlot). Los
directorios `tests/build-*/` son artefactos de compilación locales (no entregar).

## Límites conocidos (no escondidos)

- **Rotondas:** no se detectan (sin clave `junction` en el dato, ver inventario). Una rotonda sale
  como los giros sueltos que la forman.
- **Maniobras muy juntas:** en cruces escalonados salen maniobras a pocos metros (ej. a los 82, 101
  y 111 m a la salida del Capitolio). Son giros reales, no se fusionan en esta versión; la fusión
  es un refinamiento pendiente de decidir (Sprint 3/4).
- **Salida sin nombre:** el Capitolio engancha a 35 m a un `service/driveway` sin nombre en OSM
  (verificado con `vector_tile --at`); las primeras maniobras salen con `street` vacío, que es lo
  correcto — la app debe mostrar algo sin nombre ("Sal…") en ese caso.
- **Distancias de maniobra vs. distancia de ruta:** las maniobras miden con haversine y la ruta con
  equirectangular (111320 m/grado): difieren ~0,1 % en 21 km (21 702 m frente a 21 726 m). El test
  acepta < 100 m.
- **Qt 5.14 / Qt 6.5.3 sin verificar:** solo se compiló y probó con Qt 5.15.13 en la VM.
