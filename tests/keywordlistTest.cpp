#include "gmock/gmock.h"

#include <QRegularExpression>
#include <QTextCodec>

#include "data/abstractlogdata.h"
#include "keywordhighlighter.h"
#include "keywordsuggestion.h"
#include "keywordlist.h"

using namespace testing;

namespace {
KeywordFile parsed( const QByteArray& content )
{
    KeywordFile file;
    QString error;
    EXPECT_TRUE( KeywordList::parse( content, &file, &error ) ) << error.toStdString();
    return file;
}

bool matches( const QStringList& patterns, const QString& text )
{
    const QRegularExpression regexp( KeywordList::searchPattern( patterns ) );
    EXPECT_TRUE( regexp.isValid() ) << regexp.pattern().toStdString();
    return regexp.match( text ).hasMatch();
}
}

TEST( KeywordListTest, OnlyTheFirstSeparatorMatters ) {
    const auto file = parsed( "usb<>a<>b\n<> fail|error \n" );
    ASSERT_THAT( file.keywords.size(), Eq( 2 ) );
    ASSERT_THAT( file.keywords[0].comment, Eq( QString( "usb" ) ) );
    ASSERT_THAT( file.keywords[0].pattern, Eq( QString( "a<>b" ) ) );
    ASSERT_THAT( file.keywords[1].comment, Eq( QString() ) );
    ASSERT_THAT( file.keywords[1].pattern, Eq( QString( " fail|error " ) ) );
}

TEST( KeywordListTest, FileIsKeptAsItIs ) {
    const QByteArray korean = "# 제목\n\n상태<>연결\\d+\n설명<>\n끝<>x\n";
    for ( const QByteArray& content : { korean, "\xEF\xBB\xBF" + korean,
            QByteArray( korean ).replace( "\n", "\r\n" ),
            QTextCodec::codecForName( "CP949" )->fromUnicode( QString::fromUtf8( korean ) ) } ) {
        const auto file = parsed( content );
        ASSERT_THAT( file.keywords.size(), Eq( 5 ) );
        ASSERT_THAT( file.keywords[2].comment, Eq( QString::fromUtf8( "상태" ) ) );
        ASSERT_TRUE( KeywordList::serialize( file ) == content );
    }
    ASSERT_TRUE( KeywordList::serialize( parsed( "" ) ).isEmpty() );
}

TEST( KeywordListTest, ColorIsOptional ) {
    const QByteArray content = "a<>b<>#7cc4ff\nc<>d<>e<>#ff0000\nf<>g<>red\n"
        "h<>i<>#12345\nj<><>#123456\nk<>l\n";
    auto file = parsed( content );
    const QStringList patterns = { "b", "d<>e", "g<>red", "i<>#12345", "<>#123456", "l" };
    ASSERT_THAT( file.keywords.size(), Eq( patterns.size() ) );
    for ( int i = 0; i < patterns.size(); ++i ) {
        ASSERT_THAT( file.keywords[i].pattern, Eq( patterns[i] ) );
        ASSERT_THAT( file.keywords[i].color.isValid(), Eq( i < 2 ) );
    }
    ASSERT_TRUE( file.keywords[0].color == QColor( 0x7c, 0xc4, 0xff ) );
    ASSERT_TRUE( KeywordList::serialize( file ) == content );

    ASSERT_THAT( parsed( "a<>b<> #7CC4FF \r\n" ).keywords[0].pattern, Eq( QString( "b" ) ) );
    file.keywords[0].color = QColor();
    ASSERT_TRUE( KeywordList::serialize( file ).startsWith( "a<>b\n" ) );
}

TEST( KeywordListTest, UsesUtf8IfTheCodecIsTooLimited ) {
    auto file = parsed( "\xB0\xA1<>x\n" );
    ASSERT_THAT( file.codec, Eq( QByteArray( "CP949" ) ) );
    file.keywords << Keyword{ QString::fromUtf8( "😀" ), "y", QColor(), QString() };
    ASSERT_TRUE( KeywordList::serialize( file ) == "가<>x\n😀<>y\n" );
}

