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


#include "sequencediagram.h"

#include <QFont>
#include <QFontMetricsF>
#include <QPainter>
#include <QPen>
#include <QTextLayout>

#include "analysisreport.h"

using UsbAnalysis::Step;

namespace {
    const qreal MARGIN = 10;
    const qreal TIME_WIDTH = 120;
    const qreal LANE_WIDTH = 190;
    const qreal PADDING = 6;
    const int FONT_SIZE = 12;       // px

    QFont diagramFont( bool bold )
    {
        QFont font( "sans-serif" );
        font.setStyleHint( QFont::SansSerif );
        font.setPixelSize( FONT_SIZE );
        font.setBold( bold );
        return font;
    }

    qreal lineHeight()
    {
        return QFontMetricsF( diagramFont( false ) ).height();
    }

    QStringList wrap( const QString& text, qreal width, bool bold )
    {
        QTextLayout layout( text, diagramFont( bold ) );
        QTextOption option;
        option.setWrapMode( QTextOption::WrapAtWordBoundaryOrAnywhere );
        layout.setTextOption( option );

        QStringList lines;
        layout.beginLayout();
        for ( QTextLine line = layout.createLine(); line.isValid();
                line = layout.createLine() ) {
            line.setLineWidth( width );
            lines << text.mid( line.textStart(), line.textLength() ).trimmed();
        }
        layout.endLayout();
        return lines;
    }

    QColor layerColor( const QString& layer )
    {
        if ( layer == "Driver" )
            return QColor( 0xd6, 0xe8, 0xfa );
        if ( layer == "USB HAL" )
            return QColor( 0xfd, 0xe8, 0xc8 );
        if ( layer == "USB Framework" )
            return QColor( 0xd9, 0xf0, 0xd6 );
        if ( layer == "Native" )
            return QColor( 0xe9, 0xe3, 0xf5 );
        return QColor( 0xec, 0xec, 0xec );
    }

    const QColor INK( 0x20, 0x24, 0x28 );
    const QColor GREY( 0x80, 0x86, 0x8c );
    const QColor LIFELINE( 0xb4, 0xba, 0xc0 );
    const QColor ARROW( 0x1f, 0x5f, 0xa8 );
    const QColor SEPARATOR( 0xee, 0xf0, 0xf2 );
    const QColor REPEAT( 0xc0, 0x5a, 0x10 );
    const QColor NOTE( 0xff, 0xf8, 0xd8 );

    // Steps which are in the repetition: the ones of the first cycle for a
    // connection, as many modules are involved. Empty range if there is none.
    QPair<int, int> repeatedSteps( const UsbAnalysis::Result& result, int repetition )
    {
        const Repetition& r = result.repetitions[repetition];
        QPair<int, int> range( -1, -2 );
        for ( int i = 0; i < result.steps.size(); ++i ) {
            const int entry = result.steps[i].entries.first();
            if ( r.kind == Repetition::Connection ?
                    entry >= r.first() && entry < r.cycles[1].first() :
                    result.steps[i].repetition == repetition ) {
                if ( range.first < 0 )
                    range.first = i;
                range.second = i;
            }
        }
        return range;
    }

    QString repetitionLabel( const Repetition& r )
    {
        return QString::fromUtf8( "반복 ×%1, 평균 %2" ).arg( r.count() )
            .arg( durationText( r.mean ) );
    }
}

