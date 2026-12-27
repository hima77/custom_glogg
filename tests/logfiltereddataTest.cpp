#include <QTest>
#include <QSignalSpy>

#include "log.h"
#include "test_utils.h"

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
