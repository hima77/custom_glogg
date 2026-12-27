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


#ifndef KEYWORDHIGHLIGHTER_H
#define KEYWORDHIGHLIGHTER_H

#include <QColor>
#include <QList>
#include <QRegularExpression>
#include <QString>
#include <QVector>

// A keyword searched, and the color to recognise it in the results
struct SearchedKeyword {
    QString pattern;
    QColor color;
};

// Finds which part of a line matches which keyword.
class KeywordHighlighter
{
  public:
    // The options are the ones of the search
    void setKeywords( const QList<SearchedKeyword>& keywords,
            QRegularExpression::PatternOptions options );
    // Change the color of a keyword, return false if it is not one of ours
    bool setColor( const QString& pattern, const QColor& color );
    bool isActive() const { return !keywords_.isEmpty(); }

    struct Match {
        // For each column of the line once its tabs are expanded, the color of the
        // keyword, invalid if there is none. If several keywords match, the first
        // one of the list wins. Empty if there is nothing to highlight.
        QVector<QColor> columns;
        // Color of the first keyword matching the line, invalid if there is none
        QColor color;
    };
    // The line is the one of the file, with its tabs.
    Match match( const QString& line ) const;

    // Black or white, whichever is readable on this color
    static QColor textColor( const QColor& background );

  private:
    struct Keyword {
        QRegularExpression regexp;
        QColor color;
    };
    QList<Keyword> keywords_;
};

#endif
