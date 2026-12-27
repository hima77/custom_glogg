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


#include "logclock.h"

#include <algorithm>
#include <cmath>
#include <map>
#include <vector>

#include <QHash>

namespace {
    // An anchor on one side only is used up to this distance (s)
    const double MAX_DISTANCE = 60.0;
    // Tolerance when comparing the offsets given by two anchors (ms)
    const double SAME_OFFSET = 60.0;
    // The message is written just after its time was read (ms)
    const int SYNC_ERROR = 5;
    // Delay between the event in the kernel and in logcat (ms)
    const double MAX_DELAY = 40.0;

    const qint64 QUARTER = 15 * 60 * 1000;

    qint64 roundToQuarter( double ms )
    {
        return static_cast<qint64>( std::llround( ms / QUARTER ) ) * QUARTER;
    }
}

void LogClock::addKernelState( double kernel, const QString& state, bool exact )
{
    kernelStates_ << KernelState{ kernel, state, exact };
}

void LogClock::addWallState( qint64 wall, const QString& state )
{
    wallStates_ << WallState{ wall, state };
}

void LogClock::addUtc( double kernel, qint64 utc, int precision )
{
    utc_ << Utc{ kernel, utc, precision };
}

void LogClock::addSync( double kernel, qint64 wall )
{
    syncs_ << Sync{ kernel, wall };
}

void LogClock::setBoot( qint64 wall )
{
    boot_ = std::max( boot_, wall );
}

void LogClock::setLastWall( qint64 wall )
{
    lastWall_ = wall;
}

void LogClock::build( const std::atomic<bool>* interrupted )
{
    anchors_.clear();

    wallStates_.erase( std::remove_if( wallStates_.begin(), wallStates_.end(),
                [this]( const WallState& state ) { return state.wall <= boot_; } ),
            wallStates_.end() );

    std::sort( kernelStates_.begin(), kernelStates_.end(),
            []( const KernelState& a, const KernelState& b )
            { return a.kernel < b.kernel; } );
    std::sort( wallStates_.begin(), wallStates_.end(),
            []( const WallState& a, const WallState& b )
            { return a.wall < b.wall; } );
    std::sort( utc_.begin(), utc_.end(),
            []( const Utc& a, const Utc& b ) { return a.kernel < b.kernel; } );

    for ( const Sync& sync : syncs_ )
        addAnchor( { sync.kernel, sync.wall - sync.kernel * 1000, SYNC_ERROR,
                "!@Sync", true } );
    findUtcAnchors();
    findExactAnchors( interrupted );
    if ( interrupted && *interrupted )
        return;
    findApproximateAnchors();
    removeUselessAnchors();
    removeDelays();
}

void LogClock::addAnchor( const Anchor& anchor )
{
    auto position = std::lower_bound( anchors_.begin(), anchors_.end(), anchor,
            []( const Anchor& a, const Anchor& b ) { return a.kernel < b.kernel; } );
    anchors_.insert( position, anchor );
}

// The UTC times only miss the time zone
void LogClock::findUtcAnchors()
{
    if ( utc_.isEmpty() )
        return;

    // The best source is a USB event close to a UTC time: the difference
    // must be a multiple of 15 minutes.
    std::map<qint64, int> votes;
    for ( const Utc& utc : utc_ ) {
        if ( utc.precision > 100 )
            continue;
        for ( const Sync& sync : syncs_ ) {
            if ( std::abs( sync.kernel - utc.kernel ) > MAX_DISTANCE )
                continue;
            const double difference = ( sync.wall - sync.kernel * 1000 )
                - ( utc.utc - utc.kernel * 1000 );
            const qint64 zone = roundToQuarter( difference );
            if ( std::abs( difference - zone ) < 100
                    && std::abs( zone ) <= 14 * 4 * QUARTER )
                ++votes[zone];
        }
        for ( const KernelState& k : kernelStates_ ) {
            if ( !k.exact || std::abs( k.kernel - utc.kernel ) > MAX_DISTANCE )
                continue;
            for ( const WallState& w : wallStates_ ) {
                if ( w.state != k.state )
                    continue;
                const double difference = ( w.wall - k.kernel * 1000 )
                    - ( utc.utc - utc.kernel * 1000 );
                const qint64 zone = roundToQuarter( difference );
                if ( std::abs( difference - zone ) < 100
                        && std::abs( zone ) <= 14 * 4 * QUARTER )
                    ++votes[zone];
            }
        }
    }

    qint64 zone = 0;
    if ( !votes.empty() ) {
        zone = std::max_element( votes.begin(), votes.end(),
                []( const std::pair<const qint64, int>& a,
                    const std::pair<const qint64, int>& b )
                { return a.second < b.second; } )->first;
    }
    else if ( lastWall_ >= 0 ) {
        // The last UTC time and the last line of logcat are both close to the
        // time the log was captured.
        zone = roundToQuarter( lastWall_ - utc_.last().utc );
        if ( std::abs( zone ) > 14 * 4 * QUARTER )
            return;
    }
    else {
        return;
    }

    for ( const Utc& utc : utc_ )
        addAnchor( { utc.kernel, utc.utc + zone - utc.kernel * 1000,
                utc.precision, "UTC", false } );
}

