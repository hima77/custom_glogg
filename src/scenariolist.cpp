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


#include "scenariolist.h"

#include <QCoreApplication>
#include <QFile>
#include <QStringList>
#include <QTextCodec>

namespace ScenarioList {

QString fileName()
{
    return QCoreApplication::applicationDirPath() + "/scenario.txt";
}

QList<Scenario> load()
{
    QFile file( fileName() );
    return file.open( QIODevice::ReadOnly ) ?
        parse( file.readAll() ) : QList<Scenario>();
}

QList<Scenario> parse( const QByteArray& content )
{
    QTextCodec::ConverterState state;
    QString text = QTextCodec::codecForName( "UTF-8" )->toUnicode(
            content.constData(), content.size(), &state );
    if ( state.invalidChars > 0 || state.remainingChars > 0 ) {
        // Probably saved by an old Korean text editor
        if ( QTextCodec* codec = QTextCodec::codecForName( "CP949" ) )
            text = codec->toUnicode( content );
    }
    if ( text.startsWith( QChar( 0xFEFF ) ) )
        text.remove( 0, 1 );

    QList<Scenario> scenarios;
    for ( const QString& line : text.split( '\n' ) ) {
        // Only the first separator matters
        const int separator = line.indexOf( '|' );
        if ( separator < 0 )
            continue;

        const Scenario scenario = { line.left( separator ).trimmed(),
            line.mid( separator + 1 ).trimmed() };
        if ( !scenario.name.isEmpty() && !scenario.description.isEmpty() )
            scenarios << scenario;
    }

    return scenarios;
}

}