SequenceDiagram::SequenceDiagram( const UsbTimeline& timeline,
        const UsbAnalysis::Occurrence& occurrence,
        const UsbAnalysis::Result& result )
{
    const qreal line_height = lineHeight();
    const int nb_lanes = result.lanes.size();
    const qreal width = 2 * MARGIN + TIME_WIDTH + nb_lanes * LANE_WIDTH;

    const auto lane_left = []( int lane ) {
        return MARGIN + TIME_WIDTH + lane * LANE_WIDTH;
    };

    // Lanes with their layer above
    const qreal layer_height = line_height + 4;
    const qreal title_height = 3 * line_height + 2 * PADDING;
    headerHeight_ = MARGIN + layer_height + title_height + PADDING;

    for ( int i = 0; i < nb_lanes; ) {
        const UsbLane* lane = UsbLanes::find( result.lanes[i] );
        int end = i + 1;
        while ( end < nb_lanes && UsbLanes::find( result.lanes[end] )->layer == lane->layer )
            ++end;
        const QRectF rect( lane_left( i ) + 2, MARGIN,
                ( end - i ) * LANE_WIDTH - 4, layer_height );
        header_ << Shape{ Shape::Box, rect, layerColor( lane->layer ),
            layerColor( lane->layer ), false, false, {}, {} };
        addText( &header_, rect, { lane->layer }, INK, true );
        i = end;
    }

    for ( int i = 0; i < nb_lanes; ++i ) {
        const UsbLane* lane = UsbLanes::find( result.lanes[i] );

        // Say why a mandatory lane is empty
        bool used = false;
        for ( const Step& step : result.steps )
            used |= ( step.lane == lane->id || step.from == lane->id
                    || step.to == lane->id );
        bool logged = false;
        for ( int j = occurrence.first; j <= occurrence.last; ++j )
            logged |= ( timeline.entries[j].lane == lane->id );

        const QRectF rect( lane_left( i ) + 6, MARGIN + layer_height + 2,
                LANE_WIDTH - 12, title_height - 2 );
        header_ << Shape{ Shape::Box, rect, used ? INK : LIFELINE, Qt::white,
            false, false, {}, {} };
        QStringList lines = wrap( lane->title, rect.width() - 2 * PADDING, true );
        if ( !used )
            lines << QString::fromUtf8( logged ? "(관련 단계 없음)" : "(로그 없음)" );
        else if ( !logged )
            // Only deduced from the log of the other modules
            lines << QString::fromUtf8( "(로그 없음, 추정)" );
        addText( &header_, rect, lines, used ? INK : GREY, used );
    }

    // Steps
    qreal y = headerHeight_ + PADDING;
    QList<Shape> steps;
    QList<qreal> tops;
    for ( const Step& step : result.steps ) {
        const int from = result.lanes.indexOf( step.from );
        const int to = result.lanes.indexOf( step.to );
        const int left = qMin( from, to );
        const bool internal = ( from == to );

        const qreal label_left = internal ? lane_left( from ) + 8 :
            lane_left( left ) + LANE_WIDTH / 2 + PADDING;
        const qreal label_width = internal ? LANE_WIDTH - 16 :
            qAbs( to - from ) * LANE_WIDTH - 2 * PADDING;
        const QStringList label = wrap( step.label,
                label_width - ( internal ? 2 * PADDING : 0 ), false );
        const qreal label_height = label.size() * line_height;

        const qreal top = y + PADDING;
        tops << y;
        qreal bottom;
        if ( internal ) {
            const QRectF rect( label_left, top, label_width, label_height + PADDING );
            steps << Shape{ Shape::Box, rect, LIFELINE, NOTE, false, false, {}, {} };
            addText( &steps, rect, label, INK, false );
            bottom = rect.bottom();
        }
        else {
            const QRectF rect( label_left, top, label_width, label_height );
            // Hide the lifelines behind the text
            qreal text_width = 0;
            const QFontMetricsF metrics( diagramFont( false ) );
            for ( const QString& line : label )
                text_width = qMax( text_width, metrics.boundingRect( line ).width() + 6 );
            steps << Shape{ Shape::Box, QRectF( rect.center().x() - text_width / 2, top,
                    text_width, label_height ), Qt::white, Qt::white, false, false, {}, {} };
            addText( &steps, rect, label, INK, false );

            bottom = rect.bottom() + PADDING;
            const qreal x1 = lane_left( from ) + LANE_WIDTH / 2;
            const qreal x2 = lane_left( to ) + LANE_WIDTH / 2;
            const qreal head = ( x2 > x1 ) ? -8 : 8;
            steps << Shape{ Shape::Line,
                QRectF( QPointF( x1, bottom ), QPointF( x2 + head, bottom ) ),
                ARROW, {}, false, false, {}, {} };
            steps << Shape{ Shape::Polygon, {}, ARROW, ARROW, false, false,
                QPolygonF( { { x2, bottom }, { x2 + head, bottom - 4 },
                        { x2 + head, bottom + 4 } } ), {} };
        }

        addText( &steps, QRectF( MARGIN, top, TIME_WIDTH - PADDING, line_height + PADDING ),
                { timeline.entries[step.entries.first()].displayTime() }, GREY, false );

        y = addRepetitions( &steps, result, tops.size() - 1, tops, bottom ) + PADDING;
        stepBottoms_ << y;
        steps << Shape{ Shape::Line, QRectF( QPointF( MARGIN, y ),
                QPointF( width - MARGIN, y ) ), SEPARATOR, {}, false, false, {}, {} };
    }

    size_ = QSizeF( width, y + MARGIN );

    for ( int i = 0; i < nb_lanes; ++i ) {
        const qreal x = lane_left( i ) + LANE_WIDTH / 2;
        body_ << Shape{ Shape::Line, QRectF( QPointF( x, headerHeight_ - PADDING ),
                QPointF( x, size_.height() - MARGIN ) ), LIFELINE, {}, true, false, {}, {} };
    }
    body_ << steps;
}