// The same event is in both logs
void LogClock::findExactAnchors( const std::atomic<bool>* interrupted )
{
    QList<Anchor> found;

    // There can be thousands of events if the connection is not stable, and each one
    // is compared with all the others: prepare what is needed.
    QHash<QString, int> state_ids;
    std::vector<std::vector<double>> walls;     // for each state, sorted
    const auto id_of = [&]( const QString& state ) {
        auto id = state_ids.find( state );
        if ( id == state_ids.end() ) {
            id = state_ids.insert( state, state_ids.size() );
            walls.emplace_back();
        }
        return *id;
    };
    for ( const WallState& w : wallStates_ )
        walls[ id_of( w.state ) ].push_back( w.wall );

    struct Event { double kernel; int state; };
    std::vector<Event> events;                  // sorted
    for ( const KernelState& k : kernelStates_ )
        if ( k.exact )
            events.push_back( { k.kernel, id_of( k.state ) } );

    // Number of events around this one, in [first, last), which are also in logcat
    // with this offset
    std::vector<size_t> next( walls.size() );
    const auto count_matches = [&]( size_t first, size_t last, double offset ) {
        const size_t NOT_SET = static_cast<size_t>( -1 );
        std::fill( next.begin(), next.end(), NOT_SET );
        int count = 0;
        for ( size_t i = first; i < last; ++i ) {
            const auto& times = walls[ events[i].state ];
            // (both are sorted, so the position can only increase)
            size_t& position = next[ events[i].state ];
            const double time = events[i].kernel * 1000;
            if ( position == NOT_SET )
                position = std::upper_bound( times.begin(), times.end(),
                        time + offset - 2 * MAX_DELAY ) - times.begin();
            while ( position < times.size() && times[position] - time - offset <= -MAX_DELAY )
                ++position;
            if ( position < times.size() && times[position] - time - offset < MAX_DELAY )
                ++count;
        }
        return count;
    };
    size_t around_first = 0;
    size_t around_last = 0;

    for ( const KernelState& k : kernelStates_ ) {
        if ( !k.exact )
            continue;
        if ( interrupted && *interrupted )
            return;

        while ( k.kernel - events[around_first].kernel > MAX_DISTANCE )
            ++around_first;
        while ( around_last < events.size()
                && events[around_last].kernel - k.kernel <= MAX_DISTANCE )
            ++around_last;

        const Conversion expected = convert( k.kernel );
        double best_offset = 0;
        double best_score = -1;
        bool ambiguous = false;

        for ( const WallState& w : wallStates_ ) {
            if ( w.state != k.state )
                continue;
            const double offset = w.wall - k.kernel * 1000;

            double score = 0;
            if ( expected.valid ) {
                const double difference = std::abs( double( w.wall - expected.wall ) );
                if ( difference > expected.error + 200 )
                    continue;
                score = 1000 - difference / 10;
            }
            else {
                // Use the delays with the other events around
                score = count_matches( around_first, around_last, offset );
            }

            if ( score > best_score ) {
                best_score = score;
                best_offset = offset;
                ambiguous = false;
            }
            else if ( score == best_score ) {
                ambiguous = true;
            }
        }

        if ( best_score >= 0 && !ambiguous )
            found << Anchor{ k.kernel, best_offset, 20, "USB_STATE=" + k.state,
                false };
    }

    for ( const Anchor& anchor : found )
        addAnchor( anchor );
}

