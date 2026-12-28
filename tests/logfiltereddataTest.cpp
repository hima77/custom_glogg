#include <QTest>
#include <QSignalSpy>

#include "log.h"
#include "test_utils.h"

#include "filteredview.h"
#include "quickfindpattern.h"
#include "data/logdata.h"
#include "data/logfiltereddata.h"

#include "gmock/gmock.h"

#define TMPDIR "/tmp"

static const qint64 SL_NB_LINES = 5000LL;
static const int SL_LINE_PER_PAGE = 70;
static const char* sl_format="LOGDATA is a part of glogg, we are going to test it thoroughly, this is line %06d\n";
static const int SL_LINE_LENGTH = 83; // Without the final '\n' !

class MarksBehaviour : public testing::Test {
  public:
    LogData log_data;
    SafeQSignalSpy endSpy;
    LogFilteredData* filtered_data = nullptr;

    MarksBehaviour() : endSpy( &log_data, SIGNAL( loadingFinished( LoadingStatus ) ) ) {
        generateDataFiles();

        log_data.attachFile( TMPDIR "/smalllog.txt" );
        endSpy.safeWait( 10000 );

        filtered_data = log_data.getNewFilteredData();
    }


    bool generateDataFiles() {
        char newLine[90];

        QFile file( TMPDIR "/smalllog.txt" );
        if ( file.open( QIODevice::WriteOnly ) ) {
            for (int i = 0; i < SL_NB_LINES; i++) {
                snprintf(newLine, 89, sl_format, i);
                file.write( newLine, qstrlen(newLine) );
            }
        }
        else {
            return false;
        }
        file.close();

        return true;
    }
};

TEST_F( MarksBehaviour, marksIgnoresOutOfLimitLines ) {
    filtered_data->addMark( -10 );
    filtered_data->addMark( SL_NB_LINES + 25 );

    // Check we still have no mark
    for ( int i = 0; i < SL_NB_LINES; i++ )
        ASSERT_FALSE( filtered_data->isLineMarked( i ) );
}

TEST_F( MarksBehaviour, marksAreStored ) {
    filtered_data->addMark( 10 );
    filtered_data->addMark( 25 );

    // Check the marks have been put
    ASSERT_TRUE( filtered_data->isLineMarked( 10 ) );
    ASSERT_TRUE( filtered_data->isLineMarked( 25 ) );
}

class TimeOrder : public MarksBehaviour {
  public:
    std::shared_ptr<LineTimes> times = std::make_shared<LineTimes>();

    // Marks on lines 10, 20, 30, 40, 50 whose times are 5, 3, none, 3, 1
    void SetUp() override {
        const int values[] = { 5, 3, -1, 3, 1 };
        for ( int i = 0; i < 5; ++i ) {
            filtered_data->addMark( 10 * ( i + 1 ) );
            times->add( 10 * ( i + 1 ), { values[i] >= 0, i == 0, values[i] } );
        }
        filtered_data->setLineTimes( times );
        filtered_data->setSortedByTime( true );
    }

    std::vector<int> lines() {
        std::vector<int> result;
        for ( int i = 0; i < filtered_data->getNbLine(); ++i )
            result.push_back( filtered_data->getMatchingLineNumber( i ) );
        return result;
    }
};

TEST_F( TimeOrder, sortsAndFindsTheLines ) {
    for ( auto visibility : { LogFilteredData::MarksOnly, LogFilteredData::MarksAndMatches } ) {
        filtered_data->setVisibility( visibility );
        // Same time: order of the file. No time: at the end.
        ASSERT_THAT( lines(), testing::ElementsAre( 50, 20, 40, 10, 30 ) );
        for ( int i = 0; i < 5; ++i )
            ASSERT_THAT( filtered_data->getLineIndexNumber( lines()[i] ), testing::Eq( i ) );
        ASSERT_THAT( filtered_data->getLineTime( 3 ).wall, testing::Eq( 5 ) );
        ASSERT_TRUE( filtered_data->getLineTime( 3 ).converted );
        ASSERT_FALSE( filtered_data->getLineTime( 4 ).valid );
        ASSERT_TRUE( filtered_data->getLineString( 0 ).endsWith( "000050" ) );
        ASSERT_THAT( filtered_data->lineInFileOrder( 0 ), testing::Eq( 10u ) );
    }
}

TEST_F( TimeOrder, isUpdated ) {
    ASSERT_THAT( lines(), testing::ElementsAre( 50, 20, 40, 10, 30 ) );
    filtered_data->deleteMark( qint64( 20 ) );
    ASSERT_THAT( lines(), testing::ElementsAre( 50, 40, 10, 30 ) );
    filtered_data->addMark( 5 );
    ASSERT_THAT( lines(), testing::ElementsAre( 50, 40, 10, 5, 30 ) );
    filtered_data->setSortedByTime( false );
    ASSERT_THAT( lines(), testing::ElementsAre( 5, 10, 30, 40, 50 ) );
}

