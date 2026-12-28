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


#ifndef ANALYSISVIEW_H
#define ANALYSISVIEW_H

#include <memory>

#include <QAbstractScrollArea>
#include <QDialog>
#include <QTextBrowser>
#include <QTimer>

#include "analysisreport.h"
#include "faultdetector.h"
#include "sequencediagram.h"

// Displays a sequence diagram. The names of the lanes are always visible.
class SequenceDiagramView : public QAbstractScrollArea
{
  Q_OBJECT

  public:
    explicit SequenceDiagramView( const SequenceDiagram& diagram,
            QWidget* parent = nullptr );

    QSize sizeHint() const override;

  public slots:
    void zoomIn() { setZoom( zoom_ * 1.2 ); }
    void zoomOut() { setZoom( zoom_ / 1.2 ); }
    void resetZoom() { setZoom( 1.0 ); }

  signals:
    void stepClicked( int step );

  protected:
    void paintEvent( QPaintEvent* event ) override;
    void resizeEvent( QResizeEvent* event ) override;
    void wheelEvent( QWheelEvent* event ) override;
    void mouseReleaseEvent( QMouseEvent* event ) override;

  private:
    void setZoom( double zoom );
    void updateScrollBars();

    SequenceDiagram diagram_;
    double zoom_ = 1.0;
};

class QLabel;
class QPushButton;
class QTreeWidget;
class QTreeWidgetItem;

// Displays a report with links to the lines of the log
class ReportBrowser : public QTextBrowser
{
  Q_OBJECT

  public:
    explicit ReportBrowser( const QString& html, QWidget* parent = nullptr );

  signals:
    void lineRequested( qint64 line );
};

// Window showing the repetitions of a log. It is deleted when closed.
// List of the faults with the explanation of the selected one
class FaultWindow : public QDialog
{
  Q_OBJECT

  public:
    FaultWindow( const FaultReport& report, const QString& directory,
            QWidget* parent = nullptr );

    // Displayed next to the buttons
    void setStatus( const QString& text );

  signals:
    // The user wants to see this line in the log
    void lineRequested( qint64 line );
    // The user wants to see the lines of these faults in the search results
    void sectionsRequested( const QList<LogSection>& sections, bool keep_results );
    // The user wants the AI to explain this fault
    void explanationRequested( const Fault& fault );

  private:
    const QList<Fault> faults_;
    QTreeWidget* list_;
    QLabel* statusLabel_;
};

class RepetitionWindow : public QDialog
{
  Q_OBJECT

  public:
    RepetitionWindow( const RepetitionReport& report, const QString& directory,
            QWidget* parent = nullptr );

  signals:
    // The user wants to see this line in the log
    void lineRequested( qint64 line );
    // The user wants to see these sections in the search results, with or without the
    // current ones
    void sectionsRequested( const QList<LogSection>& sections, bool keep_results );

  private:
    QList<LogSection> checkedSections() const;
    void updateSelection();
    void checkAll( bool checked );
    // Sort the rows by this column, or change the order if they already are
    void sortBy( int column );
    // Check or uncheck the rows selected by the user
    void checkSelected( bool checked );

    QList<RepetitionReport::Item> items_;
    // The children of each item are its cycles
    QTreeWidget* list_;
    // In the order of the items, which is not the one of the list if it is sorted
    QList<QTreeWidgetItem*> rows_;
    int sortColumn_ = 0;
    Qt::SortOrder sortOrder_ = Qt::AscendingOrder;
    // Many rows can change at the same time
    QTimer selectionTimer_;
    QLabel* selectionLabel_;
    QPushButton* addButton_;
};

// Windows showing the results of an analysis. They are deleted when closed.
class AnalysisWindow : public QDialog
{
  Q_OBJECT

  public:
    enum class Content { Diagram, Steps };

    // If there are several analyses, the user chooses the one displayed
    AnalysisWindow( Content content, const QList<SavedAnalysis>& analyses,
            QWidget* parent = nullptr );

  signals:
    // The user wants to see this line in the log
    void lineRequested( qint64 line );

  private:
    QWidget* createPage( const SavedAnalysis& analysis );

    Content content_;
};

#endif
