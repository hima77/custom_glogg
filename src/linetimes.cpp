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


#include "linetimes.h"

#include <algorithm>

#include <QDateTime>
#include <QFileInfo>

#include "data/logdata.h"
#include "usblogextractor.h"

namespace {
    // Lines closer than this are read together
    const qint64 MAX_GAP = 20;
    const qint64 MAX_BLOCK = 5000;
}

//
// LineTimes
//

void LineTimes::add( qint64 line, const LineTime& time )
{
    items_.push_back( { line, time } );
    hasConverted_ |= time.valid && time.converted;
}

LineTime LineTimes::find( qint64 line ) const
{
    const auto item = std::lower_bound( items_.begin(), items_.end(), line,
            []( const Item& i, qint64 l ) { return i.line < l; } );
    return ( item != items_.end() && item->line == line ) ?
        item->time : LineTime{ false, false, 0 };
}

//
// LineTimesThread
//

LineTimesThread::LineTimesThread( QObject* parent )
    : QThread( parent ), interrupted_( false )
{
}

LineTimesThread::~LineTimesThread()
{
    interrupt();
    wait();
}

void LineTimesThread::find( std::shared_ptr<const LogData> log, const QString& file_name,
        std::vector<qint64> lines )
{
    log_ = log;
    fileName_ = file_name;
    lines_ = std::move( lines );
    interrupted_ = false;
    times_.reset();
    extractor_.reset( new UsbLogExtractor( log_, fileName_ ) );
    if ( !clock_.hasKernelClocks() )
        clock_.setCaptureDate( QFileInfo( fileName_ ).lastModified().date() );
    start( QThread::LowPriority );
}

void LineTimesThread::interrupt()
{
    interrupted_ = true;
    if ( extractor_ )
        extractor_->interrupt();
}

void LineTimesThread::reset()
{
    clock_ = LineClock();
    known_.reset();
    times_.reset();
}

void LineTimesThread::run()
{
    const qint64 nb_lines = log_->getNbLine();
    // The new lines can tell more about the clock
    if ( clock_.hasKernelClocks() && nb_lines != clockSize_ ) {
        clock_ = LineClock();
        known_.reset();
    }

    auto times = std::make_shared<LineTimes>();
    static const std::vector<LineTimes::Item> NOTHING;
    const auto& known = known_ ? known_->items() : NOTHING;
    auto next_known = known.begin();

    for ( size_t i = 0; i < lines_.size() && !interrupted_; ) {
        while ( next_known != known.end() && next_known->line < lines_[i] )
            ++next_known;
        if ( next_known != known.end() && next_known->line == lines_[i] ) {
            times->add( lines_[i++], next_known->time );
            continue;
        }

        // Read the lines around at the same time
        const qint64 first = lines_[i];
        size_t end = i + 1;
        while ( end < lines_.size() && lines_[end] - lines_[end - 1] <= MAX_GAP
                && lines_[end] - first < MAX_BLOCK )
            ++end;
        // (the file could have been truncated)
        if ( lines_[end - 1] >= nb_lines )
            break;
        const QStringList texts = log_->getLines( first,
                static_cast<int>( lines_[end - 1] - first + 1 ) );
        for ( ; i < end; ++i ) {
            const QString text = texts.value( static_cast<int>( lines_[i] - first ) );
            if ( !clock_.hasKernelClocks() && LineClock::isKernelLine( text ) ) {
                extractor_->extract();
                if ( interrupted_ )
                    return;
                clock_ = extractor_->timeline().clock;
                clockSize_ = nb_lines;
            }
            times->add( lines_[i], clock_.time( lines_[i], text ) );
        }
    }

    if ( !interrupted_ ) {
        known_ = times;
        times_ = times;
    }
}
