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


#ifndef TIMEDIFF_H
#define TIMEDIFF_H

#include <QList>
#include <QString>

#include "lineclock.h"

// Time between some lines
class TimeDiff
{
  public:
    struct Duration {
        qint64 us;
        // Both times are from the kernel, so the microseconds are known
        bool precise;
        // Between a converted time and another one
        bool approximate;

        // e.g. 1 h 2 min 3.456 s
        QString toString() const;
    };
    struct Row {
        int index;              // in the list passed
        LineTime time;
        Duration fromPrevious;
        Duration fromFirst;
    };

    explicit TimeDiff( const QList<LineTime>& times );

    // The lines whose time is known, sorted by time
    const QList<Row>& rows() const { return rows_; }
    // Number of lines left out
    int nbUnknown() const { return nbUnknown_; }
    // The times of the kernel are used, as they cannot be converted. They do not
    // include the time when the device was suspended.
    bool isKernelClock() const { return kernelClock_; }

  private:
    Duration duration( const LineTime& from, const LineTime& to ) const;

    QList<Row> rows_;
    int nbUnknown_ = 0;
    bool kernelClock_ = false;
};

#endif
