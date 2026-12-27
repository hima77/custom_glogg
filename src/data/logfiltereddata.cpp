/*
 * Copyright (C) 2009, 2010, 2011, 2012, 2013, 2017 Nicolas Bonnefon and other contributors
 *
 * This file is part of glogg.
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

// This file implements LogFilteredData
// It stores a pointer to the LogData that created it,
// so should always be destroyed before the LogData.

#include "log.h"

#include <QString>
#include <algorithm>
#include <cassert>
#include <iterator>
#include <limits>
#include <numeric>

#include "utils.h"
#include "logdata.h"
#include "marks.h"
#include "logfiltereddata.h"

namespace {
// Remove from the array what is in the other one (both are sorted)
void subtract( SearchResultArray* lines, const SearchResultArray& others )
{
    if ( others.empty() )
        return;

    SearchResultArray result;
    result.reserve( lines->size() );
    std::set_difference( lines->begin(), lines->end(), others.begin(), others.end(),
            std::back_inserter( result ) );
    lines->swap( result );
}

void sortAndMakeUnique( SearchResultArray* lines )
{
    std::sort( lines->begin(), lines->end() );
    lines->erase( std::unique( lines->begin(), lines->end(),
                []( const MatchingLine& a, const MatchingLine& b )
                { return a.lineNumber() == b.lineNumber(); } ), lines->end() );
}
}

// Creates an empty set. It must be possible to display it without error.
// FIXME
LogFilteredData::LogFilteredData() : AbstractLogData(),
    matching_lines_(),
    currentRegExp_(),
    visibility_(),
    filteredItemsCache_(),
    workerThread_( nullptr ),
    marks_()
{
    /* Prevent any more searching */
    maxLength_ = 0;
    maxLengthMarks_ = 0;
    searchDone_ = true;
    visibility_ = MarksAndMatches;

    filteredItemsCacheDirty_ = true;
}

// Usual constructor: just copy the data, the search is started by runSearch()
LogFilteredData::LogFilteredData( const LogData* logData )
    : AbstractLogData(),
    matching_lines_( SearchResultArray() ),
    currentRegExp_(),
    visibility_(),
    filteredItemsCache_(),
    workerThread_( logData ),
    marks_()
{
    // Starts with an empty result list
    maxLength_ = 0;
    maxLengthMarks_ = 0;
    nbLinesProcessed_ = 0;

    sourceLogData_ = logData;

    searchDone_ = false;

    visibility_ = MarksAndMatches;

    filteredItemsCacheDirty_ = true;

    // Forward the update signal
    connect( &workerThread_, SIGNAL( searchProgressed( int, int, qint64 ) ),
            this, SLOT( handleSearchProgressed( int, int, qint64 ) ) );

    // Starts the worker thread
    workerThread_.start();
}

LogFilteredData::~LogFilteredData()
{
    // FIXME
    // workerThread_.stop();
}

//
// Public functions
//

// Run the search and send newDataAvailable() signals.
void LogFilteredData::runSearch( const QRegularExpression& regExp )
{
    LOG(logDEBUG) << "Entering runSearch";

    clearSearch();
    currentRegExp_ = regExp;

    workerThread_.search( currentRegExp_ );
}

void LogFilteredData::updateSearch()
{
    LOG(logDEBUG) << "Entering updateSearch";

    workerThread_.updateSearch( currentRegExp_, nbLinesProcessed_ );
}

void LogFilteredData::interruptSearch()
{
    LOG(logDEBUG) << "Entering interruptSearch";

    workerThread_.interrupt();
}

void LogFilteredData::clearSearch()
{
    currentRegExp_ = QRegularExpression();
    matching_lines_.clear();
    added_lines_.clear();
    otherLines_.clear();
    otherIndexes_.clear();
    onlyAdded_.clear();
    removed_lines_.clear();
    ++resultsId_;
    maxLengthAdded_   = 0;
    maxLength_        = 0;
    nbLinesProcessed_ = 0;
    invalidateCaches();
}

