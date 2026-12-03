#!/usr/bin/env python3
# -*- coding: utf-8 -*-
"""
construir-indice-fts5.py — Geocodificador FTS5 de NavegacionCuba (Sprint 3, fase 2).

Construye `datos/direcciones.sqlitedb`: calles + numeros de casa +
intersecciones de La Habana-centro (por defecto el mismo rectangulo del
extracto de prueba: lon -82.45..-82.28, lat 22.96..23.20), listos para
que `src/Geocodificador.cpp` los consulte sin internet.

FUENTE DEL DATO (por orden, lo que dice la tarea):
  1. PBF de Cuba de Geofabrik (`https://download.geofabrik.de/caribbean/
     cuba-latest.osm.pbf`): se intenta PRIMERO con una peticion HEAD.
     El 2026-12-03 ese URL redirige a
     `.../caribbean/cuba/cuba-latest.osm.pbf` y devuelve HTTP 404, asi que
     el PBF NO esta disponible; ademas la VM no tiene parser de PBF
     (ni `osmium` ni `osm2pgsql`). Por eso el constructor usa la via 2
     y deja constancia del intento en `meta` (`pbf_intento`).
     Si el PBF vuelve y hay parser, el paso 1 descargaria y extraeria
     calles + numeros + intersecciones del PBF en vez del MBTiles.
  2. MBTiles vectorial OpenMapTiles (`transportation_name` + `housenumber`):
     el mismo dato del que salen el mapa y las rutas, sin descargar nada
     nuevo. La capa `housenumber` trae SOLO el numero (sin calle), asi que
     cada numero se asigna a la calle cuyo tramo pasa mas cerca (<= 150 m);
     las intersecciones se calculan cruzando las polilineas de las calles.

ESQUEMA (estable: crecer a toda La Habana o a Cuba es anadir filas, no
cambiar tablas):
  meta(clave, valor)          version, fuente, bbox, zoom, contadores...
  calles(id, nombre, nombre_norm, ref, lat, lon,
         min_lat, min_lon, max_lat, max_lon, tramos)
                              lat/lon = centro (media de los vertices);
                              nombre_norm = minusculas sin tildes, la
                              misma regla que PlaceIndex::normalize.
  calles_fts                  FTS5 externa sobre calles(nombre_norm).
  numeros(id, calle_id, numero, numero_norm, lat, lon, distancia_m)
                              calle_id NULL = numero sin calle a <= 150 m.
  intersecciones(id, calle_a_id, calle_b_id, lat, lon)
                              un cruce por fila; una pareja de calles
                              puede tener mas de un cruce (se guardan todos).

Uso:
  python3 tools/construir-indice-fts5.py [--mbtiles RUTA] [--salida RUTA]
      [--bbox O,S,E,N] [--solo-mbtiles]

Dependencias: Python 3 + `mapbox-vector-tile` (pip, ya instalado en la VM)
y la stdlib (sqlite3, gzip). No necesita Qt ni internet (salvo el HEAD
del PBF, que se salta con --solo-mbtiles).
"""

import argparse
import gzip
import math
import sqlite3
import sys
import unicodedata
from collections import defaultdict

try:
    import mapbox_vector_tile as mvt
except ImportError:  # pragma: no cover - dependencia documentada arriba
    sys.exit("Falta `mapbox-vector-tile`: pip3 install --break-system-packages mapbox-vector-tile")

try:
    import urllib.request
except ImportError:  # pragma: no cover
    urllib = None

# --- Constantes con nombre (mismas razones que en la libreria) ---------------
PBF_URL = "https://download.geofabrik.de/caribbean/cuba-latest.osm.pbf"
CAPA_CALLES = "transportation_name"
CAPA_NUMEROS = "housenumber"
ZOOM_TRABAJO = 14            # z14: la resolucion a la que LibMapa rutea
EXTENT_TESLA = 4096          # extent MVT de OpenMapTiles
# Dos tramos del mismo nombre a menos de esto (m) son la misma calle: mismo
# criterio que StreetSearch::kJoinM (solape de teselas vecinas y cortes).
UNION_TRAMOS_M = 15.0
# Un numero de casa se asigna a la calle mas cercana solo si esta a menos
# de esto (m): los puntos OSM caen en la entrada del edificio, no sobre
# la linea central; mas alla es otro edificio u otro dato (hito km, etc.).
ASIGNA_NUMERO_M = 150.0
# Dos cruces de la misma pareja de calles a menos de esto (m) son el mismo.
DEDUP_CRUCE_M = 10.0
METROS_POR_GRADO = 111320.0
# Rectangulo por defecto: el mismo del extracto habana-centro.mbtiles.
BBOX_DEFECTO = (-82.45, 22.96, -82.28, 23.20)


