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


#ifndef REPETITION_H
#define REPETITION_H

#include <QList>
#include <QString>

#include "usblogextractor.h"

// Part of the log where the same sequence of events happens several times in a row
struct Repetition {
    enum Kind {
        Lines,          // the same lines of a module, except for the numbers
        Connection      // the USB connection is lost again and again
    };

    Kind kind;
    QString lane;       // empty for Connection
    // Entries of the timeline for each cycle, never empty
    QList<QList<int>> cycles;
    // Delay between the beginning of the cycles, in ms
    double mean;
    double min;
    double max;

    int count() const { return cycles.size(); }
    int first() const { return cycles.first().first(); }
    int last() const { return cycles.last().last(); }
};

// Look for the repetitions between two entries of the timeline (inclusive),
// sorted by time. This does not use the AI.
QList<Repetition> findRepetitions( const UsbTimeline& timeline, int first, int last );

// Text without what changes at each repetition: numbers and addresses
QString repetitionPattern( const UsbLogEntry& entry );

#endif
