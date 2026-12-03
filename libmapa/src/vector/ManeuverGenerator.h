#ifndef LIBMAPA_VECTOR_MANEUVERGENERATOR_H_
#define LIBMAPA_VECTOR_MANEUVERGENERATOR_H_

#include "libmapa/Maneuvers.h"
#include "libmapa/Places.h"
#include "tiles/TileDataset.h"

#include <QGeoCoordinate>
#include <QPair>
#include <QString>
#include <QVector>

#include <functional>

namespace libmapa {

/*!
 * \brief Maniobras giro a giro de una ruta ya calculada. Solo núcleo: lo usan
 *        `MapWidget::routeManeuvers` y las pruebas.
 *
 * El generador es un post-proceso: no toca el cálculo de la ruta, solo lee su trazado.
 * Agrupa los vértices por la calle que se sigue (capa `transportation_name`), mide el
 * ángulo de giro en cada cruce y clasifica la maniobra. La primera es siempre Depart
 * y la última siempre Arrive; en medio sale una maniobra donde cambia la calle o donde
 * la ruta gira de forma apreciable en un cruce.
 *
 * LÍMITE (verificado en las teselas de La Habana): la capa `transportation` de
 * OpenMapTiles no marca las rotondas (no hay clave `junction`), así que este generador
 * nunca emite RoundaboutEnter/RoundaboutExit: una rotonda sale como los giros sueltos
 * que la forman. El enum los reserva para un dataset que sí las marque.
 */
namespace routeplanner {

/*!
 * \brief Las maniobras de \a route, con los nombres de calle del mismo \a dataset.
 *
 * Vuelve a leer las teselas z14 (o la más alta del MBTiles) que cubre la ruta, solo la
 * capa `transportation_name`, y cruza cada tramo del trazado con la calle más cercana
 * (hasta 20 m). Vacío si la ruta no es válida o no hay mapa vectorial.
 *
 * \a progress (opcional) recibe (filas leídas, filas totales) y, si devuelve false, corta.
 */
QVector<Maneuver> maneuvers(const TileDataset &dataset, const RouteResult &route,
                            const std::function<bool(int, int)> &progress = nullptr);

/*!
 * \brief Las maniobras de un trazado, sin leer ningún mapa: el núcleo puro (geometría).
 *
 * \a streetAt recibe el punto medio de cada tramo del trazado y devuelve su calle
 * (nombre, ref); vacío si no se conoce. Sirve para probar la clasificación de giros
 * con trazados sintéticos sin depender de teselas.
 *
 * La primera maniobra es Depart y la última Arrive. Vacío si el trazado tiene menos
 * de dos puntos.
 */
QVector<Maneuver> maneuversFromPath(const QVector<QGeoCoordinate> &path,
                                    const std::function<QPair<QString, QString>(const QGeoCoordinate &)> &streetAt);

} // namespace routeplanner

} // namespace libmapa

#endif // LIBMAPA_VECTOR_MANEUVERGENERATOR_H_
