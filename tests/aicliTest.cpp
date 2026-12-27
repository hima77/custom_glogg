#include "gmock/gmock.h"

#include "aicli.h"

using namespace testing;
using namespace AiCli;

TEST( AiCliArguments, ClaudeHasNoToolUnlessReadingTheFile ) {
    for ( Context context : { Context::None, Context::Selection } ) {
        const QStringList args = runArguments(
                Provider::ClaudeCode, "opus", context, "/logs/a.log" );
        ASSERT_THAT( args[ args.indexOf( "--tools" ) + 1 ], Eq( QString( "" ) ) );
        ASSERT_FALSE( args.contains( "--add-dir" ) );
        ASSERT_THAT( args[ args.indexOf( "--model" ) + 1 ], Eq( QString( "opus" ) ) );
    }
}

TEST( AiCliArguments, ClaudeCanOnlyReadTheFile ) {
    const QStringList args = runArguments(
            Provider::ClaudeCode, "", Context::File, "/logs/a.log" );
    ASSERT_THAT( args[ args.indexOf( "--tools" ) + 1 ], Eq( QString( "Read,Grep,Glob" ) ) );
    ASSERT_THAT( args[ args.indexOf( "--add-dir" ) + 1 ], Eq( QString( "/logs" ) ) );
    ASSERT_FALSE( args.contains( "--model" ) );
}

TEST( AiCliArguments, CodexIsReadOnly ) {
    const QStringList args = runArguments(
            Provider::Codex, "gpt", Context::File, "/logs/a.log" );
    ASSERT_THAT( args[ args.indexOf( "--sandbox" ) + 1 ], Eq( QString( "read-only" ) ) );
    ASSERT_THAT( args.last(), Eq( QString( "-" ) ) );
}

TEST( AiCliPrompt, SelectionIsOnlySentWhenAsked ) {
    ASSERT_THAT( buildPrompt( "why?", Context::None, "/logs/a.log", "secret" ),
            Eq( QString( "why?" ) ) );
    ASSERT_TRUE( buildPrompt( "why?", Context::Selection, "/logs/a.log", "secret" )
            .contains( "<log>\nsecret\n</log>" ) );
}

TEST( AiCliPrompt, LongSelectionIsTruncated ) {
    const QString prompt = buildPrompt( "why?", Context::Selection, "a.log",
            QString( MAX_SELECTION_LENGTH + 10, '@' ) );
    ASSERT_THAT( prompt.count( '@' ), Eq( MAX_SELECTION_LENGTH ) );
    ASSERT_TRUE( prompt.contains( "truncated" ) );
}

TEST( AiCliArguments, OnlyTheFileWithTheResultsCanBeRead ) {
    QStringList args = runArguments(
            Provider::ClaudeCode, "", Context::Results, "/logs/a.log" );
    ASSERT_THAT( args[ args.indexOf( "--tools" ) + 1 ], Eq( QString( "" ) ) );
    ASSERT_FALSE( args.contains( "--add-dir" ) );
    args = runArguments( Provider::ClaudeCode, "", Context::ResultsFile, "/tmp/x/r.txt" );
    ASSERT_THAT( args[ args.indexOf( "--tools" ) + 1 ], Eq( QString( "Read,Grep,Glob" ) ) );
    ASSERT_THAT( args[ args.indexOf( "--add-dir" ) + 1 ], Eq( QString( "/tmp/x" ) ) );
}

TEST( AiCliPrompt, SearchResults ) {
    QString prompt = buildPrompt( "why?", Context::Results, "/logs/a.log", "12: text" );
    ASSERT_TRUE( prompt.startsWith( "why?" ) );
    ASSERT_TRUE( prompt.contains( "<log>\n12: text\n</log>" ) );
    ASSERT_TRUE( prompt.contains( QChar( 0x2248 ) ) );
    prompt = buildPrompt( "why?", Context::ResultsFile, "/tmp/x/r.txt", "12: text" );
    ASSERT_TRUE( prompt.contains( "\"/tmp/x/r.txt\"" ) );
    ASSERT_FALSE( prompt.contains( "12: text" ) );
}

TEST( AiCliModels, HiddenAndInvalidCodexModelsAreIgnored ) {
    ASSERT_THAT( parseCodexModels( R"({"models":[
        {"slug":"a","visibility":"list"},
        {"slug":"b","visibility":"hide"},
        {"visibility":"list"}]})" ), Eq( QStringList{ "a" } ) );
    ASSERT_TRUE( parseCodexModels( "not json" ).isEmpty() );
}
