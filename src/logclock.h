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
    // Time of the last logcat line, used to guess the time zone
    void setLastWall( qint64 wall );

    // Look for the anchors, to be called once all data are added. The result must not
    // be used if it has been interrupted.
    void build( const std::atomic<bool>* interrupted = nullptr );

    Conversion convert( double kernel ) const;

    const QList<Anchor>& anchors() const { return anchors_; }

  private:
    struct KernelState { double kernel; QString state; bool exact; };
    struct WallState { qint64 wall; QString state; };
    struct Sync { double kernel; qint64 wall; };
    struct Utc { double kernel; qint64 utc; int precision; };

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

    // Sorted by kernel time
    QList<Anchor> anchors_;
};

#endif