void LogFilteredData::addLines( const std::vector<qint64>& lines )
{
    const qint64 nb_lines = sourceLogData_->getNbLine();
    SearchResultArray added;
    for ( qint64 line : lines ) {
        const OtherFileLine* other = otherLine( line );
        if ( !other && ( line < 0 || line >= nb_lines ) )
            continue;
        added.push_back( MatchingLine( line ) );
        maxLengthAdded_ = qMax( maxLengthAdded_, other ? untabify( other->text ).length() :
                sourceLogData_->getLineLength( line ) );
    }
    sortAndMakeUnique( &added );
    subtract( &removed_lines_, added );
    added_lines_.insert( added_lines_.end(), added.begin(), added.end() );
    sortAndMakeUnique( &added_lines_ );

    mergeAddedLines();
    invalidateCaches();
}

void LogFilteredData::removeLines( const std::vector<qint64>& lines )
{
    for ( qint64 line : lines ) {
        removed_lines_.push_back( MatchingLine( line ) );
        if ( marks_.isLineMarked( line ) )
            deleteMark( line );
    }
    sortAndMakeUnique( &removed_lines_ );

    subtract( &matching_lines_, removed_lines_ );
    subtract( &added_lines_, removed_lines_ );
    subtract( &onlyAdded_, removed_lines_ );
    invalidateCaches();
}

std::vector<qint64> LogFilteredData::addOtherLines( const QList<OtherFileLine>& lines )
{
    std::vector<qint64> numbers;
    for ( const OtherFileLine& line : lines ) {
        const QString key = line.file + ":" + QString::number( line.line );
        auto index = otherIndexes_.find( key );
        if ( index == otherIndexes_.end() ) {
            index = otherIndexes_.insert( key, static_cast<int>( otherLines_.size() ) );
            otherLines_.push_back( line );
        }
        numbers.push_back( FIRST_OTHER_LINE + *index );
    }
    addLines( numbers );
    return numbers;
}

const OtherFileLine* LogFilteredData::otherLine( qint64 line ) const
{
    const qint64 index = line - FIRST_OTHER_LINE;
    return ( index >= 0 && index < static_cast<qint64>( otherLines_.size() ) ) ?
        &otherLines_[index] : nullptr;
}

// (they are after all the lines of the log)
bool LogFilteredData::hasOnlyOtherLines() const
{
    return !otherLines_.empty() && doGetNbLine() > 0 && isOtherLine( lineInFileOrder( 0 ) );
}

// (what is already merged is not added twice)
void LogFilteredData::mergeAddedLines()
{
    if ( added_lines_.empty() )
        return;

    SearchResultArray new_lines;
    std::set_difference( added_lines_.begin(), added_lines_.end(),
            matching_lines_.begin(), matching_lines_.end(), std::back_inserter( new_lines ) );
    onlyAdded_.insert( onlyAdded_.end(), new_lines.begin(), new_lines.end() );
    std::sort( onlyAdded_.begin(), onlyAdded_.end() );

    SearchResultArray merged;
    merged.reserve( matching_lines_.size() + added_lines_.size() );
    std::set_union( matching_lines_.begin(), matching_lines_.end(),
            added_lines_.begin(), added_lines_.end(), std::back_inserter( merged ) );
    matching_lines_.swap( merged );
    maxLength_ = qMax( maxLength_, maxLengthAdded_ );
}

qint64 LogFilteredData::getMatchingLineNumber( int matchNum ) const
{
    qint64 matchingLine = findLogDataLine( matchNum );

    return matchingLine;
}

// Scan the list for the 'lineNumber' passed
bool LogFilteredData::isLineInMatchingList( qint64 lineNumber )
{
    int index;                                    // Not used
    return lookupLineNumber<SearchResultArray>(
            matching_lines_, lineNumber, &index);
}

int LogFilteredData::getLineIndexNumber( quint64 lineNumber ) const
{
    int lineIndex = findFilteredLine( lineNumber );
    return lineIndex;
}

LineNumber LogFilteredData::getNbTotalLines() const
{
    return sourceLogData_->getNbLine();
}

LineNumber LogFilteredData::getNbMatches() const
{
    return matching_lines_.size();
}

LineNumber LogFilteredData::getNbMarks() const
{
    return marks_.size();
}

LogFilteredData::FilteredLineType
    LogFilteredData::filteredLineTypeByIndex( int index ) const
{
    return typeInFileOrder( toFileOrder( index ) );
}

LogFilteredData::FilteredLineType LogFilteredData::typeInFileOrder( int index ) const
{
    // If we are only showing one type, the line is there because
    // it is of this type.
    if ( visibility_ == MatchesOnly )
        return Match;
    else if ( visibility_ == MarksOnly )
        return Mark;
    else {
        // If it is MarksAndMatches, we have to look.
        // Regenerate the cache if needed
        if ( filteredItemsCacheDirty_ )
            regenerateFilteredItemsCache();

        return filteredItemsCache_[ index ].type();
    }
}

