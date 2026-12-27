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


#include "timediffdialog.h"

#include <QApplication>
#include <QClipboard>
#include <QDialogButtonBox>
#include <QFontDatabase>
#include <QHeaderView>
#include <QImage>
#include <QLabel>
#include <QMimeData>
#include <QPainter>
#include <QPushButton>
#include <QTableWidget>
#include <QTextDocument>
#include <QVBoxLayout>

namespace {
    // More lines are not readable anyway
    const int MAX_ROWS = 5000;
    const int MAX_TEXT = 500;
    // In the image
    const int MAX_IMAGE_ROWS = 50;
    const int MAX_IMAGE_WIDTH = 1600;

    // Aligned with spaces, to be readable anywhere
    QString toText( const QString& total, const QStringList& details,
            const QList<QStringList>& table )
    {
        QVector<int> widths( table.first().size(), 0 );
        for ( const QStringList& cells : table )
            for ( int i = 0; i < cells.size(); ++i )
                widths[i] = qMax( widths[i], cells[i].size() );

        QString text = total + "\n" + details.join( '\n' ) + "\n\n";
        for ( const QStringList& cells : table ) {
            for ( int i = 0; i < cells.size() - 1; ++i )
                text += cells[i].rightJustified( widths[i] ) + "  ";
            text += cells.last() + "\n";
        }
        return text;
    }

    QString toHtml( const QString& total, const QStringList& details,
            const QList<QStringList>& table, int max_rows )
    {
        QString html = "<p><b><font size=\"5\">" + total.toHtmlEscaped() + "</font></b><br>"
            + details.join( '\n' ).toHtmlEscaped().replace( '\n', "<br>" ) + "</p>"
            "<table border=\"1\" cellspacing=\"0\" cellpadding=\"4\" "
            "style=\"border-collapse:collapse\">";
        // (the first row is the titles)
        for ( int row = 0; row < table.size() && row <= max_rows; ++row ) {
            const QStringList& cells = table[row];
            html += row == 0 ? "<tr bgcolor=\"#e0e0e0\">" : "<tr>";
            for ( int i = 0; i < cells.size(); ++i ) {
                const bool is_text = i == cells.size() - 1;
                // Keep the spaces of the log
                html += QString( is_text ? "<td>" : "<td align=\"right\" nowrap>" )
                    + "<font face=\"monospace\">" + cells[i].toHtmlEscaped()
                        .replace( "  ", "&nbsp; " ) + "</font></td>";
            }
            html += "</tr>";
        }
        html += "</table>";
        if ( table.size() - 1 > max_rows )
            html += "<p>" + TimeDiffDialog::tr( "%1 more lines" )
                .arg( table.size() - 1 - max_rows ) + "</p>";
        return html;
    }

    QImage toImage( const QString& html )
    {
        // Always dark on white, whatever the theme
        QTextDocument document;
        document.setDocumentMargin( 12 );
        document.setDefaultFont( QApplication::font() );
        document.setHtml( "<body style=\"color:#000000\">" + html + "</body>" );
        document.setTextWidth( qMin<qreal>( document.idealWidth(), MAX_IMAGE_WIDTH ) );

        // (sharper when it is zoomed)
        const int SCALE = 2;
        QImage image( document.size().toSize() * SCALE, QImage::Format_RGB32 );
        image.fill( Qt::white );
        QPainter painter( &image );
        painter.scale( SCALE, SCALE );
        document.drawContents( &painter );
        return image;
    }
}