TEST( KeywordListTest, OtherFilesAreRefused ) {
    KeywordFile file;
    QString error;
    for ( const QByteArray& content : { QByteArray( "a log\nanother line\n" ),
            QByteArray( "\xFF\xFE<>\xFF" ), QByteArray( "a<>b\0c", 6 ) } ) {
        error.clear();
        ASSERT_FALSE( KeywordList::parse( content, &file, &error ) );
        ASSERT_FALSE( error.isEmpty() );
    }
}

TEST( KeywordListTest, ChecksKeywords ) {
    ASSERT_TRUE( KeywordList::formatError( "", "a<>b" ).isEmpty() );
    ASSERT_FALSE( KeywordList::formatError( "a", "" ).isEmpty() );
    ASSERT_FALSE( KeywordList::formatError( "a<>", "b" ).isEmpty() );
    ASSERT_FALSE( KeywordList::formatError( "a", "b\nc" ).isEmpty() );
    ASSERT_TRUE( KeywordList::patternError( "a(b)" ).isEmpty() );
    ASSERT_FALSE( KeywordList::patternError( "a(b" ).isEmpty() );
}

TEST( KeywordListTest, KeywordsDoNotInterfere ) {
    ASSERT_THAT( KeywordList::searchPattern( { "a.c", "b|d" } ), Eq( QString( "a.c|b|d" ) ) );
    ASSERT_THAT( KeywordList::searchPattern( { "(?i)a" } ), Eq( QString( "(?i)a" ) ) );

    ASSERT_TRUE( matches( { "(?i)abc", "def" }, "ABC" ) );
    ASSERT_FALSE( matches( { "(?i)abc", "def" }, "DEF" ) );
    // Each reference is to the group of its own keyword
    ASSERT_TRUE( matches( { "(a)-\\1", "(b)-\\1" }, "b-b" ) );
    ASSERT_FALSE( matches( { "(a)-\\1", "(b)-\\1" }, "b-a" ) );
    // Quotes which are not closed
    ASSERT_TRUE( matches( { "\\Qa(", "\\Qb.\\E", "c" }, "b." ) );
    ASSERT_TRUE( matches( { "\\Qa(", "\\Qb.\\E", "c" }, "a(" ) );
    ASSERT_FALSE( matches( { "\\Qa(", "\\Qb.\\E" }, "bx" ) );
}

namespace {
// Gives access to the expansion done by the logs
struct Untabify : public AbstractLogData {
    using AbstractLogData::untabify;
};
}

TEST( KeywordHighlighterTest, FirstKeywordWins ) {
    const QColor red( Qt::red ), blue( Qt::blue );
    KeywordHighlighter highlighter;
    ASSERT_FALSE( highlighter.isActive() );
    highlighter.setKeywords( { { "bc", red }, { "CD+", blue } },
            QRegularExpression::CaseInsensitiveOption );
    const auto match = highlighter.match( "abcd bc cdd" );
    const QColor none;
    ASSERT_TRUE( match.columns == QVector<QColor>( { none, red, red, blue, none,
                red, red, none, blue, blue, blue } ) );
    ASSERT_TRUE( match.color == red );
    ASSERT_TRUE( highlighter.match( "xcd" ).color == blue );
    ASSERT_TRUE( highlighter.match( "x" ).columns.isEmpty() );
    ASSERT_FALSE( highlighter.match( "x" ).color.isValid() );
}

TEST( KeywordHighlighterTest, TabsAreExpanded ) {
    KeywordHighlighter highlighter;
    highlighter.setKeywords( { { "a\\tb", Qt::red }, { "z*", Qt::blue } },
            QRegularExpression::NoPatternOption );
    const QString line = "\txa\tb\tc";
    const auto match = highlighter.match( line );
    ASSERT_THAT( match.columns.size(), Eq( Untabify::untabify( line ).size() ) );
    for ( int i = 0; i < match.columns.size(); ++i )
        ASSERT_THAT( match.columns[i].isValid(), Eq( i >= 9 && i <= 16 ) ) << i;
    // Empty matches only give their color to the line
    ASSERT_TRUE( highlighter.match( "x" ).columns.isEmpty() );
    ASSERT_TRUE( highlighter.match( "x" ).color == QColor( Qt::blue ) );
}