// Delegation to our Marks object

void LogFilteredData::addMark( qint64 line, QChar mark )
{
    if ( ( line >= 0 ) && ( line < sourceLogData_->getNbLine() ) ) {
        marks_.addMark( line, mark );
        maxLengthMarks_ = qMax( maxLengthMarks_,
                sourceLogData_->getLineLength( line ) );
        invalidateCaches();
    }
    else
        LOG(logERROR) << "LogFilteredData::addMark\
 trying to create a mark outside of the file.";
}

qint64 LogFilteredData::getMark( QChar mark ) const
{
    return marks_.getMark( mark );
}

bool LogFilteredData::isLineMarked( qint64 line ) const
{
    return marks_.isLineMarked( line );
}

qint64 LogFilteredData::getMarkAfter( qint64 line ) const
{
    qint64 marked_line = -1;

    for ( auto i = marks_.begin(); i != marks_.end(); ++i ) {
        if ( i->lineNumber() > line ) {
            marked_line = i->lineNumber();
            break;
        }
    }

    return marked_line;
}

qint64 LogFilteredData::getMarkBefore( qint64 line ) const
{
    qint64 marked_line = -1;

    for ( auto i = marks_.begin(); i != marks_.end(); ++i ) {
        if ( i->lineNumber() >= line ) {
            break;
        }
        marked_line = i->lineNumber();
    }

    return marked_line;
}

void LogFilteredData::deleteMark( QChar mark )
{
    marks_.deleteMark( mark );
    invalidateCaches();

    // FIXME: maxLengthMarks_
}

void LogFilteredData::deleteMark( qint64 line )
{
    marks_.deleteMark( line );
    invalidateCaches();

    // Now update the max length if needed
    if ( sourceLogData_->getLineLength( line ) >= maxLengthMarks_ ) {
        LOG(logDEBUG) << "deleteMark recalculating longest mark";
        maxLengthMarks_ = 0;
        for ( Marks::const_iterator i = marks_.begin();
                i != marks_.end(); ++i ) {
            LOG(logDEBUG) << "line " << i->lineNumber();
            maxLengthMarks_ = qMax( maxLengthMarks_,
                    sourceLogData_->getLineLength( i->lineNumber() ) );
        }
    }
}

void LogFilteredData::clearMarks()
{
    marks_.clear();
    invalidateCaches();
    maxLengthMarks_ = 0;
}

void LogFilteredData::setVisibility( Visibility visi )
{
    visibility_ = visi;
    orderDirty_ = true;
}

//
// Slots
//
void LogFilteredData::handleSearchProgressed( int nbMatches, int progress, qint64 initial_position )
{
    LOG(logDEBUG) << "LogFilteredData::handleSearchProgressed matches="
        << nbMatches << " progress=" << progress;

    // searchDone_ = true;
    // (this could be the end of a search which has been cleared since)
    if ( !currentRegExp_.pattern().isEmpty() ) {
        workerThread_.getSearchResult( &maxLength_, &matching_lines_, &nbLinesProcessed_ );
        subtract( &matching_lines_, removed_lines_ );
        onlyAdded_.clear();
        mergeAddedLines();
        invalidateCaches();
    }

    emit searchProgressed( nbMatches, progress, initial_position );
}

void LogFilteredData::setLineTimes( std::shared_ptr<const LineTimes> times )
{
    lineTimes_ = times;
    orderDirty_ = true;
}

void LogFilteredData::setSortedByTime( bool sorted )
{
    sortedByTime_ = sorted;
    orderDirty_ = true;
}

LineTime LogFilteredData::getLineTime( int index ) const
{
    const qint64 line = findLogDataLine( index );
    if ( const OtherFileLine* other = otherLine( line ) )
        return other->time;
    return lineTimes_ ? lineTimes_->find( line ) : LineTime{ false, false, 0 };
}

bool LogFilteredData::hasConvertedTimes() const
{
    return lineTimes_ && lineTimes_->hasConverted();
}

