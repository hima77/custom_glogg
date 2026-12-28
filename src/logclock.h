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


#ifndef LOGCLOCK_H
#define LOGCLOCK_H

#include <atomic>
#include <vector>

#include <QList>
#include <QString>

// Converts the times of the kernel log to the clock used by logcat.
//
// The clock of the kernel log is stopped when the device is suspended, so the
// difference between the clocks increases during the life of the device: it is
// not possible to use a single one for a whole log. We look for "anchors",
// events for which both times are known, and only convert the times for which
// an anchor is relevant.
//
// Wall clock times are in ms since the epoch, as if the local time was UTC.
class LogClock
{
  public:
    struct Anchor {
        double kernel;      // s
        double offset;      // wall clock - kernel, in ms
        int error;          // ms
        QString source;     // what has been used
        bool sync;          // from addSync()
    };

    struct Conversion {
        bool valid;
        qint64 wall;
        int error;          // ms
        int anchor;         // the one used, in anchors()
    };

    // When a time cannot be converted, it is still between these ones
    struct Range {
        bool valid;
        qint64 from;
        qint64 to;
    };

    // A change of the USB state seen in the kernel log. If exact is false, it
    // is only an event known to be shortly followed by this change.
    void addKernelState( double kernel, const QString& state, bool exact );
    // The same change seen in logcat
    void addWallState( qint64 wall, const QString& state );
    // Kernel message giving the wall clock time (!@Sync of the watchdog). This is the
    // best source: the others are only used where there is none.
    void addSync( double kernel, qint64 wall );
    // The device has booted after this time: the previous states are useless
    void setBoot( qint64 wall );
    // Kernel message giving the UTC time
    void addUtc( double kernel, qint64 utc, int precision );
    // Wall clock time when the kernel was started, only known with this precision (ms):
    // it is not enough to convert a time, but it limits what is possible.
    void setKernelStart( qint64 wall, int precision );
    // Difference between the local time and UTC (ms): of the device, then the one to
    // use if nothing tells it
    void setZone( qint64 zone );
    void setDefaultZone( qint64 zone );
    // To be called for all the lines of a kernel log, in order. The clock is only
    // stopped where the log says so, as long as there is no hole in it.
    void addLine( double kernel );
    // The previous line is about a suspend, which could have been aborted
    void addSuspend( double kernel );
    // The previous line gives how long the clock has been stopped (ms)
    void addStop( double kernel, double duration );

    // Time of the last logcat line, used to guess the time zone
    void setLastWall( qint64 wall );

    // Look for the anchors, to be called once all data are added. The result must not
    // be used if it has been interrupted.
    void build( const std::atomic<bool>* interrupted = nullptr );

    Conversion convert( double kernel ) const;
    Range range( double kernel ) const;
    // -1 if it is not known
    qint64 kernelStart() const { return start_; }
    // The zone found by build(), only if it was needed
    bool hasZone() const { return hasZone_; }
    qint64 zone() const { return zone_; }

    const QList<Anchor>& anchors() const { return anchors_; }

  private:
    struct KernelState { double kernel; QString state; bool exact; };
    struct WallState { qint64 wall; QString state; };
    struct Sync { double kernel; qint64 wall; };
    struct Utc { double kernel; qint64 utc; int precision; };

    // Part of the kernel log without any hole
    struct Run {
        struct Stop { double kernel; double total; };   // total since the start, ms

        double first;
        double last;
        QList<Stop> stops;
        QList<double> suspends;

        bool contains( double kernel ) const { return first <= kernel && kernel <= last; }
        // Time during which the clock was stopped between these times (ms). Returns
        // false if this is not known.
        bool stopped( double from, double to, double* duration ) const;
    };

    // Closest !@Sync from which the time can be obtained, or an invalid conversion
    Conversion convertWithSync( double kernel ) const;
    void prepareRuns();
    // Difference with the wall clock at this time according to an anchor. Returns false
    // if the kernel log does not tell what happened in between.
    bool offsetFrom( const Anchor& anchor, double kernel, double* offset ) const;
    const Run* findRun( double kernel, double other ) const;
    void addAnchor( const Anchor& anchor );
    void findUtcAnchors();
    void removeUselessAnchors();
    void findExactAnchors( const std::atomic<bool>* interrupted );
    void findApproximateAnchors();
    void removeDelays();

    QList<KernelState> kernelStates_;
    QList<WallState> wallStates_;
    QList<Utc> utc_;
    QList<Sync> syncs_;
    qint64 lastWall_ = -1;
    qint64 boot_ = -1;
    qint64 start_ = -1;
    int startPrecision_ = 0;
    bool hasZone_ = false;
    qint64 zone_ = 0;
    bool hasDefaultZone_ = false;
    qint64 defaultZone_ = 0;
    // Sorted by first time after build()
    QList<Run> runs_;

    // Sorted by kernel time
    QList<Anchor> anchors_;
    // Those from !@Sync, in anchors_
    std::vector<int> syncAnchors_;
};

#endif