TEST_F( TimeOrder, isCopiedForKernelLines ) {
    QuickFindPattern pattern;
    FilteredView view( filtered_data, &pattern );
    view.setTimesVisible( true );
    view.updateData();
    const QString time = QString( QChar( 0x2248 ) ) + "01-01 00:00:00.005 ";

    // Only the time of line 10, at the 4th place, is converted
    view.selectAll();
    QStringList expected = view.getSelection().split( '\n' );
    ASSERT_THAT( expected.size(), testing::Eq( 5 ) );
    expected[3].prepend( time );
    ASSERT_THAT( view.textToCopy(), testing::Eq( expected.join( "\n" ) ) );

    view.selectAndDisplayLine( 3 );
    ASSERT_THAT( view.textToCopy(), testing::Eq( time + view.getSelection() ) );
    view.selectAndDisplayLine( 0 );
    ASSERT_THAT( view.textToCopy(), testing::Eq( view.getSelection() ) );

    // As it is displayed
    view.selectAll();
    view.setTimesVisible( false );
    ASSERT_THAT( view.textToCopy(), testing::Eq( view.getSelection() ) );
}

class AddedLines : public MarksBehaviour {
  public:
    std::vector<int> lines() {
        std::vector<int> result;
        for ( int i = 0; i < filtered_data->getNbLine(); ++i )
            result.push_back( filtered_data->getMatchingLineNumber( i ) );
        return result;
    }

    void search( const QString& pattern ) {
        QSignalSpy spy( filtered_data, SIGNAL( searchProgressed( int, int, qint64 ) ) );
        filtered_data->runSearch( QRegularExpression( pattern ) );
        while ( ( spy.isEmpty() || spy.last().at( 1 ).toInt() < 100 ) && spy.wait( 5000 ) ) {}
    }
};

TEST_F( AddedLines, areNotRepeated ) {
    search( "0000[1-3]0$" );
    ASSERT_THAT( lines(), testing::ElementsAre( 10, 20, 30 ) );
    filtered_data->addLines( { 25, 20, 5, 25, -1, 100000000 } );
    ASSERT_THAT( lines(), testing::ElementsAre( 5, 10, 20, 25, 30 ) );
    ASSERT_THAT( filtered_data->getNbAddedLines(), testing::Eq( 2u ) );
    // Again
    filtered_data->addLines( { 25, 26 } );
    ASSERT_THAT( lines(), testing::ElementsAre( 5, 10, 20, 25, 26, 30 ) );
    ASSERT_THAT( filtered_data->getNbAddedLines(), testing::Eq( 3u ) );
    ASSERT_TRUE( filtered_data->isLineInMatchingList( 26 ) );
    ASSERT_THAT( filtered_data->getLineIndexNumber( 25 ), testing::Eq( 3 ) );
}

TEST_F( AddedLines, areKeptUntilTheNextSearch ) {
    search( "0000[1-3]0$" );
    filtered_data->addLines( { 25 } );
    // Auto-refresh
    QSignalSpy spy( filtered_data, SIGNAL( searchProgressed( int, int, qint64 ) ) );
    filtered_data->updateSearch();
    while ( ( spy.isEmpty() || spy.last().at( 1 ).toInt() < 100 ) && spy.wait( 5000 ) ) {}
    ASSERT_THAT( lines(), testing::ElementsAre( 10, 20, 25, 30 ) );
    ASSERT_THAT( filtered_data->getNbAddedLines(), testing::Eq( 1u ) );

    search( "0000[1-2]0$" );
    ASSERT_THAT( lines(), testing::ElementsAre( 10, 20 ) );
    ASSERT_THAT( filtered_data->getNbAddedLines(), testing::Eq( 0u ) );

    // Without any search
    filtered_data->clearSearch();
    filtered_data->addLines( { 7, 3 } );
    ASSERT_THAT( lines(), testing::ElementsAre( 3, 7 ) );
}

