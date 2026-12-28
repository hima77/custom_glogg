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

#include "keywordcounter.h"

#include <functional>

#include <QRegularExpression>
#include <QRunnable>
#include <QThreadPool>

#include "data/logdata.h"

namespace {
class Task : public QRunnable
{
  public:
    explicit Task( std::function<void()> function ) : function_( function ) {}
    void run() override { function_(); }

  private:
    std::function<void()> function_;
};
}

KeywordCounter::KeywordCounter( const QStringList& patterns,
        std::shared_ptr<const LogData> log )
    : patterns_( patterns ), log_( log ), interrupted_( false ), counts_( patterns.size(), 0 )
{
}

KeywordCounter::KeywordCounter( const QStringList& patterns, const QString& text )
    : patterns_( patterns ), text_( text ), interrupted_( false ), counts_( patterns.size(), 0 )
{
}

KeywordCounter::~KeywordCounter()
{
    interrupt();
    wait();
}

void KeywordCounter::run()
{
    static const qint64 CHUNK = 20000;

    if ( !log_ ) {
        countIn( text_.split( '\n' ) );
        return;
    }

    const qint64 nb_lines = log_->getNbLine();
    for ( qint64 first = 0; first < nb_lines && !interrupted_; first += CHUNK ) {
        emit progressed( static_cast<int>( first * 100 / nb_lines ) );
        countIn( log_->getLines( first,
                    static_cast<int>( qMin( CHUNK, nb_lines - first ) ) ) );
    }
}

void KeywordCounter::countIn( const QStringList& lines )
{
    // Each keyword only changes its own number
    QThreadPool pool;
    for ( int i = 0; i < patterns_.size(); ++i ) {
        pool.start( new Task( [this, i, &lines]() {
            const QRegularExpression regexp( patterns_[i] );
            qint64 count = 0;
            for ( const QString& line : lines ) {
                if ( interrupted_ )
                    return;
                count += regexp.match( line ).hasMatch();
            }
            counts_[i] += count;
        } ) );
    }
    pool.waitForDone();
}