qreal SequenceDiagram::addRepetitions( QList<Shape>* shapes,
        const UsbAnalysis::Result& result, int step, const QList<qreal>& tops,
        qreal bottom )
{
    for ( int i = 0; i < result.repetitions.size(); ++i ) {
        const QPair<int, int> range = repeatedSteps( result, i );
        if ( range.second != step )
            continue;

        // Only the lane concerned, as the other modules do something else
        const Repetition& r = result.repetitions[i];
        const int lane = result.lanes.indexOf( r.lane );
        const bool all = ( lane < 0 );
        const qreal left = MARGIN + TIME_WIDTH + ( all ? 0 : lane * LANE_WIDTH ) + 3;
        const qreal width = ( all ? result.lanes.size() * LANE_WIDTH : LANE_WIDTH ) - 6;

        const QRectF label( left, bottom + PADDING / 2, width, lineHeight() );
        *shapes << Shape{ Shape::Box, label, REPEAT, REPEAT, false, false, {}, {} };
        addText( shapes, label, { ( all ? QString::fromUtf8( "연결 " ) : QString() )
                + repetitionLabel( r ) }, Qt::white, true );
        bottom = label.bottom();
        *shapes << Shape{ Shape::Box, QRectF( QPointF( left, tops[range.first] + 2 ),
                QPointF( left + width, bottom ) ), REPEAT, {}, true, false, {}, {} };
    }
    return bottom;
}

void SequenceDiagram::addText( QList<Shape>* shapes, const QRectF& rect,
        const QStringList& lines, const QColor& color, bool bold )
{
    const qreal line_height = lineHeight();
    qreal y = rect.center().y() - lines.size() * line_height / 2;
    for ( const QString& line : lines ) {
        *shapes << Shape{ Shape::Text, QRectF( rect.left(), y, rect.width(), line_height ),
            color, {}, false, bold, {}, line };
        y += line_height;
    }
}

int SequenceDiagram::stepAt( qreal y ) const
{
    if ( y < headerHeight_ )
        return -1;
    for ( int i = 0; i < stepBottoms_.size(); ++i )
        if ( y < stepBottoms_[i] )
            return i;
    return -1;
}

//
// Screen
//

void SequenceDiagram::paint( QPainter* painter, const Shape& shape )
{
    painter->setPen( QPen( shape.color, 1, shape.dashed ? Qt::DashLine : Qt::SolidLine ) );
    painter->setBrush( shape.fill.isValid() ? QBrush( shape.fill ) : Qt::NoBrush );

    switch ( shape.type ) {
        case Shape::Line:
            painter->drawLine( shape.rect.topLeft(), shape.rect.bottomRight() );
            break;
        case Shape::Box:
            painter->drawRect( shape.rect );
            break;
        case Shape::Polygon:
            painter->drawPolygon( shape.polygon );
            break;
        case Shape::Text:
            painter->setFont( diagramFont( shape.bold ) );
            painter->drawText( shape.rect,
                    Qt::AlignCenter | Qt::TextSingleLine | Qt::TextDontClip, shape.text );
            break;
    }
}

void SequenceDiagram::paintHeader( QPainter* painter ) const
{
    painter->fillRect( QRectF( 0, 0, size_.width(), headerHeight_ ), Qt::white );
    for ( const Shape& shape : header_ )
        paint( painter, shape );
}

void SequenceDiagram::paintBody( QPainter* painter, const QRectF& visible ) const
{
    painter->fillRect( visible, Qt::white );
    for ( const Shape& shape : body_ ) {
        // (lines have an empty rectangle, so intersects() cannot be used)
        const QRectF rect = shape.type == Shape::Polygon ?
            shape.polygon.boundingRect() : shape.rect.normalized();
        if ( rect.bottom() >= visible.top() && rect.top() <= visible.bottom() )
            paint( painter, shape );
    }
}

//
// Files
//

