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

#ifndef KEYWORDCOUNTER_H
#define KEYWORDCOUNTER_H

#include <atomic>
#include <memory>
#include <vector>

#include <QStringList>
#include <QThread>

class LogData;

// Counts in the background the lines matching each of some regular expressions, in a
// log or in a text.
class KeywordCounter : public QThread
{
  Q_OBJECT

  public:
    // The patterns must be valid
    KeywordCounter( const QStringList& patterns, std::shared_ptr<const LogData> log );
    KeywordCounter( const QStringList& patterns, const QString& text );
    // Interrupts the thread
    ~KeywordCounter();

    void interrupt() { interrupted_ = true; }

    // Only once the thread is finished: number of lines for each pattern, empty if it
    // has been interrupted
    std::vector<qint64> counts() const
    { return interrupted_ ? std::vector<qint64>() : counts_; }

  signals:
    void progressed( int percent );

  protected:
    void run() override;

  private:
    void countIn( const QStringList& lines );

    const QStringList patterns_;
    std::shared_ptr<const LogData> log_;
    QString text_;
    std::atomic<bool> interrupted_;
    std::vector<qint64> counts_;
};

#endif
