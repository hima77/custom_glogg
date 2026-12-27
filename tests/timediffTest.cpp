#include "gmock/gmock.h"

#include "selection.h"
#include "timediff.h"

using namespace testing;

namespace {
LineTime logcat( qint64 wall ) { return { true, false, wall }; }
LineTime kernel( double time, qint64 wall ) { return { true, true, wall, time, false }; }
const LineTime unknown = { false, false, 0 };
}

TEST( TimeDiffTest, SortsAndIgnoresUnknownTimes ) {
    const TimeDiff diff( { logcat( 5000 ), unknown, logcat( 1000 ), logcat( 1250 ) } );
    ASSERT_THAT( diff.rows().size(), Eq( 3 ) );
    ASSERT_THAT( diff.nbUnknown(), Eq( 1 ) );
    ASSERT_THAT( diff.rows()[0].index, Eq( 2 ) );
    ASSERT_THAT( diff.rows()[2].index, Eq( 0 ) );
    ASSERT_THAT( diff.rows()[1].fromPrevious.toString(), Eq( "0.250 s" ) );
    ASSERT_THAT( diff.rows()[2].fromPrevious.toString(), Eq( "3.750 s" ) );
    ASSERT_THAT( diff.rows()[2].fromFirst.toString(), Eq( "4.000 s" ) );
}

TEST( TimeDiffTest, KernelLinesAreMorePrecise ) {
    const TimeDiff diff( { kernel( 10.000100, 1000 ), kernel( 10.000412, 1000 ), logcat( 1003 ) } );
    ASSERT_THAT( diff.rows()[1].fromFirst.toString(), Eq( "0.000312 s" ) );
    ASSERT_THAT( diff.rows()[2].fromFirst.toString(), Eq( QString::fromUtf8( "≈0.003 s" ) ) );
}

TEST( TimeDiffTest, SuspendIsIncluded ) {
    const TimeDiff diff( { kernel( 10, 1000 ), kernel( 11, 3725456 + 1000 ) } );
    ASSERT_THAT( diff.rows()[1].fromFirst.toString(),
            Eq( QString::fromUtf8( "≈1 h 2 min 5.456 s" ) ) );
}

TEST( TimeDiffTest, KernelClockWithoutConversion ) {
    const LineTime a = { false, true, 0, 10.5, false };
    const LineTime b = { false, true, 0, 9.25, false };
    const LineTime other_boot = { false, true, 0, 9.25, true };
    const TimeDiff diff( { a, b } );
    ASSERT_TRUE( diff.isKernelClock() );
    ASSERT_THAT( diff.rows()[1].fromFirst.toString(), Eq( "1.250000 s" ) );
    ASSERT_THAT( TimeDiff( { a, other_boot } ).rows().size(), Eq( 0 ) );
    ASSERT_THAT( TimeDiff( { a, logcat( 5 ) } ).rows().size(), Eq( 1 ) );
}

TEST( SelectionTest, SeparateLines ) {
    Selection selection;
    selection.selectLine( 5 );
    selection.toggleLine( 9 );
    selection.toggleLine( 2 );
    ASSERT_THAT( selection.getLines(), ElementsAre( 2, 5, 9 ) );
    ASSERT_TRUE( selection.isLineSelected( 9 ) );
    ASSERT_FALSE( selection.isLineSelected( 6 ) );
    selection.toggleLine( 5 );
    ASSERT_THAT( selection.getLines(), ElementsAre( 2, 9 ) );
    selection.crop( 8 );
    ASSERT_THAT( selection.getLines(), ElementsAre( 2 ) );
    selection.selectRange( 3, 5 );
    selection.toggleLine( 4 );
    ASSERT_THAT( selection.getLines(), ElementsAre( 3, 5 ) );
    selection.selectRangeFromPrevious( 6 );
    ASSERT_THAT( selection.getLines(), ElementsAre( 4, 5, 6 ) );
    selection.selectLine( 1 );
    ASSERT_THAT( selection.getLines(), ElementsAre( 1 ) );
    selection.toggleLine( 1 );
    ASSERT_THAT( selection.getLines(), IsEmpty() );
}
