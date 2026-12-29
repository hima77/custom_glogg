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

#include <QAction>
#include <QComboBox>
#include <QDesktopServices>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QLabel>
#include <QMouseEvent>
#include <QPainter>
#include <QPushButton>
#include <QRadioButton>
#include <QScrollBar>
#include <QSet>
#include <QSignalBlocker>
#include <QSplitter>
#include <QStackedWidget>
#include <QTreeWidget>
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
        const QList<SavedAnalysis>& analyses, QWidget* parent )
    : QDialog( parent ), content_( content )
{
    setAttribute( Qt::WA_DeleteOnClose );
    setWindowFlags( Qt::Window );

    auto layout = new QVBoxLayout;
    auto pages = new QStackedWidget;
    // The pages are only created when they are needed
    const auto show_page = [this, analyses, pages]( int index ) {
        const QString name = "page" + QString::number( index );
        auto page = pages->findChild<QWidget*>( name, Qt::FindDirectChildrenOnly );
        if ( !page ) {
            page = createPage( analyses[index] );
            page->setObjectName( name );
            pages->addWidget( page );
        }
        pages->setCurrentWidget( page );
        setWindowTitle( ( content_ == Content::Diagram ? tr( "Sequence diagram" ) :
                    tr( "Log steps" ) ) + " - " + analyses[index].report->name );
    };

    if ( analyses.size() > 1 ) {
        auto box = new QComboBox;
        box->setObjectName( "analysisBox" );
        for ( int i = 0; i < analyses.size(); ++i ) {
            const AnalysisReport& report = *analyses[i].report;
            const auto& entries = report.timeline.entries;
            box->addItem( QString( "%1/%2   " ).arg( i + 1 ).arg( analyses.size() )
                    + entries[report.occurrence.first].fullTime() + " ~ "
                    + entries[report.occurrence.last].fullTime() + "   "
                    + report.occurrence.title );
        }
        connect( box, static_cast<void ( QComboBox::* )( int )>(
                    &QComboBox::currentIndexChanged ), this, show_page );
        layout->addWidget( box );
    }
    layout->addWidget( pages, 1 );
    show_page( 0 );

    setLayout( layout );
    resize( 1200, 800 );
}

