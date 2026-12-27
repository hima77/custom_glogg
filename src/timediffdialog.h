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


#ifndef TIMEDIFFDIALOG_H
#define TIMEDIFFDIALOG_H

#include <functional>

#include <QDialog>

#include "timediff.h"

// Displays the time between some lines
class TimeDiffDialog : public QDialog
{
  Q_OBJECT

  public:
    struct Line { qint64 number; QString text; };

    // There must be at least two rows. get_line gives a line from its index in the
    // list used to create diff.
    TimeDiffDialog( const TimeDiff& diff, const std::function<Line( int )>& get_line,
            QWidget* parent = nullptr );
};

#endif
