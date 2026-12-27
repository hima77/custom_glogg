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


#ifndef LINECLOCK_H
#define LINECLOCK_H

#include <QDate>
#include <QList>
#include <QString>

#include "logclock.h"

// Time of a line of a log
struct LineTime {
    bool valid;
    // From the kernel clock, so not as accurate
    bool converted;
    qint64 wall;        // ms, see LogClock

    // Time written in a line of the kernel (s), even if it cannot be converted,
    // or -1. It can only be compared with the ones of the same boot.
    double kernel = -1;
    bool previousBoot = false;

    // e.g. 12-26 00:16:09.438, empty if it is not valid
    QString toString() const;
};

// Gives the wall clock time of any line of a log: the one written in the line, or
// the conversion of the time of the kernel.
class LineClock
{
  public:
    // Clock used by the kernel lines
    enum Kernel { Unknown, Current, Previous };

    // Date the log was captured: logcat does not write the year
    void setCaptureDate( const QDate& date ) { capture_ = date; }
    // ms since the epoch, as if the local time was UTC. The time is HH:mm:ss.zzz.
    qint64 toWall( int month, int day, const QString& time ) const;

    // The lines starting from this one use this clock. To be called in order.
    void addSection( qint64 first_line, Kernel kernel );
    // Set the clocks, once built. The kernel lines have no time before that.
    void setKernelClocks( const LogClock& current, const LogClock& previous );
    bool hasKernelClocks() const { return hasKernelClocks_; }

    // Whether the line starts with a time of the kernel
    static bool isKernelLine( const QString& text );
    LineTime time( qint64 line, const QString& text ) const;

  private:
    struct Section { qint64 first; Kernel kernel; };

    QDate capture_ = QDate::currentDate();
    QList<Section> sections_;
    bool hasKernelClocks_ = false;
    LogClock current_;
    LogClock previous_;
};

#endif
