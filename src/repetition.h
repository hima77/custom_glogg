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
        Connection,     // the USB connection is lost again and again
        Modules         // repetitions of several modules, happening together
    };

    Kind kind;
    QString lane;       // only for Lines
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
// If usb is not set, the USB connections are not looked for.
QList<Repetition> findRepetitions( const UsbTimeline& timeline, int first, int last,
        bool usb = true );

// Only keep the repetitions with the most lines, in the same order. Return how many of
// them have been removed.
int keepLargest( QList<Repetition>* repetitions, int max_number );

// Repetitions of different modules which are probably the same thing
struct RepetitionGroup {
    Repetition repetition;      // of kind Modules, with the lines of all the modules
    QList<int> members;         // indexes in the list of repetitions
};

// Look for the repetitions which happen together: as many times, and always with about
// the same delay between them. This is only a guess. In the order of the list.
QList<RepetitionGroup> findGroups( const UsbTimeline& timeline,
        const QList<Repetition>& repetitions );

// Text without what changes at each repetition: numbers and addresses
QString repetitionPattern( const UsbLogEntry& entry );

#endif
