/*
 * Copyright (C) 2009, 2010, 2012, 2017 Nicolas Bonnefon and other contributors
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

// This file implements the FilteredView concrete class.
// Most of the actual drawing and event management is done in AbstractLogView
// Only behaviour specific to the filtered (bottom) view is implemented here.

#include <cassert>

#include <QAction>
#include <QMenu>
#include <QGridLayout>
#include <QMessageBox>
#include <QPushButton>

#include "timediffdialog.h"

#include "filteredview.h"

FilteredView::FilteredView( LogFilteredData* newLogData,
        const QuickFindPattern* const quickFindPattern, QWidget* parent )
    : AbstractLogView( newLogData, quickFindPattern, parent )
{
    // We keep a copy of the filtered data for fast lookup of the line type
    logFilteredData_ = newLogData;

    QAction* diff_action = new QAction( tr( "&Diff time" ), this );
    diff_action->setObjectName( "diffTime" );
    diff_action->setStatusTip( tr( "Show the time between the selected lines" ) );
    connect( diff_action, &QAction::triggered, this, [this] { showTimeDiff(); } );
    QAction* remove_action = new QAction( tr( "&Remove from search results" ), this );
    remove_action->setObjectName( "removeLines" );
    remove_action->setStatusTip( tr( "Remove the selected lines from the search results" ) );
    connect( remove_action, &QAction::triggered, this, [this] { askToRemoveLines(); } );
    popupMenu()->addSeparator();
    popupMenu()->addAction( diff_action );
    popupMenu()->addSeparator();
    popupMenu()->addAction( remove_action );
    connect( popupMenu(), &QMenu::aboutToShow, this, [this, diff_action, remove_action] {
        diff_action->setEnabled( selectedLines().size() > 1 );
        remove_action->setEnabled( !selectedLines().isEmpty() );
    } );
}

void FilteredView::askToRemoveLines()
{
    static const int MAX_DISPLAYED = 3;
    static const int MAX_WIDTH = 600;

    // The results can change while the question is displayed (search in progress, sort
    // by time...), so the positions in the view cannot be used after it
    const int results_id = logFilteredData_->resultsId();
    std::vector<qint64> lines;
    QStringList displayed;
    int nb_marks = 0;
    for ( int index : selectedLines() ) {
        if ( index < 0 || index >= logFilteredData_->getNbLine() )
            continue;
        const qint64 line = logFilteredData_->getMatchingLineNumber( index );
        lines.push_back( line );
        if ( logFilteredData_->isLineMarked( line ) )
            ++nb_marks;
        // (the selected lines are not always visible)
        if ( displayed.size() < MAX_DISPLAYED )
            displayed << QString::number( displayLineNumber( index ) ) + ": "
                + logFilteredData_->getExpandedLineString( index ).simplified().left( 1000 );
    }
    if ( lines.empty() )
        return;

    QMessageBox question( QMessageBox::Question, tr( "Remove from search results" ),
            lines.size() == 1 ? tr( "Remove this line from the search results?" ) :
                tr( "Remove these %1 lines from the search results?" ).arg( lines.size() ),
            QMessageBox::NoButton, this );
    question.setObjectName( "removeLinesQuestion" );
    question.setTextFormat( Qt::PlainText );
    for ( QString& text : displayed )
        text = question.fontMetrics().elidedText( text, Qt::ElideRight, MAX_WIDTH );
    if ( lines.size() > MAX_DISPLAYED )
        displayed << "...";
    question.setInformativeText( displayed.join( "\n" ) + "\n\n"
            + ( nb_marks == 0 ? QString() : lines.size() == 1 ?
                tr( "Its mark is removed too.\n" ) :
                tr( "Marked lines: %1. Their marks are removed too.\n" ).arg( nb_marks ) )
            + tr( "The log file is not modified." ) );
    QPushButton* remove = question.addButton( tr( "Remove" ), QMessageBox::AcceptRole );
    question.setDefaultButton( question.addButton( QMessageBox::Cancel ) );
    // (the width of a message box can only be set by its layout, the text is wrapped without it)
    if ( auto layout = qobject_cast<QGridLayout*>( question.layout() ) )
        layout->addItem( new QSpacerItem( MAX_WIDTH + 100, 0 ), layout->rowCount(), 0,
                1, layout->columnCount() );
    question.exec();

    if ( question.clickedButton() == remove && results_id == logFilteredData_->resultsId() )
        emit removeLinesRequested( lines );
}

void FilteredView::showTimeDiff()
{
    if ( !logFilteredData_->hasLineTimes() ) {
        QMessageBox::information( this, tr( "Diff time" ),
                tr( "The times of the lines are not known yet. Try again in a few seconds." ) );
        return;
    }

    const QList<int> lines = selectedLines();
    QList<LineTime> times;
    for ( int line : lines )
        times << logFilteredData_->getLineTime( line );

    const TimeDiff diff( times );
    if ( diff.rows().size() < 2 ) {
        QMessageBox::information( this, tr( "Diff time" ),
                tr( "At least two of the selected lines must have a known time." ) );
        return;
    }

    // Not modal, to be able to look at the log
    auto dialog = new TimeDiffDialog( diff, [this, lines]( int index ) {
        const auto other = logFilteredData_->otherLine(
                logFilteredData_->getMatchingLineNumber( lines[index] ) );
        return TimeDiffDialog::Line{ displayLineNumber( lines[index] ),
            ( other ? "[" + other->file + "] " : QString() )
                + logFilteredData_->getExpandedLineString( lines[index] ) };
    }, this );
    dialog->setAttribute( Qt::WA_DeleteOnClose );
    dialog->show();
}

void FilteredView::setVisibility( Visibility visi )
{
    assert( logFilteredData_ );

    LogFilteredData::Visibility data_visibility =
        LogFilteredData::MarksAndMatches;
    switch ( visi ) {
        case MarksOnly:
            data_visibility = LogFilteredData::MarksOnly;
            break;
        case MatchesOnly:
            data_visibility = LogFilteredData::MatchesOnly;
            break;
        case MarksAndMatches:
            data_visibility = LogFilteredData::MarksAndMatches;
            break;
    };

    logFilteredData_->setVisibility( data_visibility );

    updateData();
}

// For the filtered view, a line is always matching!
AbstractLogView::LineType FilteredView::lineType( int lineNumber ) const
{
    LogFilteredData::FilteredLineType type =
        logFilteredData_->filteredLineTypeByIndex( lineNumber );
    if ( type == LogFilteredData::Mark )
        return Marked;
    else
        return Match;
}

qint64 FilteredView::displayLineNumber( int lineNumber ) const
{
    // Display a 1-based index
    const qint64 line = logFilteredData_->getMatchingLineNumber( lineNumber );
    const auto other = logFilteredData_->otherLine( line );
    return ( other ? other->line : line ) + 1;
}

qint64 FilteredView::maxDisplayLineNumber() const
{
    return logFilteredData_->getNbTotalLines();
}

bool FilteredView::hasTimes() const
{
    return logFilteredData_->hasConvertedTimes();
}

LineTime FilteredView::lineTime( int lineNumber ) const
{
    return logFilteredData_->getLineTime( lineNumber );
}

void FilteredView::addSections( const QList<LogSection>& sections )
{
    // Light colors, to read the text in black
    static const QColor COLORS[] = {
        QColor( 0xcf, 0xe6, 0xff ), QColor( 0xd3, 0xf2, 0xcf ), QColor( 0xff, 0xe3, 0xc2 ),
        QColor( 0xf3, 0xd6, 0xf5 ), QColor( 0xcd, 0xf1, 0xee ), QColor( 0xfb, 0xd5, 0xd5 ),
        QColor( 0xe2, 0xdd, 0xfb ), QColor( 0xec, 0xec, 0xb8 ),
    };
    static const int NB_COLORS = sizeof COLORS / sizeof COLORS[0];

    QHash<qint64, SectionLine> added;
    for ( const LogSection& section : sections ) {
        if ( !sectionColors_.contains( section.name ) )
            sectionColors_.insert( section.name, COLORS[ sectionColors_.size() % NB_COLORS ] );
        const QColor color = sectionColors_.value( section.name );
        for ( int i = 0; i < section.cycles.size(); ++i ) {
            // The shade changes each time, to see where it starts again
            const SectionLine line = { QString( "%1 %2/%3" ).arg( section.name )
                .arg( i + 1 ).arg( section.cycles.size() ), i % 2 ? color.darker( 113 ) : color, QString() };
            for ( qint64 number : section.cycles[i] ) {
                // (a line can be in several sections: the first one is displayed)
                if ( added.contains( number ) )
                    continue;
                SectionLine labelled = line;
                if ( const auto other = logFilteredData_->otherLine( number ) )
                    labelled.file = other->file;
                sectionLabelLength_ = qMax( sectionLabelLength_, labelled.label.size()
                        + ( labelled.file.isEmpty() ? 0 : 1 + labelled.file.size() ) );
                added.insert( number, labelled );
            }
        }
    }
    for ( auto line = added.cbegin(); line != added.cend(); ++line )
        sections_.insert( line.key(), line.value() );
    forceRefresh();
}

void FilteredView::removeFromSections( const std::vector<qint64>& lines )
{
    for ( qint64 line : lines )
        sections_.remove( line );
    forceRefresh();
}

void FilteredView::clearSections()
{
    sections_.clear();
    sectionColors_.clear();
    sectionLabelLength_ = 0;
    forceRefresh();
}

int FilteredView::sectionLabelLength() const
{
    return sectionLabelLength_;
}

SectionLine FilteredView::sectionLine( int lineNumber ) const
{
    return sections_.value( logFilteredData_->getMatchingLineNumber( lineNumber ) );
}

void FilteredView::keyPressEvent( QKeyEvent* keyEvent )
{
    bool noModifier = keyEvent->modifiers() == Qt::NoModifier;

    if ( keyEvent->key() == Qt::Key_BracketLeft && noModifier ) {
        for ( qint64 i = static_cast<qint64>( getViewPosition() ) - 1; i >= 0; --i ) {
            if ( lineType( i ) == Marked ) {
                selectAndDisplayLine( static_cast<LineNumber>( i ) );
                break;
            }
        }
        keyEvent->accept();
    }
    else if ( keyEvent->key() == Qt::Key_BracketRight && noModifier ) {
        for ( qint64 i = getViewPosition() + 1;
                i < logFilteredData_->getNbLine(); ++i ) {
            if ( lineType( i ) == Marked ) {
                selectAndDisplayLine( static_cast<LineNumber>( i ) );
                break;
            }
        }
        keyEvent->accept();
    }
    else {
        keyEvent->ignore();
        AbstractLogView::keyPressEvent( keyEvent );
    }
}
