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


#include "analysisview.h"

#include <cmath>

#include <QDesktopServices>
#include <QHBoxLayout>
#include <QLabel>
#include <QMouseEvent>
#include <QPainter>
#include <QPushButton>
#include <QScrollBar>
#include <QUrl>
#include <QVBoxLayout>
#include <QWheelEvent>

//
// SequenceDiagramView
//

SequenceDiagramView::SequenceDiagramView( const SequenceDiagram& diagram,
        QWidget* parent ) : QAbstractScrollArea( parent ), diagram_( diagram )
{
    viewport()->setCursor( Qt::PointingHandCursor );
    viewport()->setToolTip( tr( "Click on a step to see it in the log, "
                "Ctrl+wheel to zoom" ) );
}

QSize SequenceDiagramView::sizeHint() const
{
    return diagram_.size().toSize() + QSize( 30, 30 );
}

void SequenceDiagramView::setZoom( double zoom )
{
    zoom_ = qBound( 0.3, zoom, 3.0 );
    updateScrollBars();
    viewport()->update();
}

void SequenceDiagramView::updateScrollBars()
{
    const QSizeF size = diagram_.size() * zoom_;
    const QSize view = viewport()->size();

    horizontalScrollBar()->setPageStep( view.width() );
    horizontalScrollBar()->setSingleStep( 30 );
    horizontalScrollBar()->setRange( 0,
            qMax( 0, static_cast<int>( std::ceil( size.width() ) ) - view.width() ) );
    verticalScrollBar()->setPageStep( view.height() );
    verticalScrollBar()->setSingleStep( 30 );
    verticalScrollBar()->setRange( 0,
            qMax( 0, static_cast<int>( std::ceil( size.height() ) ) - view.height() ) );
}

void SequenceDiagramView::paintEvent( QPaintEvent* )
{
    QPainter painter( viewport() );
    painter.setRenderHint( QPainter::Antialiasing );
    painter.fillRect( viewport()->rect(), Qt::white );

    const QPointF offset( horizontalScrollBar()->value(), verticalScrollBar()->value() );

    painter.save();
    painter.translate( -offset );
    painter.scale( zoom_, zoom_ );
    diagram_.paintBody( &painter, QRectF( offset / zoom_,
                QSizeF( viewport()->size() ) / zoom_ ) );
    painter.restore();

    painter.translate( -offset.x(), 0 );
    painter.scale( zoom_, zoom_ );
    diagram_.paintHeader( &painter );
}

void SequenceDiagramView::resizeEvent( QResizeEvent* )
{
    updateScrollBars();
}

void SequenceDiagramView::wheelEvent( QWheelEvent* event )
{
    if ( event->modifiers() & Qt::ControlModifier ) {
        if ( event->angleDelta().y() > 0 )
            zoomIn();
        else if ( event->angleDelta().y() < 0 )
            zoomOut();
        event->accept();
    }
    else {
        QAbstractScrollArea::wheelEvent( event );
    }
}

void SequenceDiagramView::mouseReleaseEvent( QMouseEvent* event )
{
    // (nothing below the header can be clicked through it)
    if ( event->button() != Qt::LeftButton
            || event->pos().y() < diagram_.headerHeight() * zoom_ )
        return;

    const int step = diagram_.stepAt(
            ( event->pos().y() + verticalScrollBar()->value() ) / zoom_ );
    if ( step >= 0 )
        emit stepClicked( step );
}

//
// ReportBrowser
//

ReportBrowser::ReportBrowser( const QString& html, QWidget* parent )
    : QTextBrowser( parent )
{
    setOpenLinks( false );
    // The colors of the report are made for a light background
    setStyleSheet( "QTextBrowser { background-color: white; color: #202428; }" );
    setHtml( html );
    connect( this, &QTextBrowser::anchorClicked, this, [this]( const QUrl& url ) {
        if ( url.scheme() == "line" )
            emit lineRequested( url.path().toLongLong() );
    } );
}