QString SequenceDiagram::toSvg( const Shape& shape )
{
    const auto n = []( qreal value ) { return QString::number( value, 'f', 1 ); };
    const QString fill = shape.fill.isValid() ? shape.fill.name() : "none";
    const QRectF& r = shape.rect;

    switch ( shape.type ) {
        case Shape::Line:
            return "<line x1=\"" + n( r.left() ) + "\" y1=\"" + n( r.top() )
                + "\" x2=\"" + n( r.right() ) + "\" y2=\"" + n( r.bottom() )
                + "\" stroke=\"" + shape.color.name() + "\""
                + ( shape.dashed ? " stroke-dasharray=\"4 3\"" : "" ) + "/>\n";
        case Shape::Box:
            return "<rect x=\"" + n( r.left() ) + "\" y=\"" + n( r.top() )
                + "\" width=\"" + n( r.width() ) + "\" height=\"" + n( r.height() )
                + "\" stroke=\"" + shape.color.name() + "\" fill=\"" + fill + "\""
                + ( shape.dashed ? " stroke-dasharray=\"4 3\"" : "" ) + "/>\n";
        case Shape::Polygon: {
            QStringList points;
            for ( const QPointF& p : shape.polygon )
                points << n( p.x() ) + "," + n( p.y() );
            return "<polygon points=\"" + points.join( ' ' ) + "\" fill=\"" + fill + "\"/>\n";
        }
        case Shape::Text: {
            // Control characters are not allowed in XML
            QString text;
            for ( QChar c : shape.text )
                text += ( c < QChar( 0x20 ) ) ? QChar( ' ' ) : c;
            return "<text x=\"" + n( r.center().x() ) + "\" y=\""
                + n( r.center().y() + FONT_SIZE * 0.35 )
                + "\" fill=\"" + shape.color.name() + "\""
                + ( shape.bold ? " font-weight=\"bold\"" : "" ) + ">"
                + text.toHtmlEscaped() + "</text>\n";
        }
    }
    return QString();
}

QByteArray SequenceDiagram::toSvg() const
{
    const QString w = QString::number( size_.width(), 'f', 0 );
    const QString h = QString::number( size_.height(), 'f', 0 );

    QString svg = "<?xml version=\"1.0\" encoding=\"UTF-8\"?>\n"
        "<svg xmlns=\"http://www.w3.org/2000/svg\" width=\"" + w + "\" height=\"" + h
        + "\" viewBox=\"0 0 " + w + " " + h + "\" font-family=\"'Noto Sans KR', "
        "'Malgun Gothic', sans-serif\" font-size=\"" + QString::number( FONT_SIZE )
        + "\" text-anchor=\"middle\">\n"
        "<rect width=\"100%\" height=\"100%\" fill=\"#ffffff\"/>\n";
    for ( const Shape& shape : header_ + body_ )
        svg += toSvg( shape );

    return ( svg + "</svg>\n" ).toUtf8();
}

QString SequenceDiagram::toMermaid( const UsbTimeline& timeline,
        const UsbAnalysis::Result& result )
{
    const auto escape = []( const QString& text ) {
        QString escaped;
        for ( QChar c : text.simplified() ) {
            if ( QString( "#;<>&\"%{}" ).contains( c ) )
                escaped += "#" + QString::number( c.unicode() ) + ";";
            else
                escaped += c;
        }
        return escaped;
    };

    QString text = "sequenceDiagram\n";
    for ( const QString& id : result.lanes )
        text += "    participant " + id + " as "
            + escape( UsbLanes::find( id )->title ) + "\n";
    for ( int i = 0; i < result.steps.size(); ++i ) {
        const Step& step = result.steps[i];
        const QString label =
            timeline.entries[step.entries.first()].displayTime() + " " + escape( step.label );
        text += ( step.from == step.to ) ?
            "    Note over " + step.from + ": " + label + "\n" :
            "    " + step.from + "->>" + step.to + ": " + label + "\n";
        for ( int j = 0; j < result.repetitions.size(); ++j ) {
            const Repetition& r = result.repetitions[j];
            if ( repeatedSteps( result, j ).second == i )
                text += "    Note over " + ( r.kind == Repetition::Connection
                        || !result.lanes.contains( r.lane ) ?
                        result.lanes.first() + "," + result.lanes.last() : r.lane )
                    + ": " + escape( repetitionLabel( r ) ) + "\n";
        }
    }
    return text;
}
