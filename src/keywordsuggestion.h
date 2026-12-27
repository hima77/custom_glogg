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

#ifndef KEYWORDSUGGESTION_H
#define KEYWORDSUGGESTION_H

#include <QList>
#include <QString>

#include "keywordlist.h"

// Keywords suggested by an AI to look for a scenario in a log: prompt, and validation
// of the answer.
namespace KeywordSuggestion {

const int MAX_KEYWORDS = 15;

// The part of the log to use, if any, must be added to it. If it is not null,
// previous_error is what was wrong in the previous answer.
QString prompt( const QString& scenario, bool with_log,
        const QString& previous_error = QString() );

// Return false and set the error if the answer cannot be used. Their comment starts
// with [AI]. rejected is the number of keywords ignored because they are not valid.
bool parse( const QString& answer, QList<Keyword>* keywords, int* rejected, QString* error );

}

#endif
