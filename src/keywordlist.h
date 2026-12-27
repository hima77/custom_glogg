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


#ifndef KEYWORDLIST_H
#define KEYWORDLIST_H

#include <QByteArray>
#include <QColor>
#include <QList>
#include <QString>
#include <QStringList>

// A line of a keyword file
struct Keyword {
    QString comment;
    QString pattern;    // regular expression
    QColor color;       // chosen by the user, invalid if there is none
    // Line which is not a keyword (no separator, or nothing after it). It is not
    // displayed but it is kept in the file. The other fields are empty.
    QString otherLine;
};

struct KeywordFile {
    QList<Keyword> keywords;
    // Format of the file, to save it the way it was
    QByteArray codec = "UTF-8";
    bool hasBom = false;
    bool hasCrLf = false;
};

// The keywords are in a text file, one per line: comment<>keyword
// or, with a color: comment<>keyword<>#rrggbb
// Everything else after the first separator, including spaces and other
// separators, is the keyword.
namespace KeywordList {

// Both UTF-8 (with or without BOM) and CP949 are supported. Return false and set
// the error if the content is not a list of keywords.
bool parse( const QByteArray& content, KeywordFile* file, QString* error );
// UTF-8 is used if the codec of the file cannot encode the keywords
QByteArray serialize( const KeywordFile& file );

// If the pattern ends with a color, as in the file, remove it and return it
QColor takeColor( QString* pattern );

// Why the keyword cannot be written in a file, empty if it can
QString formatError( const QString& comment, const QString& pattern );
// Why the regular expression is not valid, empty if it is
QString patternError( const QString& pattern );

// Regular expression matching any of the valid patterns
QString searchPattern( const QStringList& patterns );

}

#endif