std::vector<qint64> LogFilteredData::getAllLines() const
{
    if ( filteredItemsCacheDirty_ )
        regenerateFilteredItemsCache();

    std::vector<qint64> lines;
    lines.reserve( filteredItemsCache_.size() );
    for ( const FilteredItem& item : filteredItemsCache_ )
        if ( !isOtherLine( item.lineNumber() ) )
            lines.push_back( item.lineNumber() );
    return lines;
}

void LogFilteredData::invalidateCaches()
{
    filteredItemsCacheDirty_ = true;
    orderDirty_ = true;
}

void LogFilteredData::updateOrder() const
{
    if ( !orderDirty_ )
        return;
    orderDirty_ = false;
    order_.clear();
    ranks_.clear();
    if ( !sortedByTime_ || !hasLineTimes() )
        return;

    // Lines without a time are at the end
    const qint64 nb_lines = doGetNbLine();
    std::vector<qint64> times( nb_lines, std::numeric_limits<qint64>::max() );
    static const std::vector<LineTimes::Item> NOTHING;
    const auto& items = lineTimes_ ? lineTimes_->items() : NOTHING;
    auto item = items.begin();
    const auto end = items.end();
    for ( qint64 i = 0; i < nb_lines; ++i ) {
        const qint64 line = lineInFileOrder( i );
        if ( const OtherFileLine* other = otherLine( line ) ) {
            if ( other->time.valid )
                times[i] = other->time.wall;
            continue;
        }
        while ( item != end && item->line < line )
            ++item;
        if ( item != end && item->line == line && item->time.valid )
            times[i] = item->time.wall;
    }
    // Nothing to do for most of the logs
    if ( std::is_sorted( times.begin(), times.end() ) )
        return;

    order_.resize( nb_lines );
    std::iota( order_.begin(), order_.end(), 0 );
    // (the order of the file is kept for the same time)
    std::stable_sort( order_.begin(), order_.end(),
            [&times]( quint32 a, quint32 b ) { return times[a] < times[b]; } );
    ranks_.resize( nb_lines );
    for ( qint64 i = 0; i < nb_lines; ++i )
        ranks_[order_[i]] = i;
}

qint64 LogFilteredData::toFileOrder( qint64 index ) const
{
    updateOrder();
    return ( index >= 0 && index < static_cast<qint64>( order_.size() ) ) ?
        order_[index] : index;
}

LineNumber LogFilteredData::findLogDataLine( LineNumber lineNum ) const
{
    return lineInFileOrder( toFileOrder( lineNum ) );
}

LineNumber LogFilteredData::lineInFileOrder( LineNumber lineNum ) const
{
    LineNumber line = std::numeric_limits<LineNumber>::max();
    if ( visibility_ == MatchesOnly ) {
        if ( lineNum < matching_lines_.size() ) {
            line = matching_lines_[lineNum].lineNumber();
        }
        else {
            LOG(logERROR) << "Index too big in LogFilteredData: " << lineNum;
        }
    }
    else if ( visibility_ == MarksOnly ) {
        if ( lineNum < marks_.size() )
            line = marks_.getLineMarkedByIndex( lineNum );
        else
            LOG(logERROR) << "Index too big in LogFilteredData: " << lineNum;
    }
    else {
        // Regenerate the cache if needed
        if ( filteredItemsCacheDirty_ )
            regenerateFilteredItemsCache();

        if ( lineNum < filteredItemsCache_.size() )
            line = filteredItemsCache_[ lineNum ].lineNumber();
        else
            LOG(logERROR) << "Index too big in LogFilteredData: " << lineNum;
    }

    return line;
}

LineNumber LogFilteredData::findFilteredLine( LineNumber lineNum ) const
{
    LineNumber lineIndex = std::numeric_limits<LineNumber>::max();

    if ( visibility_ == MatchesOnly ) {
        lineIndex = lookupLineNumber( matching_lines_.begin(),
                                      matching_lines_.end(),
                                      lineNum );
    }
    else if ( visibility_ == MarksOnly ) {
        lineIndex = lookupLineNumber( marks_.begin(),
                                      marks_.end(),
                                      lineNum );
    }
    else {
      // Regenerate the cache if needed
        if ( filteredItemsCacheDirty_ ) {
            regenerateFilteredItemsCache();
        }

        lineIndex = lookupLineNumber( filteredItemsCache_.begin(),
                                      filteredItemsCache_.end(),
                                      lineNum );
    }

    updateOrder();
    if ( !ranks_.empty() )
        lineIndex = ranks_[std::min<size_t>( lineIndex, ranks_.size() - 1 )];

    return lineIndex;
}

