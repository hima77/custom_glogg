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


#ifndef LINETIMES_H
#define LINETIMES_H

#include <atomic>
#include <memory>
#include <vector>

#include <QString>
#include <QThread>

#include "lineclock.h"

class LogData;
class UsbLogExtractor;

// Times of some lines of a log
class LineTimes
{
  public:
    struct Item { qint64 line; LineTime time; };

    // To be called in the order of the lines
    void add( qint64 line, const LineTime& time );

    const std::vector<Item>& items() const { return items_; }
    // Not valid if the line is unknown
    LineTime find( qint64 line ) const;
    // Whether a time comes from the kernel clock
    bool hasConverted() const { return hasConverted_; }

  private:
    std::vector<Item> items_;
    bool hasConverted_ = false;
};

// Finds the times of the lines in the background. The log is only fully read, to
// understand the clock of the kernel, if one of the lines needs it.
class LineTimesThread : public QThread
{
  Q_OBJECT

  public:
    explicit LineTimesThread( QObject* parent = nullptr );
    // Interrupts the thread
    ~LineTimesThread();

    // Must not be running. The lines must be sorted.
    void find( std::shared_ptr<const LogData> log, const QString& file_name,
            std::vector<qint64> lines );
    void interrupt();
    // Forget what is known, as the file has changed. Must not be running.
    void reset();

    // Only valid once the thread is finished, null if it was interrupted
    std::shared_ptr<const LineTimes> times() const { return times_; }

  protected:
    void run() override;

  private:
    std::shared_ptr<const LogData> log_;
    QString fileName_;
    std::vector<qint64> lines_;
    std::unique_ptr<UsbLogExtractor> extractor_;
    std::atomic<bool> interrupted_;
    // Used again the next time
    LineClock clock_;
    // Size of the log when the clock was found
    qint64 clockSize_ = 0;
    std::shared_ptr<const LineTimes> known_;
    std::shared_ptr<const LineTimes> times_;
};

#endif
