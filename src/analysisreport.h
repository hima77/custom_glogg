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

#include <memory>

#include <QString>

#include "repetitiontopic.h"
#include "logsection.h"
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

// An analysis which is finished
struct SavedAnalysis {
    std::shared_ptr<const AnalysisReport> report;
    QString directory;      // empty if it could not be saved
};

// Repetitions of a log, without AI
struct RepetitionReport {
    // More of them are useless, and slow to display
    static const int MAX_REPETITIONS = 200;

    // Look for the repetitions in the timeline
    void find( const UsbTimeline& log );

    RepetitionTopic topic = { RepetitionTopic::Usb, "USB", QString(), QString() };
    QString input;          // part of the log used, empty for all of it
    UsbTimeline timeline;
    // Number of repetitions left out, as there were too many
    int nbOmitted = 0;
    // Most recent first
    QList<Repetition> repetitions;
    // Suggested to the user, see findGroups()
    QList<RepetitionGroup> groups;

    // All what is in the report, in the same order: the groups, then the repetitions
    struct Item {
        QString title;              // modules
        QStringList patterns;       // lines of a cycle
        int count;
        QString period;             // of all of it
        LogSection section;
        QStringList otherFiles;     // files containing some of the lines
        // For each time, its period and its first line
        QStringList cyclePeriods;
        QStringList cycleTexts;
    };
    QList<Item> items() const;

    QString title() const;

    QString toHtml( bool links ) const;
    QString toMarkdown() const;
    QString save( QString* error ) const;
};

// Common to the reports: style sheet, and start of a table with its first row
QString reportStyle();
QString reportTable();

// Write files in a new private directory. Returns its path, or an empty string and sets
// the error.
struct OutputFile { QString name; QByteArray content; };
QString saveReportFiles( const QString& name, const QList<OutputFile>& files, QString* error );

// Text for a duration in ms, with a suitable unit
QString durationText( double ms );

#endif