TimeDiffDialog::TimeDiffDialog( const TimeDiff& diff,
        const std::function<Line( int )>& get_line, QWidget* parent )
    : QDialog( parent )
{
    setObjectName( "timeDiffDialog" );
    setWindowTitle( tr( "Diff time" ) );

    const auto& rows = diff.rows();
    const auto time_text = [&diff]( const LineTime& time ) {
        return diff.isKernelClock() ? QString( "[%1]" ).arg( time.kernel, 0, 'f', 6 ) :
            ( time.converted ? QString( QChar( 0x2248 ) ) : QString() ) + time.toString();
    };

    auto total = new QLabel( rows.last().fromFirst.toString() );
    total->setObjectName( "timeDiffTotal" );
    total->setTextInteractionFlags( Qt::TextSelectableByMouse );
    QFont font = total->font();
    font.setPointSizeF( font.pointSizeF() * 1.8 );
    font.setBold( true );
    total->setFont( font );

    QStringList details( tr( "Line %1 (%2) to line %3 (%4)" )
            .arg( get_line( rows.first().index ).number )
            .arg( time_text( rows.first().time ) )
            .arg( get_line( rows.last().index ).number )
            .arg( time_text( rows.last().time ) ) );
    if ( diff.isKernelClock() )
        details << tr( "Clock of the kernel: the time when the device was suspended is not included." );
    if ( diff.nbUnknown() > 0 )
        details << tr( "%1 selected line(s) without a known time ignored." ).arg( diff.nbUnknown() );
    if ( rows.size() > MAX_ROWS )
        details << tr( "Only the first %1 lines are listed." ).arg( MAX_ROWS );
    auto details_label = new QLabel( details.join( "\n" ) );
    details_label->setObjectName( "timeDiffDetails" );
    details_label->setTextInteractionFlags( Qt::TextSelectableByMouse );

    const QStringList titles = { tr( "Line" ), tr( "Time" ), tr( "From previous" ),
        tr( "From first" ), tr( "Text" ) };
    const int nb_rows = qMin( rows.size(), MAX_ROWS );
    auto table = new QTableWidget( nb_rows, titles.size() );
    table->setObjectName( "timeDiffTable" );
    table->setHorizontalHeaderLabels( titles );
    table->verticalHeader()->hide();
    table->setEditTriggers( QAbstractItemView::NoEditTriggers );
    table->setSelectionBehavior( QAbstractItemView::SelectRows );
    table->setWordWrap( false );
    table->setFont( QFontDatabase::systemFont( QFontDatabase::FixedFont ) );

    QList<QStringList> copied = { titles };
    for ( int i = 0; i < nb_rows; ++i ) {
        const Line line = get_line( rows[i].index );
        const QStringList cells = { QString::number( line.number ), time_text( rows[i].time ),
            i > 0 ? rows[i].fromPrevious.toString() : QString(),
            i > 0 ? rows[i].fromFirst.toString() : QString(), line.text };
        copied << cells;
        for ( int j = 0; j < cells.size(); ++j ) {
            auto item = new QTableWidgetItem( cells[j].left( MAX_TEXT ) );
            if ( j < cells.size() - 1 )
                item->setTextAlignment( Qt::AlignRight | Qt::AlignVCenter );
            table->setItem( i, j, item );
        }
    }
    table->resizeColumnsToContents();
    table->horizontalHeader()->setStretchLastSection( true );

    auto buttons = new QDialogButtonBox( QDialogButtonBox::Close );
    auto status = new QLabel;
    status->setObjectName( "timeDiffStatus" );
    const QString total_text = total->text();

    // The application where it is pasted chooses between the text and the table
    auto copy = buttons->addButton( tr( "&Copy" ), QDialogButtonBox::ActionRole );
    copy->setObjectName( "timeDiffCopy" );
    copy->setShortcut( QKeySequence::Copy );
    copy->setToolTip( tr( "Copy as text, or as a table for the applications supporting it" ) );
    connect( copy, &QPushButton::clicked, this, [=] {
        auto data = new QMimeData;
        data->setText( toText( total_text, details, copied ) );
        data->setHtml( toHtml( total_text, details, copied, MAX_ROWS ) );
        QApplication::clipboard()->setMimeData( data );
        status->setText( tr( "Copied" ) );
    } );

    // Separate, as some applications would always prefer the image
    auto copy_image = buttons->addButton( tr( "Copy &image" ), QDialogButtonBox::ActionRole );
    copy_image->setObjectName( "timeDiffCopyImage" );
    copy_image->setToolTip( tr( "Copy as an image, to paste it in a messenger" ) );
    connect( copy_image, &QPushButton::clicked, this, [=] {
        QApplication::clipboard()->setImage(
                toImage( toHtml( total_text, details, copied, MAX_IMAGE_ROWS ) ) );
        status->setText( tr( "Image copied" ) );
    } );
    connect( buttons, &QDialogButtonBox::rejected, this, &QDialog::reject );

    auto layout = new QVBoxLayout( this );
    layout->addWidget( total );
    layout->addWidget( details_label );
    layout->addWidget( table );
    auto bottom_layout = new QHBoxLayout;
    bottom_layout->addWidget( status );
    bottom_layout->addWidget( buttons, 1 );
    layout->addLayout( bottom_layout );
    resize( 1000, qBound( 260, 200 + 26 * nb_rows, 600 ) );
}
