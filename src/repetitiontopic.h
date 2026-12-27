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

#ifndef REPETITIONTOPIC_H
#define REPETITIONTOPIC_H

#include <QByteArray>
#include <QList>
#include <QString>

// Which lines of the log are used to look for the repetitions
struct RepetitionTopic {
    enum Kind {
        Usb,        // lines and modules known by UsbLogParser
        Custom,     // lines matching the pattern
        All
    };

    Kind kind;
    QString name;       // displayed in the list
    QString pattern;    // regular expression, only for Custom
    QString error;      // why the pattern is not valid, if so
};

// The custom topics are read from a text file next to the executable.
// There is one topic per line: name|regular expression
namespace RepetitionTopics {

QString fileName();

// All the topics, with those of the file (or the default ones if there is none)
QList<RepetitionTopic> load();

// Add the topics which do not need the file: USB and Vibrator first, All at the end.
// A custom topic named Vibrator replaces the built-in one.
QList<RepetitionTopic> addBuiltIn( const QList<RepetitionTopic>& custom );

// Parse the content of the file. Lines without a separator are ignored.
QList<RepetitionTopic> parse( const QByteArray& content );

}

#endif