# --- Normalizacion: identica a PlaceIndex::normalize (libmapa) ---------------
def normalizar(texto):
    """Minusculas, sin marcas combinantes (tildes y la tilde de la ene:
    'n' queda 'n', igual que en el indice de lugares) y espacios simples."""
    descompuesto = unicodedata.normalize("NFKD", texto)
    sin_marcas = "".join(
        c for c in descompuesto if unicodedata.category(c) not in ("Mn", "Mc", "Me")
    )
    return " ".join(sin_marcas.lower().split())


def normalizar_numero(texto):
    """Como normalizar(), pero sin espacios ni '#': en OSM el numero viene
    a veces como '#908' o '# 410' y el usuario escribe '#908' o '908';
    sin quitar la almohadilla no casarian nunca. '242 A' y '242A' son
    el mismo numero."""
    return normalizar(texto).replace("#", "").replace(" ", "")


# --- Conversion tesela (TMS) -> lon/lat --------------------------------------
def lonlat_de_pixel(col_xyz, fila_xyz, zoom, px, py):
    """Pixel MVT (0..4096, puede salirse por el margen) a lon/lat."""
    n = 2 ** zoom
    lon = (col_xyz + px / EXTENT_TESLA) / n * 360.0 - 180.0
    y = fila_xyz + py / EXTENT_TESLA
    lat = math.degrees(math.atan(math.sinh(math.pi * (1.0 - 2.0 * y / n))))
    return lon, lat


def teselas_en_bbox(bbox, zoom):
    """(x0, x1, fila_tms0, fila_tms1) que cubren el rectangulo."""
    oeste, sur, este, norte = bbox
    n = 2 ** zoom

    def x_de(lon):
        return int((lon + 180.0) / 360.0 * n)

    def y_de(lat):
        return int((1.0 - math.asinh(math.tan(math.radians(lat))) / math.pi) / 2.0 * n)

    x0, x1 = sorted((x_de(oeste), x_de(este)))
    y0, y1 = sorted((y_de(norte), y_de(sur)))
    # MBTiles guarda la fila TMS (origen abajo): fila = 2^z - 1 - y.
    return x0, x1, (n - 1) - y1, (n - 1) - y0


# --- Geometria plana local (suficiente a decenas de metros) -------------------
def _a_metros(lon, lat, lon0, lat0):
    return ((lon - lon0) * METROS_POR_GRADO * math.cos(math.radians(lat0)),
            (lat - lat0) * METROS_POR_GRADO)


def dist_punto_segmento_m(p, a, b):
    """Distancia (m) del punto p al segmento a-b (lon/lat)."""
    ax, ay = _a_metros(a[0], a[1], p[0], p[1])
    bx, by = _a_metros(b[0], b[1], p[0], p[1])
    dx, dy = bx - ax, by - ay
    len2 = dx * dx + dy * dy
    t = 0.0 if len2 == 0.0 else max(0.0, min(1.0, (-ax * dx - ay * dy) / len2))
    return math.hypot(ax + t * dx, ay + t * dy)


def dist_punto_polilinea_m(p, linea):
    """Distancia (m) del punto a la polilinea y el punto mas cercano."""
    mejor = float("inf")
    cercano = linea[0]
    for i in range(len(linea) - 1):
        d = dist_punto_segmento_m(p, linea[i], linea[i + 1])
        if d < mejor:
            mejor = d
            # Punto mas cercano sobre ese segmento (recalculado barato).
            ax, ay = _a_metros(linea[i][0], linea[i][1], p[0], p[1])
            bx, by = _a_metros(linea[i + 1][0], linea[i + 1][1], p[0], p[1])
            dx, dy = bx - ax, by - ay
            len2 = dx * dx + dy * dy
            t = 0.0 if len2 == 0.0 else max(0.0, min(1.0, (-ax * dx - ay * dy) / len2))
            cercano = (linea[i][0] + t * (linea[i + 1][0] - linea[i][0]),
                       linea[i][1] + t * (linea[i + 1][1] - linea[i][1]))
    if len(linea) == 1:
        mejor = math.hypot(*_a_metros(linea[0][0], linea[0][1], p[0], p[1]))
        cercano = linea[0]
    return mejor, cercano


