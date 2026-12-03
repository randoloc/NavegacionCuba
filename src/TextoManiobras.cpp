#include "TextoManiobras.h"

#include <QLocale>
#include <QtMath>

namespace navegacion {

QString formatearDistancia(double metros)
{
    const QLocale es(QLocale::Spanish);
    if (metros < 1000.0)
        return QStringLiteral("%1 m").arg(es.toString(qRound(metros)));
    return QStringLiteral("%1 km").arg(es.toString(metros / 1000.0, 'f', 1));
}

namespace {

//! Calle de salida: el nombre, o la referencia si no hay nombre, o vacio.
//! La libreria ya pone nombre-o-ref en street, asi que ref solo cubre el
//! caso en que street venga vacia y ref no.
QString calleDe(const libmapa::Maneuver &maniobra)
{
    if (!maniobra.street.isEmpty())
        return maniobra.street;
    return maniobra.ref;
}

//! " en {calle}" si hay calle; vacio si no la hay.
QString enCalle(const libmapa::Maneuver &maniobra)
{
    const QString calle = calleDe(maniobra);
    if (calle.isEmpty())
        return QString();
    return QStringLiteral(" en %1").arg(calle);
}

//! " por {calle}" si hay calle; vacio si no la hay.
QString porCalle(const libmapa::Maneuver &maniobra)
{
    const QString calle = calleDe(maniobra);
    if (calle.isEmpty())
        return QString();
    return QStringLiteral(" por %1").arg(calle);
}

}  // namespace

QString textoManiobra(const libmapa::Maneuver &maniobra)
{
    switch (maniobra.type) {
    case libmapa::ManeuverType::Depart:
        // La salida es "por" la calle por la que se empieza a andar.
        if (calleDe(maniobra).isEmpty())
            return QStringLiteral("Sal de aquí");
        return QStringLiteral("Sal por %1").arg(calleDe(maniobra));
    case libmapa::ManeuverType::Continue:
        // El tramo que sigue se mide con legLengthM: es la distancia que se
        // anda por esa calle hasta la siguiente maniobra.
        if (maniobra.legLengthM > 0.0)
            return QStringLiteral("Continúa %1%2")
                .arg(formatearDistancia(maniobra.legLengthM), porCalle(maniobra));
        if (calleDe(maniobra).isEmpty())
            return QStringLiteral("Continúa");
        return QStringLiteral("Continúa por %1").arg(calleDe(maniobra));
    case libmapa::ManeuverType::TurnSlightLeft:
        return QStringLiteral("Gira levemente a la izquierda%1").arg(enCalle(maniobra));
    case libmapa::ManeuverType::TurnLeft:
        return QStringLiteral("Gira a la izquierda%1").arg(enCalle(maniobra));
    case libmapa::ManeuverType::TurnSharpLeft:
        return QStringLiteral("Gira bruscamente a la izquierda%1").arg(enCalle(maniobra));
    case libmapa::ManeuverType::TurnSlightRight:
        return QStringLiteral("Gira levemente a la derecha%1").arg(enCalle(maniobra));
    case libmapa::ManeuverType::TurnRight:
        return QStringLiteral("Gira a la derecha%1").arg(enCalle(maniobra));
    case libmapa::ManeuverType::TurnSharpRight:
        return QStringLiteral("Gira bruscamente a la derecha%1").arg(enCalle(maniobra));
    case libmapa::ManeuverType::UTurn:
        return QStringLiteral("Cambia de sentido%1").arg(enCalle(maniobra));
    case libmapa::ManeuverType::RoundaboutEnter:
        // Reservado: la capa no trae la clave junction y la libreria no las
        // emite en esta version, pero el texto ya queda listo.
        return QStringLiteral("Entra en la rotonda");
    case libmapa::ManeuverType::RoundaboutExit:
        return QStringLiteral("Sal de la rotonda%1").arg(porCalle(maniobra));
    case libmapa::ManeuverType::Arrive:
        return QStringLiteral("Llegada a destino");
    }
    return QStringLiteral("Continúa");
}

}  // namespace navegacion