namespace {
    void addFolderButtons( QDialog* dialog, QHBoxLayout* buttons, const QString& directory )
    {
        auto path = new QLabel( directory );
        path->setTextInteractionFlags( Qt::TextSelectableByMouse );
        path->setSizePolicy( QSizePolicy::Ignored, QSizePolicy::Preferred );
        buttons->addWidget( path, 1 );

        auto open = new QPushButton( QObject::tr( "Open folder" ) );
        open->setAutoDefault( false );
        open->setEnabled( !directory.isEmpty() );
        QObject::connect( open, &QPushButton::clicked, dialog, [directory]() {
            QDesktopServices::openUrl( QUrl::fromLocalFile( directory ) );
        } );
        buttons->addWidget( open );

        auto close = new QPushButton( QObject::tr( "Close" ) );
        close->setAutoDefault( false );
        QObject::connect( close, SIGNAL( clicked() ), dialog, SLOT( close() ) );
        buttons->addWidget( close );
    }
}

//
// AnalysisWindow
//

AnalysisWindow::AnalysisWindow( Content content,
        std::shared_ptr<const AnalysisReport> report, const QString& directory,
        QWidget* parent ) : QDialog( parent ), report_( report )
{
    setAttribute( Qt::WA_DeleteOnClose );
    setWindowFlags( Qt::Window );
    setWindowTitle( ( content == Content::Diagram ? tr( "Sequence diagram" ) :
                tr( "Log steps" ) ) + " - " + report->name );

    auto buttons = new QHBoxLayout;
    auto layout = new QVBoxLayout;
    layout->addLayout( buttons );

    const auto add_button = [this, buttons]( const QString& text ) {
        auto button = new QPushButton( text );
        button->setAutoDefault( false );
        buttons->addWidget( button );
        return button;
    };

    if ( content == Content::Diagram ) {
        auto view = new SequenceDiagramView( SequenceDiagram(
                    report->timeline, report->occurrence, report->result ) );
        connect( add_button( "-" ), SIGNAL( clicked() ), view, SLOT( zoomOut() ) );
        connect( add_button( "100%" ), SIGNAL( clicked() ), view, SLOT( resetZoom() ) );
        connect( add_button( "+" ), SIGNAL( clicked() ), view, SLOT( zoomIn() ) );
        connect( view, &SequenceDiagramView::stepClicked, this, [this]( int step ) {
            // (only the log itself is displayed)
            for ( int index : report_->result.steps[step].entries ) {
                const UsbLogEntry& entry = report_->timeline.entries[index];
                if ( entry.file == 0 ) {
                    emit lineRequested( entry.line );
                    return;
                }
            }
        } );
        layout->addWidget( view, 1 );
    }
    else {
        auto browser = new ReportBrowser( report->toHtml( true ) );
        connect( browser, SIGNAL( lineRequested( qint64 ) ),
                this, SIGNAL( lineRequested( qint64 ) ) );
        layout->addWidget( browser, 1 );
    }

    addFolderButtons( this, buttons, directory );

    setLayout( layout );
    resize( 1200, 800 );
}

//
// RepetitionWindow
//

RepetitionWindow::RepetitionWindow( const RepetitionReport& report,
        const QString& directory, QWidget* parent ) : QDialog( parent )
{
    setAttribute( Qt::WA_DeleteOnClose );
    setWindowFlags( Qt::Window );
    setWindowTitle( tr( "Repetitions" ) );

    auto browser = new ReportBrowser( report.toHtml( true ) );
    connect( browser, SIGNAL( lineRequested( qint64 ) ),
            this, SIGNAL( lineRequested( qint64 ) ) );

    auto buttons = new QHBoxLayout;
    addFolderButtons( this, buttons, directory );
    auto layout = new QVBoxLayout;
    layout->addLayout( buttons );
    layout->addWidget( browser, 1 );
    setLayout( layout );
    resize( 1200, 800 );
}
