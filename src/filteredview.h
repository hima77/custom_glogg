/*
 * Copyright (C) 2009, 2010, 2012 Nicolas Bonnefon and other contributors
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

#ifndef FILTEREDVIEW_H
#define FILTEREDVIEW_H

#include <vector>

#include "abstractlogview.h"

#include "data/logfiltereddata.h"

#include <QHash>
#include <QKeyEvent>

// Class implementing the filtered (bottom) view widget.
class FilteredView : public AbstractLogView
{
  Q_OBJECT

  public:
    FilteredView( LogFilteredData* newLogData,
            const QuickFindPattern* const quickFindPattern,
            QWidget* parent = 0 );

    // What is visible in the view.
    enum Visibility { MatchesOnly, MarksOnly, MarksAndMatches };
    void setVisibility( Visibility visi );

    // Display the lines of these sections with their label and a color. They are added
    // to the current ones. The lines of other files must be in the cycles, with the
    // number given by LogFilteredData.
    void addSections( const QList<LogSection>& sections );
    void clearSections();
    // The lines are not displayed as part of a section any more
    void removeFromSections( const std::vector<qint64>& lines );
    // Repetition displayed for this line of the view, e.g. G1 2/3 (empty if none)
    QString repetition( int line ) const { return sectionLine( line ).label; }

  signals:
    // The user has confirmed to remove these lines, given with the numbers of
    // LogFilteredData::getMatchingLineNumber()
    void removeLinesRequested( const std::vector<qint64>& lines );

  protected:
    virtual LineType lineType( int lineNumber ) const;

    // Number of the filtered line relative to the unfiltered source
    virtual qint64 displayLineNumber( int lineNumber ) const;
    virtual qint64 maxDisplayLineNumber() const;

    // Only if it is not already in all the lines
    virtual bool hasTimes() const;
    virtual LineTime lineTime( int lineNumber ) const;

    virtual int sectionLabelLength() const;
    virtual SectionLine sectionLine( int lineNumber ) const;

    virtual void keyPressEvent( QKeyEvent* keyEvent );

  private:
    // Display the time between the selected lines
    void showTimeDiff();
    // Ask the user before removing the selected lines
    void askToRemoveLines();

    LogFilteredData* logFilteredData_;

    // By line of the log
    QHash<qint64, SectionLine> sections_;
    // By name: more lines of the same section can be added later
    QHash<QString, QColor> sectionColors_;
    int sectionLabelLength_ = 0;
};

#endif
