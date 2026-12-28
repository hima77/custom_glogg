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

#include "keywordsuggestion.h"

#include <QJsonArray>
#include <QJsonObject>
#include <QRegularExpression>
#include <QSet>

#include "aicli.h"

namespace KeywordSuggestion {

namespace {
const char* const PREFIX = "[AI] ";
const int MAX_COMMENT_LENGTH = 100;
const int MAX_PATTERN_LENGTH = 500;

bool isUsable( const QString& pattern )
{
    // (a color at the end would not be part of the keyword in the file)
    QString text = pattern;
    if ( pattern.length() > MAX_PATTERN_LENGTH || KeywordList::takeColor( &text ).isValid()
            || !KeywordList::formatError( QString(), pattern ).isEmpty()
            || !KeywordList::patternError( pattern ).isEmpty() )
        return false;

    // It would match all the lines
    return !QRegularExpression( pattern ).match( QString() ).hasMatch();
}
}

QString prompt( const QString& event, bool with_log, const QString& previous_error )
{
    return QString(
        "You are an expert of the logs of Android devices (logcat, kernel log, dumpState). "
        "The user wants to know when, and how many times, an event happened. The log "
        "viewer displays the lines matching any of the keywords the user has checked.\n\n"
        "Event:\n<event>\n%1\n</event>\n\n"
        "Task: suggest the keywords (regular expressions) which find the lines written at "
        "the very moment this event happens.\n"
        "Rules:\n"
        "- 1 to %2 keywords, the most reliable first. A few exact ones are better than many.\n"
        "- A line found must mean that the event has just happened. Ideally each "
        "occurrence of the event gives a single line for each keyword.\n"
        "- The same event can be logged by several layers (driver, HAL, framework, "
        "application): one keyword for each of them, with the value which means this event "
        "(e.g. USB_STATE=DISCONNECTED, not USB_STATE=).\n"
        "- Do not include what comes before (cause, request, preparation) or after "
        "(consequences), the opposite event, nor the lines written periodically or which "
        "only print the current state.\n"
        "- If the user describes several events or a whole scenario, only use the event "
        "which characterizes it best.\n"
        "- %3\n"
        "- The syntax is the one of PCRE, applied to one line at a time. Use the exact case "
        "of the logs, as the search can be case sensitive. Escape the special characters. "
        "Do not put anything in the keyword which changes each time (time, pid, address).\n"
        "- \"comment\" says in Korean, in a few words, what the keyword finds.\n\n"
        "Answer with a single JSON object and nothing else. Backslashes must be doubled, "
        "as in any JSON text:\n"
        "{\"keywords\": [{\"comment\": \"USB 연결 끊김 (Framework)\", "
        "\"pattern\": \"USB_STATE=DISCONNECTED\\\\b\"}]}\n" )
        // (all at once, as the event can contain a %)
        .arg( event, QString::number( MAX_KEYWORDS ), with_log ?
            "Use the log given below: look at how the event is really written, and check "
            "that each keyword matches its lines and does not match lines about something "
            "else. If the event is not in the log, suggest how it is usually written and add "
            "\"(로그에 없음)\" to the comment." :
            "There is no log to look at: only use what you know to be written in the logs "
            "of Android and of its kernel, do not invent messages." )
        + ( previous_error.isEmpty() ? QString() :
            "\nYour previous answer could not be used: " + previous_error + ".\n" );
}

bool parse( const QString& answer, QList<Keyword>* keywords, int* rejected, QString* error )
{
    keywords->clear();
    *rejected = 0;

    // Qt silently ignores the backslash of an unknown sequence, which would change the
    // meaning of the regular expression
    static const QRegularExpression bad_escape(
            "(?<!\\\\)(?:\\\\\\\\)*\\\\[^\"\\\\/bfnrtu]" );
    static const char* const escape_error =
        "the backslashes of the regular expressions are not doubled in the JSON";
    if ( bad_escape.match( answer.mid( qMax( 0, answer.indexOf( '{' ) ) ) ).hasMatch() ) {
        *error = escape_error;
        return false;
    }

    QJsonObject object;
    if ( !AiCli::parseJsonAnswer( answer, &object, error ) )
        return false;
    if ( !object.value( "keywords" ).isArray() ) {
        *error = "\"keywords\" is missing";
        return false;
    }

    QSet<QString> patterns;
    for ( const QJsonValue& value : object.value( "keywords" ).toArray() ) {
        const QJsonObject item = value.toObject();
        const QString pattern = item.value( "pattern" ).toString();
        // (e.g. \\b read as a backspace)
        static const QRegularExpression control( "[\\x{01}-\\x{1f}]" );
        if ( pattern.contains( control ) ) {
            keywords->clear();
            *error = escape_error;
            return false;
        }
        if ( !isUsable( pattern ) ) {
            ++*rejected;
            continue;
        }
        if ( patterns.contains( pattern ) || keywords->size() >= MAX_KEYWORDS )
            continue;
        patterns << pattern;

        QString comment = item.value( "comment" ).toString().simplified();
        if ( comment.startsWith( "[AI]" ) )
            comment = comment.mid( 4 ).trimmed();
        // (it separates the comment from the keyword in the file)
        comment.replace( "<>", " " );
        *keywords << Keyword{ ( PREFIX + comment.left( MAX_COMMENT_LENGTH ) ).trimmed(), pattern,
            QColor(), QString() };
    }

    if ( keywords->isEmpty() ) {
        *error = "there is no valid regular expression in \"keywords\"";
        return false;
    }
    return true;
}

}