def dist_polilineas_m(l1, l2):
    """Distancia minima (m) entre dos polilineas (0 si se cruzan)."""
    if segmentos_se_cruzan(l1, l2):
        return 0.0
    mejor = float("inf")
    for p in l1:
        d, _ = dist_punto_polilinea_m(p, l2)
        mejor = min(mejor, d)
    for p in l2:
        d, _ = dist_punto_polilinea_m(p, l1)
        mejor = min(mejor, d)
    return mejor


def _orientacion(a, b, c):
    v = (b[0] - a[0]) * (c[1] - a[1]) - (b[1] - a[1]) * (c[0] - a[0])
    if abs(v) < 1e-12:
        return 0
    return 1 if v > 0 else -1


def _en_segmento(a, b, c):
    # b sobre el segmento a-c (colineal, dentro del rectangulo).
    return (min(a[0], c[0]) - 1e-12 <= b[0] <= max(a[0], c[0]) + 1e-12
            and min(a[1], c[1]) - 1e-12 <= b[1] <= max(a[1], c[1]) + 1e-12)


def _cruce_segmentos(a, b, c, d):
    """Punto de cruce de los segmentos a-b y c-d, o None si no se tocan."""
    o1, o2, o3, o4 = _orientacion(a, b, c), _orientacion(a, b, d), \
        _orientacion(c, d, a), _orientacion(c, d, b)
    toca = (o1 != o2 and o3 != o4)
    if not toca:
        # Casos colineales / extremos sobre el otro segmento (cruce en T).
        if o1 == 0 and _en_segmento(a, c, b):
            return c
        if o2 == 0 and _en_segmento(a, d, b):
            return d
        if o3 == 0 and _en_segmento(c, a, d):
            return a
        if o4 == 0 and _en_segmento(c, b, d):
            return b
        return None
    # Interseccion de las dos rectas (en lon/lat, plano local: vale a esta escala).
    den = (b[0] - a[0]) * (d[1] - c[1]) - (b[1] - a[1]) * (d[0] - c[0])
    if abs(den) < 1e-15:
        return ((a[0] + b[0]) / 2.0, (a[1] + b[1]) / 2.0)
    t = ((c[0] - a[0]) * (d[1] - c[1]) - (c[1] - a[1]) * (d[0] - c[0])) / den
    return (a[0] + t * (b[0] - a[0]), a[1] + t * (b[1] - a[1]))


def segmentos_se_cruzan(l1, l2):
    for i in range(len(l1) - 1):
        for j in range(len(l2) - 1):
            if _cruce_segmentos(l1[i], l1[i + 1], l2[j], l2[j + 1]) is not None:
                return True
    return False


def cruces_polilineas(l1, l2):
    """Todos los puntos de cruce de dos polilineas (lon/lat)."""
    puntos = []
    for i in range(len(l1) - 1):
        for j in range(len(l2) - 1):
            p = _cruce_segmentos(l1[i], l1[i + 1], l2[j], l2[j + 1])
            if p is not None:
                puntos.append(p)
    return puntos


# --- Union-find para agrupar tramos del mismo nombre en una calle ------------
class UnionFind:
    def __init__(self, n):
        self.padre = list(range(n))

    def raiz(self, i):
        while self.padre[i] != i:
            self.padre[i] = self.padre[self.padre[i]]
            i = self.padre[i]
        return i

    def unir(self, a, b):
        ra, rb = self.raiz(a), self.raiz(b)
        if ra != rb:
            self.padre[ra] = rb


# --- Paso 1: intento del PBF (documentado; hoy falla con 404) -----------------
def intentar_pbf(url):
    """Devuelve (disponible, motivo). Solo un HEAD: sin parser de PBF en la
    VM no tiene sentido descargar cientos de MB para no poder leerlos."""
    if urllib is None:
        return False, "sin urllib en este Python"
    try:
        req = urllib.request.Request(url, method="HEAD")
        with urllib.request.urlopen(req, timeout=20) as resp:
            if resp.status == 200:
                return True, "HTTP 200"
            return False, "HTTP %d" % resp.status
    except Exception as e:  # 404 tras la redireccion, timeout, DNS...
        return False, "%s: %s" % (type(e).__name__, e)


