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


#include "repetition.h"

#include <algorithm>

#include <QHash>
#include <QRegularExpression>
#include <QVector>

namespace {
    // Number of events in a cycle
    const int MAX_PERIOD = 40;
    const int MIN_COUNT = 3;
    // A single line has to be repeated more to be interesting
    const int MIN_COUNT_SINGLE = 5;
    // Lines repeated faster are a list, not something which happens again (ms)
    const double MIN_INTERVAL = 10;
    // Events more distant are not part of the same repetition (ms)
    const double MAX_GAP = 5 * 60 * 1000;
    const double MAX_CONNECTION_GAP = 60 * 1000;

    void computeIntervals( const UsbTimeline& timeline, Repetition* repetition )
    {
        const auto time = [&]( int cycle ) {
            return timeline.entries[ repetition->cycles[cycle].first() ].time();
        };

        const int nb = repetition->count() - 1;
        repetition->mean = ( time( nb ) - time( 0 ) ) / nb;
        repetition->min = repetition->max = time( 1 ) - time( 0 );
        for ( int i = 1; i <= nb; ++i ) {
            repetition->min = qMin( repetition->min, time( i ) - time( i - 1 ) );
            repetition->max = qMax( repetition->max, time( i ) - time( i - 1 ) );
        }
    }

    // Look for consecutive copies of the same sequence of symbols
    void findCycles( const UsbTimeline& timeline, const QString& lane,
            const QVector<int>& entries, const QVector<int>& symbols,
            QList<Repetition>* result )
    {
        struct Run { int start; int period; int count; };
        QList<Run> runs;

        const int size = symbols.size();
        for ( int period = 1; period <= qMin( MAX_PERIOD, size / MIN_COUNT ); ++period ) {
            int start = 0;
            for ( int i = 0; i + period <= size; ++i ) {
                if ( i + period < size && symbols[i] == symbols[i + period] )
                    continue;
                // symbols[start..i-1] are repeated
                const int count = ( i - start ) / period + 1;
                if ( count >= ( period == 1 ? MIN_COUNT_SINGLE : MIN_COUNT ) )
                    runs << Run{ start, period, count };
                start = i + 1;
            }
        }

        // The longest first, then the shortest cycle
        std::stable_sort( runs.begin(), runs.end(), []( const Run& a, const Run& b ) {
            return a.period * a.count > b.period * b.count; } );

        QVector<bool> used( size, false );
        for ( const Run& run : runs ) {
            const int end = run.start + run.period * run.count;
            if ( std::find( used.begin() + run.start, used.begin() + end, true )
                    != used.begin() + end )
                continue;

            Repetition repetition{ Repetition::Lines, lane, {}, 0, 0, 0 };
            for ( int i = run.start; i < end; i += run.period )
                repetition.cycles << entries.mid( i, run.period ).toList();
            std::fill( used.begin() + run.start, used.begin() + end, true );

            computeIntervals( timeline, &repetition );
            if ( repetition.mean >= MIN_INTERVAL )
                *result << repetition;
        }
    }

    // The lines are never exactly the same when a connection is lost and found
    // again, so only look at the state.
    void findConnections( const UsbTimeline& timeline, int first, int last,
            QList<Repetition>* result )
    {
        static const QRegularExpression framework( "USB UEVENT: .*\\bUSB_STATE=(\\w+)" );
        static const QRegularExpression kernel( "sent uevent USB_STATE=(\\w+)" );

        for ( const QRegularExpression& regexp : { framework, kernel } ) {
            QList<Repetition> found;
            Repetition current{ Repetition::Connection, QString(), {}, 0, 0, 0 };
            const auto finish = [&]() {
                if ( current.count() >= MIN_COUNT ) {
                    computeIntervals( timeline, &current );
                    found << current;
                }
                current.cycles.clear();
            };

            for ( int i = first; i <= last; ++i ) {
                const UsbLogEntry& entry = timeline.entries[i];
                const auto match = regexp.match( entry.text );
                if ( !match.hasMatch() )
                    continue;
                if ( !current.cycles.isEmpty() ) {
                    const UsbLogEntry& previous =
                        timeline.entries[ current.cycles.last().last() ];
                    if ( previous.clockGroup() != entry.clockGroup()
                            || entry.time() - previous.time() > MAX_CONNECTION_GAP )
                        finish();
                }
                if ( match.captured( 1 ) == "DISCONNECTED" )
                    current.cycles << QList<int>{ i };
                else if ( !current.cycles.isEmpty() )
                    current.cycles.last() << i;
            }
            finish();

            // The kernel log would give the same ones
            if ( !found.isEmpty() ) {
                *result << found;
                return;
            }
        }
    }
}

QString repetitionPattern( const UsbLogEntry& entry )
{
    static const QRegularExpression number(
            "0x[0-9a-fA-F]+|\\b(?=[a-fA-F]*\\d)[0-9a-fA-F]{6,}\\b|\\d+" );
    return ( entry.message.isEmpty() ? entry.text : entry.message )
        .simplified().replace( number, "#" );
}

QList<Repetition> findRepetitions( const UsbTimeline& timeline, int first, int last )
{
    QList<Repetition> result;
    findConnections( timeline, first, last, &result );

    // The modules run at the same time, so look at them separately
    struct Sequence { QVector<int> entries; QVector<int> symbols; };
    QHash<QString, Sequence> sequences;
    QHash<QString, int> symbols;

    const auto finish = [&]( const QString& lane ) {
        Sequence& sequence = sequences[lane];
        findCycles( timeline, lane, sequence.entries, sequence.symbols, &result );
        sequence = Sequence();
    };

    for ( int i = first; i <= last; ++i ) {
        const UsbLogEntry& entry = timeline.entries[i];
        const Sequence& sequence = sequences[entry.lane];
        if ( !sequence.entries.isEmpty() ) {
            const UsbLogEntry& previous = timeline.entries[ sequence.entries.last() ];
            if ( previous.clockGroup() != entry.clockGroup()
                    || entry.time() - previous.time() > MAX_GAP )
                finish( entry.lane );
        }

        const QString pattern = repetitionPattern( entry );
        if ( !symbols.contains( pattern ) )
            symbols.insert( pattern, symbols.size() );
        sequences[entry.lane].entries << i;
        sequences[entry.lane].symbols << symbols.value( pattern );
    }
    for ( const QString& lane : sequences.keys() )
        finish( lane );

    std::sort( result.begin(), result.end(), []( const Repetition& a, const Repetition& b ) {
        return a.first() != b.first() ? a.first() < b.first() : a.kind > b.kind; } );
    return result;
}