TEST( KeywordHighlighterTest, ColorCanBeChanged ) {
    KeywordHighlighter highlighter;
    highlighter.setKeywords( { { "a", Qt::red }, { "b", Qt::blue } },
            QRegularExpression::NoPatternOption );
    ASSERT_TRUE( highlighter.setColor( "a", Qt::green ) );
    ASSERT_FALSE( highlighter.setColor( "c", Qt::green ) );
    ASSERT_TRUE( highlighter.match( "ab" ).columns
            == QVector<QColor>( { Qt::green, Qt::blue } ) );
    ASSERT_TRUE( KeywordHighlighter::textColor( Qt::yellow ) == QColor( Qt::black ) );
    ASSERT_TRUE( KeywordHighlighter::textColor( Qt::darkBlue ) == QColor( Qt::white ) );
}

TEST( KeywordSuggestionTest, KeywordsAreReadFromTheAnswer ) {
    QList<Keyword> keywords;
    int rejected = 0;
    QString error;
    ASSERT_TRUE( KeywordSuggestion::parse( R"(Here:
```json
{"keywords": [
  {"comment": "state\n of <> USB", "pattern": "USB_STATE=\\w+"},
  {"comment": "[AI] again", "pattern": "\\bfail\\b"},
  {"comment": "same", "pattern": "USB_STATE=\\w+"},
  {"comment": "not valid", "pattern": "a("},
  {"comment": "everything", "pattern": ".*"},
  {"comment": "color", "pattern": "a<>#ff0000"},
  {"comment": "empty", "pattern": ""}
]}
```)", &keywords, &rejected, &error ) ) << error.toStdString();
    ASSERT_THAT( keywords.size(), Eq( 2 ) );
    ASSERT_THAT( rejected, Eq( 4 ) );
    ASSERT_TRUE( keywords[0].pattern == "USB_STATE=\\w+" );
    ASSERT_TRUE( keywords[0].comment.startsWith( "[AI] state of" ) );
    ASSERT_FALSE( keywords[0].comment.contains( "<>" ) );
    ASSERT_TRUE( keywords[1].comment == "[AI] again" );
    ASSERT_TRUE( keywords[1].pattern == "\\bfail\\b" );
}

TEST( KeywordSuggestionTest, UnusableAnswersAreRefused ) {
    QList<Keyword> keywords;
    int rejected = 0;
    QString error;
    for ( const char* answer : { "no json", "{\"a\": 1}", "{\"keywords\": []}",
            "{\"keywords\": [{\"comment\": \"a\", \"pattern\": \"(\"}]}",
            // The backslashes would be lost
            R"({"keywords": [{"comment": "a", "pattern": "USB_STATE=\w+"}]})",
            R"({"keywords": [{"comment": "a", "pattern": "\bfail"}]})" } ) {
        error.clear();
        ASSERT_FALSE( KeywordSuggestion::parse( answer, &keywords, &rejected, &error ) ) << answer;
        ASSERT_FALSE( error.isEmpty() );
        ASSERT_TRUE( keywords.isEmpty() );
    }
}

TEST( KeywordSuggestionTest, PromptDependsOnTheLog ) {
    const QString prompt = KeywordSuggestion::prompt( "MTP 100% %1", true );
    ASSERT_TRUE( prompt.contains( "<event>\nMTP 100% %1\n</event>" ) );
    ASSERT_TRUE( prompt.contains( "USB_STATE=DISCONNECTED\\\\b" ) );
    ASSERT_TRUE( prompt != KeywordSuggestion::prompt( "MTP 100% %1", false ) );
    ASSERT_TRUE( KeywordSuggestion::prompt( "a", true, "bad JSON" ).contains( "bad JSON" ) );
}