// We only have the summary of the kernel log. It covers the same connections as
// logcat, but some can be missing on both sides: match the connections starting
// from the last one, and only keep what is confirmed.
void LogClock::findApproximateAnchors()
{
    struct Connection { double time; double delay; bool exact; };

    // Delay between CONNECTED and CONFIGURED
    QList<Connection> kernel;
    double connected = -1;
    for ( const KernelState& k : kernelStates_ ) {
        if ( k.state == "CONNECTED" ) {
            connected = k.kernel * 1000;
        }
        else if ( k.state == "CONFIGURED" ) {
            const double time = k.kernel * 1000;
            if ( !kernel.isEmpty() && time - kernel.last().time < 50 ) {
                // Same event reported by both the summary and the full log
                kernel.last().exact |= k.exact;
                continue;
            }
            kernel << Connection{ time, connected < 0 ? -1 : time - connected, k.exact };
            connected = -1;
        }
    }

    QList<Connection> wall;
    connected = -1;
    for ( const WallState& w : wallStates_ ) {
        if ( w.state == "CONNECTED" ) {
            connected = w.wall;
        }
        else if ( w.state == "CONFIGURED" ) {
            wall << Connection{ double( w.wall ),
                connected < 0 ? -1 : w.wall - connected, true };
            connected = -1;
        }
    }

    const auto matches = [&]( const Connection& k, const Connection& w ) {
        if ( k.delay < 0 || w.delay < 0 || std::abs( k.delay - w.delay ) > MAX_DELAY )
            return false;
        const Conversion known = convert( k.time / 1000 );
        return !known.valid || std::abs( known.wall - w.time ) <= known.error + 200;
    };

    struct Pair { int kernel; double offset; bool confirmed; };
    QList<Pair> pairs;
    int j = wall.size() - 1;
    for ( int i = kernel.size() - 1; i >= 0 && j >= 0; --i ) {
        // Not suspended since the next connection: the offset is the same
        int same = -1;
        if ( !pairs.isEmpty() )
            for ( int k = j; k >= 0 && same < 0; --k )
                if ( std::abs( wall[k].time - kernel[i].time - pairs.last().offset )
                            <= SAME_OFFSET && matches( kernel[i], wall[k] ) )
                    same = k;
        if ( same >= 0 ) {
            pairs.last().confirmed = true;
            pairs << Pair{ i, wall[same].time - kernel[i].time, true };
            j = same - 1;
            continue;
        }

        // Otherwise the clocks say nothing, but it is safe if there is the same
        // number of connections on both sides. The offset can only increase.
        const double offset = wall[j].time - kernel[i].time;
        if ( !matches( kernel[i], wall[j] )
                || ( !pairs.isEmpty() && offset > pairs.last().offset + SAME_OFFSET ) )
            continue;
        pairs << Pair{ i, offset, i == j || convert( kernel[i].time / 1000 ).valid };
        --j;
    }

    QList<Anchor> found;
    for ( const Pair& pair : pairs ) {
        const double time = kernel[pair.kernel].time / 1000;
        if ( pair.confirmed && !convert( time ).valid )
            found << Anchor{ time, pair.offset, 30, "usblog SET_CON", false };
    }

    for ( const Anchor& anchor : found )
        addAnchor( anchor );
}

// If the device was not suspended between two !@Sync, nothing else is needed
void LogClock::removeUselessAnchors()
{
    QList<Anchor> kept;
    for ( int i = 0; i < anchors_.size(); ++i ) {
        int previous = i;
        while ( previous >= 0 && !anchors_[previous].sync )
            --previous;
        int next = i;
        while ( next < anchors_.size() && !anchors_[next].sync )
            ++next;
        if ( anchors_[i].sync || previous < 0 || next >= anchors_.size()
                || std::abs( anchors_[previous].offset - anchors_[next].offset )
                    > SAME_OFFSET )
            kept << anchors_[i];
    }
    anchors_ = kept;
}

// The events are received by logcat with a delay which is not constant, so the
// offsets are a bit too high. The lowest one is the closest to reality, and using
// it for the whole period between two suspends keeps the delays between the
// kernel messages.
void LogClock::removeDelays()
{
    int first = 0;
    while ( first < anchors_.size() ) {
        double lowest = anchors_[first].offset;
        int last = first;
        for ( int i = first; i < anchors_.size(); ++i ) {
            // (too inaccurate to be used)
            if ( anchors_[i].error > SAME_OFFSET )
                continue;
            if ( anchors_[first].error > SAME_OFFSET
                    || std::abs( anchors_[i].offset - lowest ) > SAME_OFFSET )
                break;
            lowest = std::min( lowest, anchors_[i].offset );
            last = i;
        }
        for ( int i = first; i <= last; ++i ) {
            if ( anchors_[i].error > SAME_OFFSET || anchors_[i].sync )
                continue;
            // The closest !@Sync of the period is even better
            int best = -1;
            for ( int j = first; j <= last; ++j )
                if ( anchors_[j].sync && ( best < 0
                        || std::abs( anchors_[j].kernel - anchors_[i].kernel )
                            < std::abs( anchors_[best].kernel - anchors_[i].kernel ) ) )
                    best = j;
            anchors_[i].offset = ( best >= 0 ) ? anchors_[best].offset : lowest;
        }
        first = last + 1;
    }
}

LogClock::Conversion LogClock::convert( double kernel ) const
{
    const Conversion invalid = { false, 0, 0 };

    const auto after = std::lower_bound( anchors_.begin(), anchors_.end(), kernel,
            []( const Anchor& a, double k ) { return a.kernel < k; } );
    const Anchor* next = ( after != anchors_.end() ) ? &*after : nullptr;
    const Anchor* previous = ( after != anchors_.begin() ) ? &*( after - 1 ) : nullptr;

    const Anchor* best = nullptr;
    int error = 0;

    if ( previous && next && std::abs( previous->offset - next->offset )
            <= std::max<double>( SAME_OFFSET, previous->error + next->error ) ) {
        // No suspend in between, so this is reliable whatever the distance
        best = ( previous->error <= next->error ) ? previous : next;
        error = std::max<int>( best->error,
                std::lround( std::abs( previous->offset - next->offset ) ) );
    }
    else {
        // Use the closest one, if it is close enough
        if ( previous )
            best = previous;
        if ( next && ( !best || next->kernel - kernel < kernel - best->kernel ) )
            best = next;
        if ( !best || std::abs( best->kernel - kernel ) > MAX_DISTANCE )
            return invalid;
        error = best->error;
    }

    return { true, static_cast<qint64>(
            std::llround( kernel * 1000 + best->offset ) ), error };
}
