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

#ifndef FAULTDETECTOR_H
#define FAULTDETECTOR_H

#include <QHash>
#include <QList>
#include <QPair>
#include <QSet>
#include <QString>
#include <QStringList>

#include "lineclock.h"

// A serious problem found in the log, with what can be said about it without AI.
// The texts for the user are in Korean, as in the other reports.
struct Fault {
    enum Kind { Watchdog, Panic, Deadlock };

    // Something read in the log
    struct Detail { QString name; QString value; qint64 line; };
    // A thread which waits for a lock, or has it. The unknown texts are empty.
    struct Lock {
        QString thread;
        QString waitsFor;       // lock
        QString waitLocation;   // code which wants it
        QString holds;
        QString holdLocation;   // code which has taken it
        QString heldBy;         // thread which has the lock it waits for
        qint64 line;
    };

    Kind kind = Panic;
    // Whether the log says it, or it is only a possible explanation
    bool certain = true;
    QString title;
    // Where it is, from 0
    qint64 line = -1;
    LineTime time = { false, false, 0 };
    int count = 1;                          // times it is repeated
    QStringList meaning;                    // what it means
    QList<Detail> details;
    QList<Lock> locks;
    QStringList stack;                      // functions, the most recent first
    QStringList modules;                    // suspected ones
    QStringList checks;                     // what to look at next
    QList<QPair<qint64, QString>> keyLines; // original lines which matter
    // Lines to read to understand it, both included
    QList<QPair<qint64, qint64>> ranges;

    QString kindName() const;
    // Time to display, empty if it is unknown
    QString timeText() const;
};

// Finds the watchdogs, kernel panics and deadlocks of a log, one line at a time. It
// supports the dumpState files, logcat, kernel logs, and the traces of the threads (ANR).
class FaultDetector
{
  public:
    void addLine( qint64 line, const QString& text );
    // To be called once, with the clock of the log
    void finish( const LineClock& clock );

    const QList<Fault>& faults() const { return faults_; }
    // Why the device has started, as written in the properties
    const QList<Fault::Detail>& bootReasons() const { return bootReasons_; }

  private:
    enum class Incident { None, Panic, Lockup, HungTask, LockDep };
    struct Frame { QString function; QString module; };
    struct Thread {
        QString name;
        int tid;
        QString state;
        qint64 first;
        qint64 last;
        QStringList frames;
        QString waitClass, waitAddress, waitLocation, released;
        int holder = -1;
        qint64 waitLine = -1;
        struct Held { QString address; QString name; QString location; qint64 line; };
        QList<Held> held;
    };

    void addKernel( qint64 line, const QString& text, double time, const QString& message );
    void startIncident( Incident type, qint64 line, const QString& text, double time );
    void readIncident( qint64 line, const QString& text, const QString& message );
    void closeIncident();
    void explainPanic();
    void explainLockup();
    void explainHungTask();
    void explainLockDep();

    void addLogcat( qint64 line, const QString& text );
    void closeWatchdog();
    bool addThreadLine( qint64 line, const QString& text );
    void closeProcess();
    void addLockFault( const QList<int>& threads, bool cycle );
    void addReset( qint64 line, const QString& text );
    void addDetail( const QString& name, const QString& value, qint64 line );

    QList<Fault> faults_;
    QList<Fault::Detail> bootReasons_;
    QSet<QString> seen_;
    QString section_;

    // Incident of the kernel being read
    Incident incident_ = Incident::None;
    Fault current_;
    double start_ = 0;
    double last_ = 0;
    qint64 nbLines_ = 0;
    bool inTrace_ = false;
    QList<Frame> trace_;
    Frame pc_, lr_;
    QString cause_;         // first message
    QString panicReason_;
    qint64 panicLine_ = -1;
    QString address_;
    QString task_;
    QStringList lockdep_;   // lines about the locks

    // Watchdog of the framework being read
    bool inWatchdog_ = false;
    Fault watchdog_;
    qint64 watchdogLast_ = 0;
    // From the events or the dropbox, so it can also be elsewhere
    bool watchdogCopy_ = false;

    // Waits for a lock: position of the fault and longest duration (ms)
    QHash<QString, QPair<int, double>> contentions_;

    // Process whose threads are being read
    QString process_;
    QString processTime_;
    qint64 processLine_ = -1;
    QList<Thread> threads_;
    // Written in the header of the process, for the faults which have no other time
    QHash<int, QString> dumpTimes_;
};

// Result of the button
struct FaultReport {
    QList<Fault> faults;
    QList<Fault::Detail> bootReasons;

    // Of a single fault. The links are line:<number>, from 0.
    static QString toHtml( const Fault& fault, int number, bool links );
    QString toHtml() const;
    QString toMarkdown() const;
    // Returns the directory, empty if there is an error
    QString save( QString* error ) const;

    // Question for the AI, without the lines
    static QString prompt( const Fault& fault );
};

#endif