# --- Paso 2: leer calles y numeros del MBTiles --------------------------------
def leer_mbtiles(ruta_mbtiles, bbox, zoom):
    """Devuelve (tramos_por_nombre, numeros) con geometria en lon/lat.
    tramos_por_nombre: nombre_norm -> [(nombre_mostrar, ref, polilinea)]."""
    x0, x1, r0, r1 = teselas_en_bbox(bbox, zoom)
    db = sqlite3.connect("file:%s?mode=ro" % ruta_mbtiles, uri=True)
    tramos = defaultdict(list)
    numeros = []  # (numero, lon, lat)
    n_teselas = 0
    n_teselas_con_dato = 0
    filas = db.execute(
        "SELECT tile_column, tile_row, tile_data FROM tiles"
        " WHERE zoom_level=? AND tile_column BETWEEN ? AND ?"
        " AND tile_row BETWEEN ? AND ?",
        (zoom, x0, x1, r0, r1)).fetchall()
    for col_tms, fila_tms, blob in filas:
        n_teselas += 1
        fila_xyz = (2 ** zoom - 1) - fila_tms
        try:
            tesela = mvt.decode(gzip.decompress(blob))
        except Exception:
            continue  # tesela ilegible: se salta, no se aborta el indice
        capa_calles = tesela.get(CAPA_CALLES)
        capa_numeros = tesela.get(CAPA_NUMEROS)
        if not capa_calles and not capa_numeros:
            continue
        n_teselas_con_dato += 1

        def a_lonlat(geom):
            """Geometria MVT -> lista de polilineas en lon/lat."""
            tipo = geom["type"]
            coords = geom["coordinates"]
            if tipo == "LineString":
                return [[lonlat_de_pixel(col_tms, fila_xyz, zoom, px, py)
                         for px, py in coords]]
            if tipo == "MultiLineString":
                return [[lonlat_de_pixel(col_tms, fila_xyz, zoom, px, py)
                         for px, py in linea] for linea in coords]
            return []

        for feat in (capa_calles or {}).get("features", []):
            props = feat.get("properties") or {}
            nombre = props.get("name") or props.get("name:latin") or props.get("ref")
            if not nombre or not str(nombre).strip():
                continue  # tramo sin nombre: no es buscable por calle
            for linea in a_lonlat(feat.get("geometry") or {}):
                if len(linea) < 2:
                    continue
                tramos[normalizar(str(nombre))].append(
                    (str(nombre), str(props.get("ref") or ""), linea))
        for feat in (capa_numeros or {}).get("features", []):
            props = feat.get("properties") or {}
            numero = props.get("housenumber")
            geom = feat.get("geometry") or {}
            if numero is None:
                continue
            # Point (un numero) o MultiPoint (el mismo numero en varias
            # entradas del edificio: 1041 de 5041 en La Habana-centro).
            puntos = []
            if geom.get("type") == "Point":
                puntos = [geom["coordinates"]]
            elif geom.get("type") == "MultiPoint":
                puntos = list(geom["coordinates"])
            for px, py in puntos:
                lon, lat = lonlat_de_pixel(col_tms, fila_xyz, zoom, px, py)
                numeros.append((str(numero), lon, lat))
    db.close()
    print("Teselas z%d en el rectangulo: %d (con capas: %d)"
          % (zoom, n_teselas, n_teselas_con_dato))
    return tramos, numeros


