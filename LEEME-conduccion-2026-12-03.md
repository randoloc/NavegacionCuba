# Conducción con voz — Sprint 4, Fase 2 (2026-12-03)

Vista de conducción, GPS simulado, recálculo al salirse de ruta y voz en
español. Todo en la app (Widgets); la librería no se toca.

## Ficheros nuevos (en `src/`)

| Fichero | Qué hace |
|---|---|
| `VistaConduccion.h/.cpp` | Panel de próximo giro GRANDE (distancia, calle, flecha dibujada con QPainter), lista de maniobras restantes, distancia y tiempo restantes, botón Salir. Recibe una ruta ya calculada; no calcula rutas. Si la posición se aleja del trazado más de 50 m, avisa y recalcula con `MotorRutas` (mismo motor que MainWindow). |
| `GpsFalso.h/.cpp` | GPS simulado: avanza por el trazado a la velocidad del perfil (coche/moto 50, bici 15, pie 5 km/h) con un temporizador de 1 s; emite posición + rumbo. Factor x1/x5/x10/x50 para probar rutas largas sin esperar. |
| `Voz.h/.cpp` | Voz en español con QTextToSpeech (locale español, velocidad 0.9). Lee cada maniobra al acercarse a menos de 200 m («En 150 m, gira a la derecha en Calle 23»). Ver «Voz opcional» abajo. |

## Cambios en `MainWindow` (mínimos, solo lo necesario)

- Botón **Conducir** en el panel (desactivado hasta que hay ruta): abre la
  vista con la ruta calculada, sin recalcularla. Una sola vista a la vez; al
  salir se vuelve al mapa y la vista se libera.
- `MainWindow` guarda la última ruta calculada (`m_rutaActual`,
  `m_perfilActual`, `m_hayRuta`) para pasarla a la vista.

## Líneas exactas a añadir en `NavegacionCuba.pro` (las pone el coordinador)

```qmake
# --- Voz opcional: QTextToSpeech solo si el Qt instalado lo trae -----------
# El Qt5 de la VM (apt) NO trae texttospeech; el Qt 6.5.3 del Mac SI.
# Con qtHaveModule la app compila en los dos: con voz real en el Mac y con
# backend nulo (solo registra el texto) en la VM. Ver src/Voz.h.
qtHaveModule(texttospeech) {
    QT += texttospeech
    DEFINES += NAVEGACIONCUBA_TIENE_TTS
}

SOURCES += \
    src/GpsFalso.cpp \
    src/Voz.cpp \
    src/VistaConduccion.cpp

HEADERS += \
    src/GpsFalso.h \
    src/Voz.h \
    src/VistaConduccion.h
```

## Constantes con nombre (todas en los `.cpp`, sin números mágicos)

- `kUmbralVozM = 200.0` — distancia a la que se lee la maniobra.
- `kUmbralFueraDeRutaM = 50.0` — distancia al trazado para recalcular.
- `kIntervaloMinimoRecalculoS = 30` — pausa entre recálculos (sin ella, un
  GPS ruidoso recalcularía cada segundo).
- `kMargenManiobraSuperadaM = 10.0` — un giro 10 m atrás ya no es próximo.
- `kUmbralLlegadaM = 50.0` — distancia a la que se anuncia la llegada.

## Cómo se activa la voz

- **Mac (Qt 6.5.3):** el módulo `texttospeech` existe; `qtHaveModule` lo
  encuentra, define `NAVEGACIONCUBA_TIENE_TTS` y la voz suena en español.
  Requiere una voz en español instalada en macOS (Ajustes → Accesibilidad →
  Contenido hablado → Voces); si no hay ninguna, Qt usa la voz por defecto
  del sistema y avisa en la consola, pero el texto sigue siendo español.
- **VM (Qt 5.15.13, apt):** el módulo NO existe; la app compila con el
  backend nulo. La vista muestra el texto de cada maniobra y lo registra
  (`Voz::ultimoTexto()`), pero no suena. **La voz real se prueba en el Mac,
  no en la VM.** Para verificar que el módulo falta (o no) en un Qt dado:
  `qmake -query QT_INSTALL_LIBS` y buscar `libQt5TextToSpeech` /
  `libQt6TextToSpeech`, o compilar con `QT += texttospeech` y ver si qmake
  se queja de módulo desconocido.

## Verificación (VM, Qt 5.15.13, offscreen) — HECHO 2026-12-03

Programa `tests/prueba-conduccion/prueba-conduccion` (se compila aparte,
como los demás tests; su `.pro` lleva el mismo bloque `qtHaveModule`):

```
cd tests/prueba-conduccion
/usr/lib/qt5/bin/qmake prueba-conduccion.pro && make -j4
QT_QPA_PLATFORM=offscreen ./prueba-conduccion
```

Resultado: **18 PASA, 0 FALLA, ×3 corridas** (exit 0 en las tres), con la
ruta real Capitolio → Aeropuerto (coche, 21,7 km, 28 maniobras):

- La vista abre con la primera maniobra («Sal de aquí», 0 m) y la distancia
  restante inicial es ~21,7 km.
- Al avanzar 500 m por el trazado el próximo giro cambia («Gira a la
  derecha en Avenida Simón Bolívar (Reina)», a 320 m) y la distancia
  restante baja ~500 m; el recorrido medido es ~500 m.
- A 150 m de una maniobra se genera el texto de voz: «En 147 m, continúa
  152 m por Zapata» (en la VM la voz es nula: se verifica el texto, no el
  sonido; la consola lo confirma: «Voz: modulo texttospeech no disponible
  en esta compilacion»).
- Una posición a ~550 m del trazado dispara UN recálculo; un segundo desvío
  seguido (respecto al trazado nuevo) NO recalcula (pausa de 30 s); tras
  recalcular sigue habiendo próximo giro.
- `GpsFalso` arranca, a x50 va a 2500 km/h, `avanzar(1000 m)` recorre
  ~1000 m, llega al destino (aeropuerto, a <500 m por el enganche) y se para.

App completa: compilada con Qt 5.15.13 (sin tocar `NavegacionCuba.pro`: se
usó un `.pro` temporal con las mismas líneas, ya borrado) y abierta 20 s
bajo offscreen sin crash (exit 124 = timeout, la app seguía viva). La vista
de conducción dentro de la app se ejercita por el programa de arriba, que
usa las mismas llamadas que la ventana (`iniciar` con la ruta calculada);
el botón «Conducir» en sí (clic) no se puede probar sin GUI y queda para
el Mac. Sin avisos nuevos en los ficheros de conducción (solo los
preexistentes de `qcustomplot`, deprecación de `HighQualityAntialiasing`).

## Qué queda pendiente (Mac)

- **Voz real:** probar en el Mac con Qt 6.5.3 que las maniobras se oyen en
  español al acercarse (200 m) y que la llegada se anuncia. En la VM solo
  se verificó el texto generado.
- **GPS real:** hoy la posición viene del GPS simulado. Conectar la fuente
  real a `VistaConduccion::simularPosicion()` (misma ranura; nada más
  cambia) cuando exista.
- **Recálculo en vivo:** el recálculo se probó con una posición simulada
  fuera de ruta; falta probarlo conduciendo de verdad (o con GPS real).
