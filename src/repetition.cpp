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
#include <numeric>

#include <QHash>
#include <QRegularExpression>
#include <QSet>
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

    // To group the repetitions of several modules
    // Part of the cycles which must match
    const double MIN_MATCHING = 0.8;
    // Shorter cycles are too close to know which ones are related (ms)
    const double MIN_GROUP_PERIOD = 100;
    // Delay between two modules, and how much it can change (ms)
    const double MAX_MODULE_DELAY = 5000;
    const double MAX_DELAY_CHANGE = 1000;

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

    // For each cycle of a, the one of b which happens with it, or -1. Empty if these
    // repetitions are not related.
    QVector<int> matchCycles( const UsbTimeline& timeline, const Repetition& a,
            const Repetition& b )
    {
        const double needed = MIN_MATCHING * qMax( a.count(), b.count() );
        const auto start = [&timeline]( const Repetition& r, int cycle ) -> const UsbLogEntry& {
            return timeline.entries[ r.cycles[cycle].first() ]; };
        if ( qMin( a.count(), b.count() ) < needed
                || start( a, 0 ).clockGroup() != start( b, 0 ).clockGroup() )
            return {};

        // The closest cycle
        QVector<int> matches( a.count() );
        QVector<double> delays( a.count() );
        int j = 0;
        for ( int i = 0; i < a.count(); ++i ) {
            const double time = start( a, i ).time();
            while ( j + 1 < b.count() && qAbs( start( b, j + 1 ).time() - time )
                    <= qAbs( start( b, j ).time() - time ) )
                ++j;
            matches[i] = j;
            delays[i] = start( b, j ).time() - time;
        }

        QVector<double> sorted = delays;
        std::sort( sorted.begin(), sorted.end() );
        const double usual = sorted[ sorted.size() / 2 ];
        const double change = qMin( 0.2 * a.mean, MAX_DELAY_CHANGE );
        int nb = 0;
        int previous = -1;
        for ( int i = 0; i < a.count(); ++i ) {
            if ( qAbs( delays[i] - usual ) > change || matches[i] == previous ) {
                matches[i] = -1;
                continue;
            }
            previous = matches[i];
            ++nb;
        }
        return ( qAbs( usual ) <= MAX_MODULE_DELAY && nb >= needed ) ? matches : QVector<int>();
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

QList<Repetition> findRepetitions( const UsbTimeline& timeline, int first, int last,
        bool usb )
{
    QList<Repetition> result;
    if ( usb )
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

int keepLargest( QList<Repetition>* repetitions, int max_number )
{
    const int nb_removed = repetitions->size() - max_number;
    if ( nb_removed <= 0 )
        return 0;

    const auto nb_lines = [repetitions]( int i ) {
        const Repetition& r = repetitions->at( i );
        return r.count() * r.cycles.first().size(); };
    QVector<int> order( repetitions->size() );
    std::iota( order.begin(), order.end(), 0 );
    std::stable_sort( order.begin(), order.end(),
            [&]( int a, int b ) { return nb_lines( a ) > nb_lines( b ); } );
    order.resize( max_number );
    std::sort( order.begin(), order.end() );

    QList<Repetition> kept;
    for ( int index : order )
        kept << repetitions->at( index );
    *repetitions = kept;
    return nb_removed;
}

QList<RepetitionGroup> findGroups( const UsbTimeline& timeline,
        const QList<Repetition>& repetitions )
{
    QList<RepetitionGroup> groups;
    QVector<bool> used( repetitions.size(), false );

    for ( int leader = 0; leader < repetitions.size(); ++leader ) {
        const Repetition& main = repetitions[leader];
        if ( used[leader] || main.mean < MIN_GROUP_PERIOD )
            continue;

        RepetitionGroup group;
        group.members << leader;
        // An empty cycle is not complete, so it is ignored
        QList<QList<int>> cycles = main.cycles;
        for ( int i = leader + 1; i < repetitions.size(); ++i ) {
            if ( used[i] )
                continue;
            const QVector<int> matches = matchCycles( timeline, main, repetitions[i] );
            if ( matches.isEmpty() )
                continue;

            QList<QList<int>> merged;
            int nb = 0;
            for ( int cycle = 0; cycle < cycles.size(); ++cycle ) {
                merged << QList<int>();
                if ( cycles[cycle].isEmpty() || matches[cycle] < 0 )
                    continue;
                merged.last() = cycles[cycle] + repetitions[i].cycles[ matches[cycle] ];
                ++nb;
            }
            if ( nb < MIN_COUNT || nb < MIN_MATCHING * main.count() )
                continue;
            cycles = merged;
            group.members << i;
        }

        // The same line can be in several repetitions (e.g. the USB state)
        QSet<QString> lanes;
        Repetition all{ Repetition::Modules, QString(), {}, 0, 0, 0 };
        for ( QList<int>& cycle : cycles ) {
            if ( cycle.isEmpty() )
                continue;
            std::sort( cycle.begin(), cycle.end() );
            cycle.erase( std::unique( cycle.begin(), cycle.end() ), cycle.end() );
            for ( int index : cycle )
                lanes << timeline.entries[index].lane;
            all.cycles << cycle;
        }
        if ( group.members.size() < 2 || lanes.size() < 2 )
            continue;

        computeIntervals( timeline, &all );
        group.repetition = all;
        for ( int member : group.members )
            used[member] = true;
        groups << group;
    }

    return groups;
}