# --- Paso 3: agrupar tramos en calles -----------------------------------------
def agrupar_calles(tramos_por_nombre):
    """Una fila por calle fisica: mismo nombre normalizado + tramos que se
    tocan (<= UNION_TRAMOS_M). Dos 'Calle 5' de barrios distintos quedan
    como dos calles, como en StreetSearch."""
    calles = []  # dicts con nombre, ref, polilineas, centro, bbox
    for nombre_norm, lista in tramos_por_nombre.items():
        # Deduplicar la misma polilinea (las teselas vecinas se solapan).
        vistas = {}
        for nombre_mostrar, ref, linea in lista:
            clave = tuple((round(x, 6), round(y, 6)) for x, y in linea)
            vistas.setdefault(clave, (nombre_mostrar, ref, linea))
        unicos = list(vistas.values())
        uf = UnionFind(len(unicos))
        for i in range(len(unicos)):
            for j in range(i + 1, len(unicos)):
                if dist_polilineas_m(unicos[i][2], unicos[j][2]) <= UNION_TRAMOS_M:
                    uf.unir(i, j)
        grupos = defaultdict(list)
        for i, tramo in enumerate(unicos):
            grupos[uf.raiz(i)].append(tramo)
        for grupo in grupos.values():
            nombre_mostrar = max(
                (t[0] for t in grupo),
                key=lambda n: sum(1 for t in grupo if t[0] == n))
            refs = [t[1] for t in grupo if t[1]]
            ref = max(refs, key=refs.count) if refs else ""
            puntos = [p for t in grupo for p in t[2]]
            lons = [p[0] for p in puntos]
            lats = [p[1] for p in puntos]
            calles.append({
                "nombre": nombre_mostrar,
                "nombre_norm": nombre_norm,
                "ref": ref,
                "polilineas": [t[2] for t in grupo],
                "lon": sum(lons) / len(lons),
                "lat": sum(lats) / len(lats),
                "min_lon": min(lons), "max_lon": max(lons),
                "min_lat": min(lats), "max_lat": max(lats),
                "tramos": len(grupo),
            })
    calles.sort(key=lambda c: c["nombre_norm"])
    return calles


