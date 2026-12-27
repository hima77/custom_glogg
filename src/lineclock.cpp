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


#include "lineclock.h"

#include <algorithm>

#include <QDateTime>
#include <QRegularExpression>

namespace {
    const LineTime NO_TIME = { false, false, 0 };

    qint64 toMs( const QDate& date, const QString& time )
    {
        // (more or less than 3 decimals are possible)
        const QTime parsed = QTime::fromString( time.left( 8 ), "HH:mm:ss" );
        if ( !date.isValid() || !parsed.isValid() )
            return -1;
        return QDateTime( date, parsed, Qt::UTC ).toMSecsSinceEpoch()
            + time.mid( 9, 3 ).leftJustified( 3, '0' ).toInt();
    }

    const QRegularExpression& kernelRegexp()
    {
        static const QRegularExpression regexp( "^(?:<\\d+>)?\\[\\s*(\\d+\\.\\d{6})\\]" );
        return regexp;
    }
}

QString LineTime::toString() const
{
    return valid ? QDateTime::fromMSecsSinceEpoch( wall, Qt::UTC )
        .toString( "MM-dd HH:mm:ss.zzz" ) : QString();
}

qint64 LineClock::toWall( int month, int day, const QString& time ) const
{
    // The log is older than its capture, with some margin
    const QDate limit = capture_.addDays( 7 );
    int year = limit.year();
    // (29/02 is not valid every year)
    while ( year > limit.year() - 4 && ( !QDate::isValid( year, month, day )
                || QDate( year, month, day ) > limit ) )
        --year;
    return toMs( QDate( year, month, day ), time );
}

void LineClock::addSection( qint64 first_line, Kernel kernel )
{
    sections_ << Section{ first_line, kernel };
}

void LineClock::setKernelClocks( const LogClock& current, const LogClock& previous )
{
    current_ = current;
    previous_ = previous;
    hasKernelClocks_ = true;
}

bool LineClock::isKernelLine( const QString& text )
{
    return ( text.startsWith( '[' ) || text.startsWith( '<' ) )
        && kernelRegexp().match( text ).hasMatch();
}

LineTime LineClock::time( qint64 line, const QString& text ) const
{
    if ( text.startsWith( '[' ) || text.startsWith( '<' ) ) {
        const auto match = kernelRegexp().match( text );
        if ( !match.hasMatch() || !hasKernelClocks_ )
            return NO_TIME;

        const auto next = std::upper_bound( sections_.begin(), sections_.end(), line,
                []( qint64 l, const Section& section ) { return l < section.first; } );
        // (a simple log has no section)
        const Kernel kernel = ( next == sections_.begin() ) ? Current : ( next - 1 )->kernel;
        if ( kernel == Unknown )
            return NO_TIME;
        const double time = match.captured( 1 ).toDouble();
        const auto conversion = ( kernel == Current ? current_ : previous_ ).convert( time );
        return { conversion.valid, true, conversion.wall, time, kernel == Previous };
    }

    if ( text.isEmpty() || !text[0].isDigit() )
        return NO_TIME;

    // logcat, with an optional year, or any log with an ISO date
    static const QRegularExpression regexp( "^(?:(\\d{4})-)?(\\d\\d)-(\\d\\d)[ T]"
            "(\\d\\d:\\d\\d:\\d\\d(?:[.,]\\d{1,3})?)" );
    // sfslog: 26-12-25 (GMT+09:00) 22:47:37.769
    static const QRegularExpression saved_regexp( "^(\\d\\d)-(\\d\\d)-(\\d\\d) "
            "\\(GMT[^)]*\\) (\\d\\d:\\d\\d:\\d\\d\\.\\d{3})" );
    auto match = regexp.match( text );
    if ( !match.hasMatch() )
        match = saved_regexp.match( text );
    if ( !match.hasMatch() )
        return NO_TIME;

    const int year = match.captured( 1 ).toInt();
    const int month = match.captured( 2 ).toInt();
    const int day = match.captured( 3 ).toInt();
    const qint64 wall = match.capturedLength( 1 ) == 0 ?
        toWall( month, day, match.captured( 4 ) ) :
        toMs( QDate( year < 100 ? 2000 + year : year, month, day ), match.captured( 4 ) );
    return { wall >= 0, false, wall };
}