// Implementation of the virtual function.
QString LogFilteredData::doGetLineString( qint64 lineNum ) const
{
    qint64 line = findLogDataLine( lineNum );
    if ( const OtherFileLine* other = otherLine( line ) )
        return other->text;

    QString string = sourceLogData_->getLineString( line );
    return string;
}

// Implementation of the virtual function.
QString LogFilteredData::doGetExpandedLineString( qint64 lineNum ) const
{
    qint64 line = findLogDataLine( lineNum );
    if ( const OtherFileLine* other = otherLine( line ) )
        return untabify( other->text );

    QString string = sourceLogData_->getExpandedLineString( line );
    return string;
}

// Implementation of the virtual function.
QStringList LogFilteredData::doGetLines( qint64 first_line, int number ) const
{
    QStringList list;

    for ( int i = first_line; i < first_line + number; i++ ) {
        list.append( doGetLineString( i ) );
    }

    return list;
}

// Implementation of the virtual function.
QStringList LogFilteredData::doGetExpandedLines( qint64 first_line, int number ) const
{
    QStringList list;

    for ( int i = first_line; i < first_line + number; i++ ) {
        list.append( doGetExpandedLineString( i ) );
    }

    return list;
}

// Implementation of the virtual function.
qint64 LogFilteredData::doGetNbLine() const
{
    qint64 nbLines;

    if ( visibility_ == MatchesOnly )
        nbLines = matching_lines_.size();
    else if ( visibility_ == MarksOnly )
        nbLines = marks_.size();
    else {
        // Regenerate the cache if needed (hopefully most of the time
        // it won't be necessarily)
        if ( filteredItemsCacheDirty_ )
            regenerateFilteredItemsCache();
        nbLines = filteredItemsCache_.size();
    }

    return nbLines;
}

// Implementation of the virtual function.
int LogFilteredData::doGetMaxLength() const
{
    int max_length;

    if ( visibility_ == MatchesOnly )
        max_length = maxLength_;
    else if ( visibility_ == MarksOnly )
        max_length = maxLengthMarks_;
    else
        max_length = qMax( maxLength_, maxLengthMarks_ );

    return max_length;
}

// Implementation of the virtual function.
int LogFilteredData::doGetLineLength( qint64 lineNum ) const
{
    return doGetExpandedLineString( lineNum ).length();
}

void LogFilteredData::doSetDisplayEncoding( Encoding encoding )
{
    LOG(logDEBUG) << "AbstractLogData::setDisplayEncoding: " << static_cast<int>( encoding );
}

void LogFilteredData::doSetMultibyteEncodingOffsets( int, int )
{
}

// TODO: We might be a bit smarter and not regenerate the whole thing when
// e.g. stuff is added at the end of the search.
void LogFilteredData::regenerateFilteredItemsCache() const
{
    LOG(logDEBUG) << "regenerateFilteredItemsCache";

    filteredItemsCache_.clear();
    filteredItemsCache_.reserve( matching_lines_.size() + marks_.size() );
    // (it's an overestimate but probably not by much so it's fine)

    auto i = matching_lines_.cbegin();
    Marks::const_iterator j = marks_.begin();

    while ( ( i != matching_lines_.cend() ) || ( j != marks_.end() ) ) {
        qint64 next_mark =
            ( j != marks_.end() ) ? j->lineNumber() : std::numeric_limits<qint64>::max();
        qint64 next_match =
            ( i != matching_lines_.cend() ) ? i->lineNumber() : std::numeric_limits<qint64>::max();
        // We choose a Mark over a Match if a line is both, just an arbitrary choice really.
        if ( next_mark <= next_match ) {
            // LOG(logDEBUG) << "Add mark at " << next_mark;
            filteredItemsCache_.push_back( FilteredItem( next_mark, Mark ) );
            if ( j != marks_.end() )
                ++j;
            if ( ( next_mark == next_match ) && ( i != matching_lines_.cend() ) )
                ++i;  // Case when it's both match and mark.
        }
        else {
            // LOG(logDEBUG) << "Add match at " << next_match;
            filteredItemsCache_.push_back( FilteredItem( next_match, Match ) );
            if ( i != matching_lines_.cend() )
                ++i;
        }
    }

    filteredItemsCacheDirty_ = false;

    LOG(logDEBUG) << "finished regenerateFilteredItemsCache";
}
