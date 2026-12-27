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


#ifndef USBLOGEXTRACTOR_H
#define USBLOGEXTRACTOR_H

#include <atomic>
#include <memory>

#include <QHash>
#include <QList>
#include <QSet>
#include <QString>
#include <QStringList>
#include <QThread>

#include <vector>

#include "lineclock.h"
#include "logclock.h"

class LogData;

// A module of the USB stack, displayed as a lane of the sequence diagram.
struct UsbLane {
    QString id;
    QString title;
    QString layer;
};

namespace UsbLanes {
    // All the modules we know, from the hardware to the applications.
    const QList<UsbLane>& all();
    // Returns nullptr if the id is unknown
    const UsbLane* find( const QString& id );
    // Lanes to always display
    const QStringList& mandatory();
}

// A line of the log related to USB
struct UsbLogEntry {
    enum Source { Logcat, Kernel, UsbLog, LastKmsg };

    int file;               // index in UsbTimeline::files
    qint64 line;            // in the file, starts at 0
    QString text;           // exact content of the line
    Source source;
    QString lane;
    double kernelTime;      // s, only if this is not logcat
    bool hasWallTime;
    qint64 wallTime;        // ms, see LogClock
    int error;              // ms, 0 for logcat
    QString message;        // text without the time and process

    // Times are only comparable inside a group: 0 for wall clock times, 1 for
    // kernel times that could not be converted, 2 for the previous boot.
    int clockGroup() const;
    // Time in ms, in the clock of the group
    double time() const { return hasWallTime ? wallTime : kernelTime * 1000; }
    // Time to display to the user, converted times start with ≈
    QString displayTime( bool with_date = false ) const;
};

// The USB lines of a log.
struct UsbTimeline {
    // Sorted by clock group, then by time
    QList<UsbLogEntry> entries;
    QList<LogClock::Anchor> anchors;
    // Time of all the lines of the log itself, not only of the USB ones
    LineClock clock;
    // The log itself, then the other files used
    QStringList files;
};

// Find the USB lines, one line at a time. It supports the Android dumpState /
// bugreport files, as well as simple logcat or kernel logs.
class UsbLogParser
{
  public:
    // Year to use for logcat (it does not print it)
    UsbLogParser( int year, const QString& file );
    // Better: date of the capture. The one written in a dumpState is always used.
    UsbLogParser( const QDate& capture, const QString& file );

    // Only keep these lines of the first file, sorted. The others are still used for
    // the clock. If keep_all is set, they are kept even if they are not recognized
    // as related to USB, as long as they are from logcat or the kernel.
    void setLines( std::vector<qint64> lines, bool keep_all );

    // The next lines are from another file about the same device
    void startFile( const QString& file );
    // Whether a dumpState / bugreport header has been found
    bool isDumpState() const { return dumpState_; }

    void addLine( qint64 line, const QString& text );
    // To be called once, when all the lines have been added.
    UsbTimeline finish();

  private:
    enum class Section { Any, Ignored, Logcat, Kernel, UsbLog, LastKmsg };

    static Section sectionFromTitle( const QString& title );
    void addLogcat( qint64 line, const QString& text );
    void addKernel( qint64 line, const QString& text, UsbLogEntry::Source source );
    void addUsbLog( qint64 line, const QString& text );

    void addKernelTime( LogClock* clock, double time, const QString& message );
    void setSection( qint64 line, Section section );

    LineClock lineClock_;
    QStringList files_;
    bool dumpState_ = false;
    Section section_ = Section::Any;
    // Sub section of the usblog
    QString usbLogGroup_;
    LogClock clock_;
    LogClock previousClock_;
    qint64 lastWall_ = -1;
    // Last time of the current file
    qint64 fileWall_ = -1;
    QList<UsbLogEntry> entries_;
    // To ignore what is repeated in several sections
    QSet<QString> seen_;
    QSet<QString> kept_;

    // Whether to add the line to the entries
    bool isWanted( qint64 line ) const;
    bool restricted_ = false;
    bool keepAll_ = false;
    std::vector<qint64> lines_;
};

// Thread running the parser on a file
class UsbLogExtractor : public QThread
{
  Q_OBJECT

  public:
    // In addition to the log, this uses the framework logs saved by Samsung devices
    // (sfslog) if they are in the same directory: they go much further in the
    // past than the logcat of a dumpState.
    UsbLogExtractor( std::shared_ptr<const LogData> log_data, const QString& file_name );
    // Interrupts the thread
    ~UsbLogExtractor();

    // See UsbLogParser::setLines(). To be called before starting the thread.
    void setLines( std::vector<qint64> lines );
    // Above this, only the lines related to USB are kept
    static const int MAX_KEPT_LINES = 20000;

    void interrupt() { interrupted_ = true; }
    // What is done by the thread, to do it in another one
    void extract();
    bool isInterrupted() const { return interrupted_; }

    // Only valid once the thread is finished
    const UsbTimeline& timeline() const { return timeline_; }

  signals:
    void progressed( int percent );

  protected:
    void run() override;

  private:
    void addSavedLogs( UsbLogParser* parser );

    std::shared_ptr<const LogData> logData_;
    QString fileName_;
    std::atomic<bool> interrupted_;
    bool restricted_ = false;
    std::vector<qint64> lines_;
    UsbTimeline timeline_;
};

#endif