# --- Paso 4: asignar numeros a la calle mas cercana ---------------------------
def asignar_numeros(numeros, calles):
    """Cada numero -> (calle_id o None, distancia_m). Rejilla de segmentos
    para no comparar cada numero con cada tramo."""
    # Indice: celda de 0.002 grados (~220 m) -> [(calle_idx, polilinea)].
    # Cada segmento se registra en TODAS las celdas que cubre su caja
    # (no solo en las de sus extremos: un tramo largo cruza celdas sin
    # extremo dentro y un numero pegado a su mitad no lo encontraria).
    celda = 0.002

    def celdas_de_segmento(a, b):
        x0, x1 = sorted((int(a[0] // celda), int(b[0] // celda)))
        y0, y1 = sorted((int(a[1] // celda), int(b[1] // celda)))
        return [(x, y) for x in range(x0, x1 + 1) for y in range(y0, y1 + 1)]

    rejilla = defaultdict(list)
    for ci, calle in enumerate(calles):
        for linea in calle["polilineas"]:
            for i in range(len(linea) - 1):
                for celda_xy in celdas_de_segmento(linea[i], linea[i + 1]):
                    rejilla[celda_xy].append((ci, linea))
    asignados = []
    for numero, lon, lat in numeros:
        cx, cy = int(lon // celda), int(lat // celda)
        mejor_d, mejor_calle = float("inf"), None
        for dx in (-1, 0, 1):
            for dy in (-1, 0, 1):
                for ci, linea in rejilla.get((cx + dx, cy + dy), []):
                    d, _ = dist_punto_polilinea_m((lon, lat), linea)
                    if d < mejor_d:
                        mejor_d, mejor_calle = d, ci
        if mejor_calle is not None and mejor_d <= ASIGNA_NUMERO_M:
            asignados.append((numero, lon, lat, mejor_calle, mejor_d))
        else:
            asignados.append((numero, lon, lat, None, None))
    return asignados


# --- Paso 5: intersecciones (cruces de polilineas de calles distintas) --------
def calcular_intersecciones(calles):
    """Lista de (calle_a_idx, calle_b_idx, lon, lat)."""
    celda = 0.002
    rejilla = defaultdict(list)
    for ci, calle in enumerate(calles):
        for linea in calle["polilineas"]:
            for i in range(len(linea) - 1):
                a, b = linea[i], linea[i + 1]
                x0, x1 = sorted((int(a[0] // celda), int(b[0] // celda)))
                y0, y1 = sorted((int(a[1] // celda), int(b[1] // celda)))
                for x in range(x0, x1 + 1):
                    for y in range(y0, y1 + 1):
                        rejilla[(x, y)].append((ci, linea))
    vistos_segmento = set()
    cruces = []
    for celda_xy, entradas in rejilla.items():
        for i in range(len(entradas)):
            for j in range(i + 1, len(entradas)):
                ci, li = entradas[i]
                cj, lj = entradas[j]
                if ci == cj:
                    continue
                # Cada pareja de SEGMENTOS se cruza una sola vez (las celdas
                # vecinas repiten el mismo segmento).
                clave_seg = (id(li), id(lj)) if id(li) < id(lj) else (id(lj), id(li))
                if clave_seg in vistos_segmento:
                    continue
                vistos_segmento.add(clave_seg)
                for p in cruces_polilineas(li, lj):
                    cruces.append((ci, cj, p[0], p[1]))
    # Deduplicar por pareja de calles y cercania (un cruce en T genera el
    # mismo punto desde varios segmentos vecinos).
    unicos = []
    vistos = set()
    for ci, cj, lon, lat in cruces:
        a, b = (ci, cj) if ci < cj else (cj, ci)
        clave = (a, b, round(lon, 4), round(lat, 4))
        if clave in vistos:
            continue
        vistos.add(clave)
        unicos.append((a, b, lon, lat))
    return unicos


# --- Paso 6: escribir el SQLite FTS5 ------------------------------------------
ESQUEMA = """
CREATE TABLE meta(clave TEXT PRIMARY KEY, valor TEXT NOT NULL);
CREATE TABLE calles(
    id INTEGER PRIMARY KEY, nombre TEXT NOT NULL, nombre_norm TEXT NOT NULL,
    ref TEXT NOT NULL DEFAULT '',
    lat REAL NOT NULL, lon REAL NOT NULL,
    min_lat REAL NOT NULL, min_lon REAL NOT NULL,
    max_lat REAL NOT NULL, max_lon REAL NOT NULL,
    tramos INTEGER NOT NULL);
CREATE VIRTUAL TABLE calles_fts USING fts5(
    nombre_norm, content='calles', content_rowid='id');
CREATE TABLE numeros(
    id INTEGER PRIMARY KEY, calle_id INTEGER REFERENCES calles(id),
    numero TEXT NOT NULL, numero_norm TEXT NOT NULL,
    lat REAL NOT NULL, lon REAL NOT NULL, distancia_m REAL);
CREATE INDEX numeros_calle_numero ON numeros(calle_id, numero_norm);
CREATE INDEX numeros_numero ON numeros(numero_norm);
CREATE TABLE intersecciones(
    id INTEGER PRIMARY KEY,
    calle_a_id INTEGER NOT NULL REFERENCES calles(id),
    calle_b_id INTEGER NOT NULL REFERENCES calles(id),
    lat REAL NOT NULL, lon REAL NOT NULL);
CREATE INDEX intersecciones_par ON intersecciones(calle_a_id, calle_b_id);
"""


def escribir_bd(ruta_salida, meta, calles, numeros_asignados, cruces):
    # Reconstruccion completa: la salida anterior, si existe, se sustituye
    # (sin esto el segundo run muere con "table meta already exists").
    import os
    if os.path.exists(ruta_salida):
        os.remove(ruta_salida)
    db = sqlite3.connect(ruta_salida)
    db.executescript(ESQUEMA)
    for clave, valor in meta.items():
        db.execute("INSERT INTO meta(clave, valor) VALUES (?, ?)",
                   (clave, str(valor)))
    for i, c in enumerate(calles):
        db.execute(
            "INSERT INTO calles(id, nombre, nombre_norm, ref, lat, lon,"
            " min_lat, min_lon, max_lat, max_lon, tramos)"
            " VALUES (?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?)",
            (i + 1, c["nombre"], c["nombre_norm"], c["ref"], c["lat"], c["lon"],
             c["min_lat"], c["min_lon"], c["max_lat"], c["max_lon"], c["tramos"]))
    # FTS5 externa: se reconstruye de una vez (la BD es de solo lectura
    # despues de construirla, no hacen falta triggers de sincronizacion).
    db.execute("INSERT INTO calles_fts(calles_fts) VALUES('rebuild')")
    for i, (numero, lon, lat, calle_idx, dist_m) in enumerate(numeros_asignados):
        db.execute(
            "INSERT INTO numeros(id, calle_id, numero, numero_norm, lat, lon,"
            " distancia_m) VALUES (?, ?, ?, ?, ?, ?, ?)",
            (i + 1, None if calle_idx is None else calle_idx + 1,
             numero, normalizar_numero(numero), lat, lon, dist_m))
    for i, (a, b, lon, lat) in enumerate(cruces):
        db.execute(
            "INSERT INTO intersecciones(id, calle_a_id, calle_b_id, lat, lon)"
            " VALUES (?, ?, ?, ?, ?)",
            (i + 1, a + 1, b + 1, lat, lon))
    db.commit()
    db.execute("ANALYZE")
    db.execute("VACUUM")
    db.commit()
    db.close()


# --- Principal -----------------------------------------------------------------
def main():
    ap = argparse.ArgumentParser(description=__doc__.split("\n")[1])
    ap.add_argument("--mbtiles", default="",
                    help="MBTiles vectorial (defecto: datos/habana-centro.mbtiles"
                    " junto al proyecto; si no existe, el fichero completo)")
    ap.add_argument("--salida", default="",
                    help="BD de salida (defecto: datos/direcciones.sqlitedb)")
    ap.add_argument("--bbox", default=",".join(map(str, BBOX_DEFECTO)),
                    help="O,S,E,N en grados (defecto: La Habana-centro)")
    ap.add_argument("--solo-mbtiles", action="store_true",
                    help="Saltar el intento del PBF de Geofabrik")
    args = ap.parse_args()

    raiz = __file__.rsplit("/tools/", 1)[0] if "/tools/" in __file__ else "."
    mbtiles = args.mbtiles
    if not mbtiles:
        candidato = raiz + "/datos/habana-centro.mbtiles"
        completo = "/home/hatch/workspace/user/files/cuba-osm-z16.mbtiles"
        import os
        mbtiles = candidato if os.path.exists(candidato) else completo
    salida = args.salida or (raiz + "/datos/direcciones.sqlitedb")
    bbox = tuple(float(v) for v in args.bbox.split(","))
    assert len(bbox) == 4, "--bbox necesita O,S,E,N"

    pbf_motivo = "no intentado (--solo-mbtiles)"
    if not args.solo_mbtiles:
        disponible, motivo = intentar_pbf(PBF_URL)
        pbf_motivo = "disponible (%s)" % motivo if disponible else \
            "no disponible (%s)" % motivo
        print("PBF Geofabrik %s: %s" % (PBF_URL, pbf_motivo))
        if disponible:
            try:
                import osmium  # noqa: F401
            except ImportError:
                pbf_motivo += "; sin parser osmium en la VM, se usa el MBTiles"
                print("PBF disponible pero sin parser: se usa el MBTiles.")
            else:
                print("PBF disponible Y hay parser osmium: este constructor"
                      " aun no implementa la extraccion del PBF; se usa el"
                      " MBTiles (via documentada de reserva).")

    print("Fuente MBTiles: %s  bbox=%s zoom=%d" % (mbtiles, bbox, ZOOM_TRABAJO))
    tramos, numeros = leer_mbtiles(mbtiles, bbox, ZOOM_TRABAJO)
    print("Tramos con nombre: %d (nombres distintos: %d); numeros: %d"
          % (sum(len(v) for v in tramos.values()), len(tramos), len(numeros)))

    calles = agrupar_calles(tramos)
    print("Calles fisicas (mismo nombre + tramos que se tocan): %d" % len(calles))
    asignados = asignar_numeros(numeros, calles)
    con_calle = sum(1 for a in asignados if a[3] is not None)
    print("Numeros asignados a una calle (<= %.0f m): %d de %d"
          % (ASIGNA_NUMERO_M, con_calle, len(asignados)))
    cruces = calcular_intersecciones(calles)
    pares = len({(a, b) for a, b, _, _ in cruces})
    print("Cruces calculados: %d (parejas de calles: %d)" % (len(cruces), pares))

    meta = {
        "version": "1",
        "fuente": "MBTiles vectorial OpenMapTiles (%s), z%d, capas %s + %s"
                  % (mbtiles, ZOOM_TRABAJO, CAPA_CALLES, CAPA_NUMEROS),
        "pbf_intento": "%s -> %s" % (PBF_URL, pbf_motivo),
        "bbox": ",".join(map(str, bbox)),
        "zoom": str(ZOOM_TRABAJO),
        "calles": str(len(calles)),
        "numeros": str(len(asignados)),
        "numeros_con_calle": str(con_calle),
        "intersecciones": str(len(cruces)),
    }
    escribir_bd(salida, meta, calles, asignados, cruces)
    import os
    print("Escrito %s (%.2f MB)" % (salida, os.path.getsize(salida) / 1e6))
    return 0


if __name__ == "__main__":
    sys.exit(main())
