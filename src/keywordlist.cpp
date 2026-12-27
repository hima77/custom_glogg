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


#include "keywordlist.h"

#include <QCoreApplication>
#include <QRegularExpression>
#include <QTextCodec>

namespace KeywordList {

namespace {
    const char* const SEPARATOR = "<>";

    QString tr( const char* text )
    {
        return QCoreApplication::translate( "KeywordList", text );
    }

    // Return false if the content is not valid for this codec
    bool decode( const QByteArray& content, const QByteArray& codec_name, QString* text )
    {
        QTextCodec* codec = QTextCodec::codecForName( codec_name );
        if ( !codec )
            return false;
        // (the BOM is handled by the caller)
        QTextCodec::ConverterState state( QTextCodec::IgnoreHeader );
        *text = codec->toUnicode( content.constData(), content.size(), &state );
        // (some codecs do not count the characters they replace)
        return state.invalidChars == 0 && state.remainingChars == 0
            && ( codec_name == "UTF-8" || !text->contains( QChar::ReplacementCharacter ) );
    }
}

bool parse( const QByteArray& content, KeywordFile* file, QString* error )
{
    KeywordFile result;
    QByteArray bytes = content;
    if ( bytes.startsWith( "\xEF\xBB\xBF" ) ) {
        result.hasBom = true;
        bytes.remove( 0, 3 );
    }

    QString text;
    if ( !decode( bytes, result.codec, &text ) ) {
        // Probably saved by an old Korean text editor
        result.codec = "CP949";
        if ( result.hasBom || !decode( bytes, result.codec, &text ) ) {
            *error = tr( "the encoding is neither UTF-8 nor CP949" );
            return false;
        }
    }
    if ( text.contains( QChar( 0 ) ) ) {
        *error = tr( "this is not a text file" );
        return false;
    }

    result.hasCrLf = text.contains( "\r\n" );
    text.replace( "\r\n", "\n" );
    if ( text.endsWith( '\n' ) )
        text.chop( 1 );

    bool has_keyword = false;
    if ( !text.isEmpty() ) {
        for ( const QString& line : text.split( '\n' ) ) {
            const int separator = line.indexOf( SEPARATOR );
            QString pattern = separator < 0 ? QString() : line.mid( separator + 2 );
            if ( pattern.isEmpty() ) {
                result.keywords << Keyword{ QString(), QString(), QColor(), line };
            }
            else {
                const QColor color = takeColor( &pattern );
                result.keywords << Keyword{ line.left( separator ), pattern, color,
                    QString() };
                has_keyword = true;
            }
        }
    }
    if ( !has_keyword && !text.trimmed().isEmpty() ) {
        *error = tr( "there is no line like comment<>keyword" );
        return false;
    }

    *file = result;
    return true;
}

QByteArray serialize( const KeywordFile& file )
{
    QString text;
    for ( const Keyword& keyword : file.keywords )
        text += ( keyword.pattern.isEmpty() ? keyword.otherLine :
                keyword.comment + SEPARATOR + keyword.pattern
                + ( keyword.color.isValid() ? SEPARATOR + keyword.color.name() : QString() ) )
            + ( file.hasCrLf ? "\r\n" : "\n" );

    QTextCodec* codec = QTextCodec::codecForName( file.codec );
    if ( codec && file.codec != "UTF-8" && codec->canEncode( text ) )
        return codec->fromUnicode( text );
    return ( file.hasBom ? QByteArray( "\xEF\xBB\xBF" ) : QByteArray() ) + text.toUtf8();
}

QColor takeColor( QString* pattern )
{
    // (names like "red" are not accepted, they could be a part of the keyword)
    static const QRegularExpression color( "^(.+)<>\\s*(#[0-9A-Fa-f]{6})\\s*$" );
    const auto match = color.match( *pattern );
    if ( !match.hasMatch() )
        return QColor();
    *pattern = match.captured( 1 );
    return QColor( match.captured( 2 ) );
}

QString formatError( const QString& comment, const QString& pattern )
{
    if ( pattern.isEmpty() )
        return tr( "The keyword is empty" );
    if ( comment.contains( SEPARATOR ) )
        return tr( "The comment cannot contain <>" );
    if ( ( comment + pattern ).contains( QRegularExpression( "[\\r\\n\\x{0}]" ) ) )
        return tr( "The keyword must be on a single line" );
    return QString();
}

QString patternError( const QString& pattern )
{
    const QRegularExpression regexp( pattern,
            QRegularExpression::UseUnicodePropertiesOption );
    return regexp.isValid() ? QString() :
        tr( "Error in expression at position %1: %2" )
            .arg( regexp.patternErrorOffset() ).arg( regexp.errorString() );
}

QString searchPattern( const QStringList& patterns )
{
    if ( patterns.size() == 1 )
        return patterns.first();

    // A simple alternation is easier to read, but some constructs (options, numbered
    // groups, quotes, verbs) would have an effect on the other keywords.
    static const QRegularExpression special( "\\\\[1-9gkQ]|\\(\\?(?!:)|\\(\\*" );
    if ( patterns.filter( special ).isEmpty() )
        return patterns.join( '|' );

    // Groups have the same numbers in each branch, and \E ends a quote
    QStringList branches;
    for ( const QString& pattern : patterns )
        branches << "(?:" + pattern + "\\E)";
    return "(?|" + branches.join( '|' ) + ")";
}

}
