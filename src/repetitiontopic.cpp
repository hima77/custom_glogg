/*
 * This file is part of custom_glogg, which is based on glogg.
 *
 * glogg is free software: you can redistribute it and/or modify
 * it under the terms of the GNU General Public License as published by
 * the Free Software Foundation, either version 3 of the License, or
 * (at your option) any later version.
 *
 * glogg is distributed in the hope that it will be useful,
 * but WITHOUT ANY WARRANTY; without even the implied warranty of
 * MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
 * GNU General Public License for more details.
 *
 * You should have received a copy of the GNU General Public License
 * along with glogg.  If not, see <http://www.gnu.org/licenses/>.
 */

#include "repetitiontopic.h"

#include <QCoreApplication>
#include <QFile>
#include <QRegularExpression>

#include "scenariolist.h"

namespace RepetitionTopics {

namespace {
// Same as repetition.txt
const char* const DEFAULT_TOPICS =
    "Battery|batter|charger|charging|fuelgauge|sec_bat|max77705_(chg|fg)\n"
    "Audio|audio|\\bAHAL\\b\n"
    "Wi-Fi|wifi|wlan|wpa_supplicant|cnss\n"
    "Bluetooth|bluetooth|\\bbt_\n"
    "Thermal|thermal|tsens|cooling\n";
}

QString fileName()
{
    return QCoreApplication::applicationDirPath() + "/repetition.txt";
}

QList<RepetitionTopic> load()
{
    QFile file( fileName() );
    return addBuiltIn( parse( file.open( QIODevice::ReadOnly ) ?
                file.readAll() : QByteArray( DEFAULT_TOPICS ) ) );
}

QList<RepetitionTopic> addBuiltIn( const QList<RepetitionTopic>& custom )
{
    RepetitionTopic vibrator{ RepetitionTopic::Custom, "Vibrator", "vibrat|haptic", QString() };
    QList<RepetitionTopic> others;
    for ( const RepetitionTopic& topic : custom ) {
        if ( topic.name.compare( vibrator.name, Qt::CaseInsensitive ) == 0 )
            vibrator = topic;
        else
            others << topic;
    }
    return QList<RepetitionTopic>{ { RepetitionTopic::Usb, "USB", QString(), QString() }, vibrator }
        + others << RepetitionTopic{ RepetitionTopic::All, "All", QString(), QString() };
}

QList<RepetitionTopic> parse( const QByteArray& content )
{
    QList<RepetitionTopic> topics;
    // (same format)
    for ( const Scenario& line : ScenarioList::parse( content ) ) {
        const QRegularExpression regexp( line.description );
        topics << RepetitionTopic{ RepetitionTopic::Custom, line.name, line.description,
            regexp.isValid() ? QString() : regexp.errorString() };
    }
    return topics;
}

}
