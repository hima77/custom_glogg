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


#include "keywordhighlighter.h"

#include "data/abstractlogdata.h"

void KeywordHighlighter::setKeywords( const QList<SearchedKeyword>& keywords,
        QRegularExpression::PatternOptions options )
{
    keywords_.clear();
    for ( const SearchedKeyword& keyword : keywords )
        keywords_ << Keyword{ QRegularExpression( keyword.pattern, options ),
            keyword.color };
}

bool KeywordHighlighter::setColor( const QString& pattern, const QColor& color )
{
    bool found = false;
    for ( Keyword& keyword : keywords_ ) {
        if ( keyword.regexp.pattern() == pattern ) {
            keyword.color = color;
            found = true;
        }
    }
    return found;
}

QColor KeywordHighlighter::textColor( const QColor& background )
{
    return qGray( background.rgb() ) >= 128 ? Qt::black : Qt::white;
}

KeywordHighlighter::Match KeywordHighlighter::match( const QString& line ) const
{
    Match result;
    QVector<QColor> colors;     // for each character of the line

    for ( const Keyword& keyword : keywords_ ) {
        auto matches = keyword.regexp.globalMatch( line );
        while ( matches.hasNext() ) {
            const auto match = matches.next();
            if ( !result.color.isValid() )
                result.color = keyword.color;
            // (a match can be empty)
            if ( match.capturedLength() > 0 && colors.isEmpty() )
                colors.resize( line.length() );
            for ( int i = match.capturedStart(); i < match.capturedEnd(); ++i )
                if ( !colors[i].isValid() )
                    colors[i] = keyword.color;
        }
    }

    // Same expansion as AbstractLogData::untabify()
    for ( int i = 0; i < colors.size(); ++i ) {
        const int width = ( line[i] == '\t' ) ? AbstractLogData::tabStop
            - result.columns.size() % AbstractLogData::tabStop : 1;
        result.columns.insert( result.columns.size(), width, colors[i] );
    }

    return result;
}