TEST_F( AddedLines, canBeFromAnotherFile ) {
    const auto other = []( qint64 line, qint64 wall ) {
        return OtherFileLine{ "sfslog.0", line, QString( "a\tother %1" ).arg( line ),
            { true, false, wall } };
    };
    // Only them
    filtered_data->setSortedByTime( true );
    const auto numbers = filtered_data->addOtherLines( { other( 7, 20 ), other( 8, 10 ), other( 7, 20 ) } );
    ASSERT_THAT( numbers.size(), testing::Eq( 3u ) );
    ASSERT_THAT( numbers[0], testing::Eq( numbers[2] ) );
    ASSERT_THAT( filtered_data->getNbLine(), testing::Eq( 2 ) );
    ASSERT_TRUE( filtered_data->hasLineTimes() );
    ASSERT_THAT( filtered_data->getLineString( 0 ), testing::Eq( QString( "a\tother 8" ) ) );
    ASSERT_THAT( filtered_data->getExpandedLineString( 1 ), testing::Eq( QString( "a       other 7" ) ) );
    ASSERT_TRUE( filtered_data->getAllLines().empty() );

    // With the ones of the log, whose times are not known at first
    filtered_data->addLines( { 5, 6 } );
    ASSERT_THAT( lines(), testing::ElementsAre( 5, 6, numbers[0], numbers[1] ) );
    auto times = std::make_shared<LineTimes>();
    times->add( 5, { true, false, 15 } );
    times->add( 6, { false, false, 0 } );
    filtered_data->setLineTimes( times );
    ASSERT_THAT( lines(), testing::ElementsAre( numbers[1], 5, numbers[0], 6 ) );
    ASSERT_THAT( filtered_data->getLineTime( 2 ).wall, testing::Eq( 20 ) );
    ASSERT_THAT( filtered_data->otherLine( numbers[1] )->line, testing::Eq( 8 ) );
    ASSERT_TRUE( filtered_data->otherLine( 5 ) == nullptr );
    ASSERT_THAT( filtered_data->getAllLines(), testing::ElementsAre( 5, 6 ) );
    filtered_data->addMark( numbers[0] );
    ASSERT_THAT( filtered_data->getNbMarks(), testing::Eq( 0u ) );

    filtered_data->clearSearch();
    ASSERT_THAT( filtered_data->getNbLine(), testing::Eq( 0 ) );
    ASSERT_TRUE( filtered_data->otherLine( numbers[0] ) == nullptr );
}

class RemovedLines : public AddedLines {};

TEST_F( RemovedLines, doNotComeBackWhenTheSearchIsUpdated ) {
    search( "0000[1-5]0$" );
    filtered_data->addLines( { 20, 25, 26 } );
    ASSERT_THAT( filtered_data->getNbAddedLines(), testing::Eq( 2u ) );
    // A match, a match which was added too, and an added line
    filtered_data->removeLines( { 50, 25, 20 } );
    ASSERT_THAT( lines(), testing::ElementsAre( 10, 26, 30, 40 ) );
    ASSERT_THAT( filtered_data->getNbMatches(), testing::Eq( 4u ) );
    ASSERT_THAT( filtered_data->getNbAddedLines(), testing::Eq( 1u ) );
    ASSERT_THAT( filtered_data->getNbRemovedLines(), testing::Eq( 3u ) );
    ASSERT_FALSE( filtered_data->isLineInMatchingList( 50 ) );

    // Auto-refresh
    QSignalSpy spy( filtered_data, SIGNAL( searchProgressed( int, int, qint64 ) ) );
    filtered_data->updateSearch();
    while ( ( spy.isEmpty() || spy.last().at( 1 ).toInt() < 100 ) && spy.wait( 5000 ) ) {}
    ASSERT_THAT( lines(), testing::ElementsAre( 10, 26, 30, 40 ) );
    ASSERT_THAT( filtered_data->getNbAddedLines(), testing::Eq( 1u ) );

    // Added again
    filtered_data->addLines( { 25 } );
    ASSERT_THAT( lines(), testing::ElementsAre( 10, 25, 26, 30, 40 ) );
    ASSERT_THAT( filtered_data->getNbRemovedLines(), testing::Eq( 2u ) );

    // New search
    const int id = filtered_data->resultsId();
    search( "0000[1-5]0$" );
    ASSERT_THAT( lines(), testing::ElementsAre( 10, 20, 30, 40, 50 ) );
    ASSERT_THAT( filtered_data->getNbRemovedLines(), testing::Eq( 0u ) );
    ASSERT_THAT( filtered_data->resultsId(), testing::Ne( id ) );
}

TEST_F( RemovedLines, loseTheirMark ) {
    search( "0000[1-2]0$" );
    filtered_data->addMark( 10 );
    filtered_data->addMark( 15 );
    filtered_data->addMark( 16 );
    ASSERT_THAT( lines(), testing::ElementsAre( 10, 15, 16, 20 ) );
    filtered_data->removeLines( { 10, 15 } );
    ASSERT_THAT( lines(), testing::ElementsAre( 16, 20 ) );
    ASSERT_FALSE( filtered_data->isLineMarked( 10 ) );
    ASSERT_THAT( filtered_data->getNbMarks(), testing::Eq( 1u ) );
    // The user can still mark it again
    filtered_data->addMark( 10 );
    ASSERT_THAT( lines(), testing::ElementsAre( 10, 16, 20 ) );
}

TEST_F( RemovedLines, canBeFromAnotherFile ) {
    const auto numbers = filtered_data->addOtherLines( {
            { "sfslog.0", 1, "a", { true, false, 1 } }, { "sfslog.0", 2, "b", { true, false, 2 } } } );
    filtered_data->removeLines( { numbers[0] } );
    ASSERT_THAT( lines(), testing::ElementsAre( numbers[1] ) );
    ASSERT_THAT( filtered_data->getNbAddedLines(), testing::Eq( 1u ) );
}
