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


#ifndef ANALYSISREPORT_H
#define ANALYSISREPORT_H

#include <QString>

#include "usbanalysis.h"

// All what is needed to display an analysis
struct AnalysisReport {
    QString name;           // short name of the scenario
    QString scenario;       // empty if it was traced back from the log
    QString logFile;
    QString input;          // part of the log used, empty for all of it
    QString tool;           // AI tool and model
    UsbTimeline timeline;
    UsbAnalysis::Occurrence occurrence;
    UsbAnalysis::Result result;

    // If links is set, the line numbers are links to line:<number from 0>
    QString toHtml( bool links ) const;
    QString toMarkdown() const;

    // Write all the files in a new private directory under the temporary
    // directory. Returns its path, or an empty string and sets the error.
    QString save( QString* error ) const;

  private:
    QString clockDescription() const;
    QString otherFiles() const;
    QString scenarioText() const;
    QString duration( const UsbAnalysis::Interval& interval ) const;
};

// Repetitions of a whole log, without AI
struct RepetitionReport {
    UsbTimeline timeline;
    // Most recent first
    QList<Repetition> repetitions;

    QString toHtml( bool links ) const;
    QString save( QString* error ) const;
};

// Text for a duration in ms, with a suitable unit
QString durationText( double ms );

#endif