QWidget* AnalysisWindow::createPage( const SavedAnalysis& analysis )
{
    const std::shared_ptr<const AnalysisReport> report = analysis.report;

    auto buttons = new QHBoxLayout;
    auto layout = new QVBoxLayout;
    layout->setContentsMargins( 0, 0, 0, 0 );
    layout->addLayout( buttons );

    const auto add_button = [buttons]( const QString& text ) {
        auto button = new QPushButton( text );
        button->setAutoDefault( false );
        buttons->addWidget( button );
        return button;
    };

    if ( content_ == Content::Diagram ) {
        auto view = new SequenceDiagramView( SequenceDiagram(
                    report->timeline, report->occurrence, report->result ) );
        connect( add_button( "-" ), SIGNAL( clicked() ), view, SLOT( zoomOut() ) );
        connect( add_button( "100%" ), SIGNAL( clicked() ), view, SLOT( resetZoom() ) );
        connect( add_button( "+" ), SIGNAL( clicked() ), view, SLOT( zoomIn() ) );
        connect( view, &SequenceDiagramView::stepClicked, this, [this, report]( int step ) {
            // (only the log itself is displayed)
            for ( int index : report->result.steps[step].entries ) {
                const UsbLogEntry& entry = report->timeline.entries[index];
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

    addFolderButtons( this, buttons, analysis.directory );

    auto page = new QWidget;
    page->setLayout( layout );
    return page;
}

//
// RepetitionWindow
//

namespace {
const int SORT_ROLE = Qt::UserRole;

class RepetitionRow : public QTreeWidgetItem
{
  public:
    using QTreeWidgetItem::QTreeWidgetItem;

    bool operator<( const QTreeWidgetItem& other ) const override
    {
        const int column = treeWidget()->header()->sortIndicatorSection();
        const QVariant value = data( column, SORT_ROLE );
        if ( value.isValid() )
            return value.toInt() < other.data( column, SORT_ROLE ).toInt();
        // (a converted time starts with this character)
        const auto key = [column]( const QTreeWidgetItem& item ) {
            return item.text( column ).remove( QChar( 0x2248 ) ); };
        return key( *this ) < key( other );
    }
};
}

RepetitionWindow::RepetitionWindow( const RepetitionReport& report,
        const QString& directory, QWidget* parent ) : QDialog( parent )
{
    setAttribute( Qt::WA_DeleteOnClose );
    setWindowFlags( Qt::Window );
    setWindowTitle( tr( "Repetitions - %1" ).arg( report.topic.name ) );

    auto browser = new ReportBrowser( report.toHtml( true ) );
    connect( browser, SIGNAL( lineRequested( qint64 ) ),
            this, SIGNAL( lineRequested( qint64 ) ) );

    // List of what can be displayed in the search results
    items_ = report.items();
    list_ = new QTreeWidget;
    list_->setObjectName( "repetitionList" );
    list_->setUniformRowHeights( true );
    list_->setSelectionMode( QAbstractItemView::ExtendedSelection );
    list_->setHeaderLabels( { "#", tr( "Lines" ), tr( "Times" ), tr( "Other file" ), tr( "Period" ),
            tr( "Modules" ), tr( "First line" ) } );
    for ( const RepetitionReport::Item& item : items_ ) {
        const int nb_lines = item.section.nbLines();
        auto row = new RepetitionRow( list_, { item.section.name, QString::number( nb_lines ),
                QString::number( item.count ), item.otherFiles.join( ", " ), item.period, item.title, item.patterns.value( 0 ) } );
        for ( int column = 0; column < list_->columnCount(); ++column )
            row->setToolTip( column, item.patterns.join( "\n" ) );
        row->setData( 0, SORT_ROLE, rows_.size() );
        row->setData( 1, SORT_ROLE, nb_lines );
        row->setData( 2, SORT_ROLE, item.count );
        rows_ << row;
        // The state of the row is the one of its children
        row->setFlags( row->flags() | Qt::ItemIsUserCheckable | Qt::ItemIsAutoTristate );
        for ( int i = 0; i < item.count; ++i ) {
            const LogSection& section = item.section;
            QStringList files;
            for ( const OtherFileLine& line : section.others[i] )
                if ( !files.contains( line.file ) )
                    files << line.file;
            auto cycle = new QTreeWidgetItem( row, {
                    QString( "%1/%2" ).arg( i + 1 ).arg( item.count ),
                    QString::number( section.cycles[i].size() + section.others[i].size() ),
                    QString(), files.join( ", " ), item.cyclePeriods[i], QString(),
                    item.cycleTexts[i] } );
            cycle->setToolTip( 6, item.cycleTexts[i] );
            cycle->setFlags( cycle->flags() | Qt::ItemIsUserCheckable );
            cycle->setCheckState( 0, Qt::Checked );
        }
    }
    for ( int column = 0; column < list_->columnCount() - 1; ++column )
        list_->resizeColumnToContents( column );
    // (for the children)
    list_->setColumnWidth( 0, qMax( list_->columnWidth( 0 ), list_->fontMetrics().height() * 7 ) );
    list_->setColumnWidth( 5, qMin( list_->columnWidth( 5 ), 400 ) );
    list_->setToolTip( tr( "Expand a row to choose only some of its repetitions" ) );

    list_->header()->setSectionsClickable( true );
    list_->header()->setSortIndicatorShown( true );
    list_->header()->setSortIndicator( 0, Qt::AscendingOrder );
    connect( list_->header(), &QHeaderView::sectionClicked, this,
            [this]( int column ) { sortBy( column ); } );

    auto check_action = new QAction( tr( "Check the selected rows" ), list_ );
    check_action->setObjectName( "repetitionCheck" );
    auto uncheck_action = new QAction( tr( "Uncheck the selected rows" ), list_ );
    uncheck_action->setObjectName( "repetitionUncheck" );
    auto only_action = new QAction( tr( "Check only the selected rows" ), list_ );
    only_action->setObjectName( "repetitionOnly" );
    connect( check_action, &QAction::triggered, this, [this] { checkSelected( true ); } );
    connect( uncheck_action, &QAction::triggered, this, [this] { checkSelected( false ); } );
    connect( only_action, &QAction::triggered, this, [this] {
        checkAll( false );
        checkSelected( true );
    } );
    list_->addActions( { check_action, uncheck_action, only_action } );
    list_->setContextMenuPolicy( Qt::ActionsContextMenu );

    auto all = new QPushButton( tr( "Check all" ) );
    all->setObjectName( "repetitionAll" );
    auto none = new QPushButton( tr( "Uncheck all" ) );
    none->setObjectName( "repetitionNone" );
    selectionLabel_ = new QLabel;
    selectionLabel_->setObjectName( "repetitionStatus" );
    auto keep = new QRadioButton( tr( "Keep the current results" ) );
    keep->setObjectName( "repetitionKeep" );
    keep->setToolTip( tr( "The lines which are already in the search results are not added twice" ) );
    auto replace = new QRadioButton( tr( "Clear them first" ) );
    replace->setObjectName( "repetitionReplace" );
    keep->setChecked( true );
    addButton_ = new QPushButton( tr( "Add to search results" ) );
    addButton_->setObjectName( "repetitionAdd" );
    for ( QPushButton* button : { all, none, addButton_ } )
        button->setAutoDefault( false );

    selectionTimer_.setSingleShot( true );
    connect( &selectionTimer_, &QTimer::timeout, this, [this] { updateSelection(); } );
    connect( list_, &QTreeWidget::itemChanged, this, [this] { selectionTimer_.start( 0 ); } );
    connect( all, &QPushButton::clicked, this, [this] { checkAll( true ); } );
    connect( none, &QPushButton::clicked, this, [this] { checkAll( false ); } );
    connect( addButton_, &QPushButton::clicked, this, [this, keep] {
        emit sectionsRequested( checkedSections(), keep->isChecked() );
        selectionLabel_->setText( tr( "Added to the search results" ) );
    } );

    auto list_buttons = new QHBoxLayout;
    list_buttons->addWidget( all );
    list_buttons->addWidget( none );
    list_buttons->addWidget( selectionLabel_, 1 );
    list_buttons->addWidget( keep );
    list_buttons->addWidget( replace );
    list_buttons->addWidget( addButton_ );
    auto list_layout = new QVBoxLayout;
    list_layout->setContentsMargins( 0, 0, 0, 0 );
    list_layout->addWidget( list_, 1 );
    list_layout->addLayout( list_buttons );
    auto list_pane = new QWidget;
    list_pane->setLayout( list_layout );

    auto splitter = new QSplitter( Qt::Vertical );
    splitter->setChildrenCollapsible( false );
    splitter->addWidget( list_pane );
    splitter->addWidget( browser );
    splitter->setStretchFactor( 0, 2 );
    splitter->setStretchFactor( 1, 3 );

    auto buttons = new QHBoxLayout;
    addFolderButtons( this, buttons, directory );
    auto layout = new QVBoxLayout;
    layout->addLayout( buttons );
    layout->addWidget( splitter, 1 );
    setLayout( layout );
    resize( 1200, 800 );
    updateSelection();
}

QList<LogSection> RepetitionWindow::checkedSections() const
{
    QList<LogSection> sections;
    for ( int i = 0; i < items_.size(); ++i ) {
        const QTreeWidgetItem* row = rows_[i];
        // The position of a cycle is kept, to display which one it is
        LogSection section = items_[i].section;
        for ( int cycle = 0; cycle < items_[i].count; ++cycle ) {
            if ( row->child( cycle )->checkState( 0 ) != Qt::Checked ) {
                section.cycles[cycle].clear();
                section.others[cycle].clear();
            }
        }
        if ( section.nbLines() > 0 )
            sections << section;
    }
    return sections;
}

void RepetitionWindow::sortBy( int column )
{
    // The largest numbers are the most interesting
    const Qt::SortOrder first_order =
        ( column == 1 || column == 2 ) ? Qt::DescendingOrder : Qt::AscendingOrder;
    const Qt::SortOrder order = ( column != sortColumn_ ) ? first_order :
        sortOrder_ == Qt::AscendingOrder ? Qt::DescendingOrder : Qt::AscendingOrder;
    sortColumn_ = column;
    sortOrder_ = order;
    list_->header()->setSortIndicator( column, order );
    // (the cycles stay in their order)
    list_->invisibleRootItem()->sortChildren( column, order );
}

void RepetitionWindow::updateSelection()
{
    // (a line can be in a group and in a repetition)
    QSet<qint64> lines;
    QSet<QString> other_lines;
    int nb_cycles = 0;
    const auto sections = checkedSections();
    for ( const LogSection& section : sections ) {
        for ( int i = 0; i < section.cycles.size(); ++i ) {
            nb_cycles += !section.cycles[i].isEmpty() || !section.others[i].isEmpty();
            for ( qint64 line : section.cycles[i] )
                lines << line;
            for ( const OtherFileLine& line : section.others[i] )
                other_lines << line.file + ":" + QString::number( line.line );
        }
    }

    const int nb_lines = lines.size() + other_lines.size();
    selectionLabel_->setText( tr( "%1 checked (%2 times), %3 lines" )
            .arg( sections.size() ).arg( nb_cycles ).arg( nb_lines )
            + ( other_lines.isEmpty() ? QString() :
                tr( " (%1 from another file)" ).arg( other_lines.size() ) ) );
    addButton_->setEnabled( nb_lines > 0 );
}

void RepetitionWindow::checkAll( bool checked )
{
    {
        const QSignalBlocker blocker( list_ );
        for ( int i = 0; i < items_.size(); ++i )
            rows_[i]->setCheckState( 0, checked ? Qt::Checked : Qt::Unchecked );
    }
    list_->viewport()->update();
    updateSelection();
}

void RepetitionWindow::checkSelected( bool checked )
{
    {
        const QSignalBlocker blocker( list_ );
        const Qt::CheckState state = checked ? Qt::Checked : Qt::Unchecked;
        for ( QTreeWidgetItem* row : list_->selectedItems() ) {
            // (the children of a selected row are included, unless some of them are
            // selected: they are more precise)
            bool child_selected = false;
            for ( int i = 0; i < row->childCount(); ++i )
                child_selected |= row->child( i )->isSelected();
            if ( !child_selected )
                row->setCheckState( 0, state );
        }
    }
    list_->viewport()->update();
    updateSelection();
}

//
// FaultWindow
//

FaultWindow::FaultWindow( const FaultReport& report, const QString& directory,
        QWidget* parent ) : QDialog( parent ), faults_( report.faults )
{
    setAttribute( Qt::WA_DeleteOnClose );
    setWindowFlags( Qt::Window );
    setWindowTitle( tr( "Faults" ) );

    list_ = new QTreeWidget;
    list_->setObjectName( "faultList" );
    list_->setRootIsDecorated( false );
    list_->setUniformRowHeights( true );
    list_->setSelectionMode( QAbstractItemView::ExtendedSelection );
    list_->setHeaderLabels( { "#", tr( "Type" ), tr( "Status" ), tr( "Time" ), tr( "Line" ),
            tr( "Times" ), tr( "Suspected modules" ), tr( "Problem" ) } );
    for ( int i = 0; i < faults_.size(); ++i ) {
        const Fault& fault = faults_[i];
        auto row = new QTreeWidgetItem( list_, { "F" + QString::number( i + 1 ), fault.kindName(),
                fault.certain ? tr( "Found" ) : tr( "Suspected" ), fault.timeText(),
                fault.file.isEmpty() ? QString::number( fault.line + 1 ) : fault.lineText(),
                QString::number( fault.count ),
                fault.modules.join( ", " ), fault.title } );
        row->setToolTip( 6, row->text( 6 ) );
        row->setToolTip( 7, fault.title );
    }
    for ( int column = 0; column < list_->columnCount() - 1; ++column )
        list_->resizeColumnToContents( column );
    list_->setColumnWidth( 4, qMin( list_->columnWidth( 4 ), 200 ) );
    list_->setColumnWidth( 6, qMin( list_->columnWidth( 6 ), 300 ) );

    auto browser = new ReportBrowser( QString() );
    browser->setObjectName( "faultText" );
    connect( browser, SIGNAL( lineRequested( qint64 ) ),
            this, SIGNAL( lineRequested( qint64 ) ) );
    connect( list_, &QTreeWidget::currentItemChanged, this,
            [this, browser]( QTreeWidgetItem* item ) {
        const int index = list_->indexOfTopLevelItem( item );
        if ( index >= 0 )
            browser->setHtml( "<html><head><style>" + reportStyle() + "</style></head><body>"
                    + FaultReport::toHtml( faults_[index], index + 1, true ) + "</body></html>" );
    } );
    connect( list_, &QTreeWidget::itemDoubleClicked, this, [this]( QTreeWidgetItem* item ) {
        const Fault& fault = faults_[list_->indexOfTopLevelItem( item )];
        // (only the log itself is displayed)
        if ( fault.file.isEmpty() )
            emit lineRequested( fault.line );
    } );
    list_->setToolTip( tr( "Double-click to see the line in the log" ) );

    auto explain = new QPushButton( tr( "Explain with AI" ) );
    explain->setObjectName( "faultExplain" );
    explain->setToolTip( tr( "Send the lines of this fault to the AI tool chosen in the AI panel" ) );
    auto add = new QPushButton( tr( "Add to search results" ) );
    add->setObjectName( "faultAdd" );
    add->setToolTip( tr( "Add the main lines of the selected faults" ) );
    for ( QPushButton* button : { explain, add } )
        button->setAutoDefault( false );
    statusLabel_ = new QLabel;
    statusLabel_->setObjectName( "faultStatus" );
    connect( explain, &QPushButton::clicked, this, [this] {
        const int index = list_->indexOfTopLevelItem( list_->currentItem() );
        if ( index >= 0 )
            emit explanationRequested( faults_[index] );
    } );
    connect( add, &QPushButton::clicked, this, [this] {
        QList<LogSection> sections;
        for ( int i = 0; i < faults_.size(); ++i ) {
            if ( !list_->topLevelItem( i )->isSelected() )
                continue;
            const Fault& fault = faults_[i];
            QList<qint64> lines;
            QList<OtherFileLine> others;
            for ( const auto& line : fault.keyLines ) {
                if ( !fault.file.isEmpty() )
                    others << OtherFileLine{ fault.file, line.first, line.second, fault.time };
                else if ( lines.isEmpty() || lines.last() != line.first )
                    lines << line.first;
            }
            sections << LogSection{ "F" + QString::number( i + 1 ), { lines }, { others } };
        }
        if ( sections.isEmpty() )
            return;
        emit sectionsRequested( sections, true );
        setStatus( tr( "Added to the search results" ) );
    } );

    auto list_buttons = new QHBoxLayout;
    list_buttons->addWidget( statusLabel_, 1 );
    list_buttons->addWidget( explain );
    list_buttons->addWidget( add );
    auto list_layout = new QVBoxLayout;
    list_layout->setContentsMargins( 0, 0, 0, 0 );
    list_layout->addWidget( list_, 1 );
    list_layout->addLayout( list_buttons );
    auto list_pane = new QWidget;
    list_pane->setLayout( list_layout );

    auto splitter = new QSplitter( Qt::Vertical );
    splitter->setChildrenCollapsible( false );
    splitter->addWidget( list_pane );
    splitter->addWidget( browser );
    splitter->setStretchFactor( 0, 1 );
    splitter->setStretchFactor( 1, 3 );

    auto buttons = new QHBoxLayout;
    addFolderButtons( this, buttons, directory );
    auto layout = new QVBoxLayout;
    layout->addLayout( buttons );
    layout->addWidget( splitter, 1 );
    setLayout( layout );
    resize( 1200, 800 );
    list_->setCurrentItem( list_->topLevelItem( 0 ) );
}

void FaultWindow::setStatus( const QString& text )
{
    statusLabel_->setText( text );
}
