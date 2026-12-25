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


#ifndef USBANALYSIS_H
#define USBANALYSIS_H

#include <QList>
#include <QString>
#include <QStringList>

#include "repetition.h"
#include "usblogextractor.h"

// Analysis of a scenario by an AI: prompts, and validation of the answers.
//
// The AI only refers to the lines of the log by number (position in the timeline), so that what we show to
// the user always comes from the file and not from the AI.
namespace UsbAnalysis {

// Part of the timeline (indexes of entries, inclusive) where the scenario happens
struct Occurrence {
    int first;
    int last;
    QString title;
    QString summary;
};

struct Step {
    QList<int> entries;     // never empty
    QString lane;
    // Same lane if this is not a message between modules
    QString from;
    QString to;
    QString function;       // only if it is in the log
    QString event;
    QString label;
    // Index in Result::repetitions, -1 if this only happens once
    int repetition = -1;
};

struct Interval {
    int from;
    int to;
    QString label;
};

// What the user was probably doing, deduced from the log
struct ExpectedScenario {
    QString title;
    QString confidence;     // to display
    QString reason;
    QList<int> entries;     // evidence, never empty
};

struct Result {
    QString summary;
    // Lanes to display, in order
    QStringList lanes;
    QList<Step> steps;
    QList<Interval> intervals;
    // Only if there was no scenario, the most likely first
    QList<ExpectedScenario> expected;
    QStringList unconfirmed;
    // Layers with lines in the log, but without any step
    QStringList missingLayers;
    // Found by findRepetitions(), with what the AI thinks of each of them
    QList<Repetition> repetitions;
    QStringList repetitionComments;
    // Steps or intervals ignored because they are not backed by the log
    int rejected = 0;
};

// Maximum size of the log given to the AI, in characters
const int MAX_LOG_LENGTH = 300000;

// If not null, omitted is set to the number of lines that had to be left out.
// If the scenario is empty, the sequence is traced back from the log: the AI looks
// for all the sequences, and then guesses the scenario.
//
// The repetitions are the ones of the part of the log concerned.
QString occurrencesPrompt( const QString& scenario, const UsbTimeline& timeline,
        const QList<Repetition>& repetitions, int* omitted = nullptr );
// The sequences are all those found in the log, given as context to trace back.
QString analysisPrompt( const QString& scenario, const UsbTimeline& timeline,
        const Occurrence& occurrence, const QList<Repetition>& repetitions,
        int* omitted = nullptr, const QList<Occurrence>& sequences = {} );

// Return false and set the error if the answer cannot be used. If trace_back is
// set, there must be an expected scenario.
// Main layers (driver, HAL, framework) without any line in this part of the log
QStringList layersWithoutLog( const UsbTimeline& timeline,
        const Occurrence& occurrence );

bool parseOccurrences( const QString& answer, const UsbTimeline& timeline,
        QList<Occurrence>* occurrences, QString* error );
bool parseResult( const QString& answer, const UsbTimeline& timeline,
        const Occurrence& occurrence, const QList<Repetition>& repetitions,
        bool trace_back, Result* result, QString* error );

}

#endif
