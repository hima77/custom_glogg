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


#ifndef LOGSECTION_H
#define LOGSECTION_H

#include <QColor>
#include <QList>
#include <QString>

#include "lineclock.h"

// Line of another file, displayed with the ones of the log
struct OtherFileLine {
    QString file;                   // only its name
    qint64 line;                    // from 0
    QString text;
    LineTime time;
};

// Something repeated in the log, to display its lines in the filtered view
struct LogSection {
    QString name;                   // e.g. R3
    // Lines of the log (from 0) for each time. A cycle can be empty, if its lines are
    // in another file or if the user did not choose it.
    QList<QList<qint64>> cycles;
    // Same for the lines in another file, with the same size
    QList<QList<OtherFileLine>> others;

    int nbLines() const
    {
        int nb = 0;
        for ( const QList<qint64>& cycle : cycles )
            nb += cycle.size();
        for ( const QList<OtherFileLine>& cycle : others )
            nb += cycle.size();
        return nb;
    }
};

// How a line of a section is displayed
struct SectionLine {
    QString label;                  // e.g. R3 2/6, empty if there is no section
    QColor color;
    QString file;                   // empty if it is the log itself
};

#endif
