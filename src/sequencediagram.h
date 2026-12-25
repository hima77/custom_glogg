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


#ifndef SEQUENCEDIAGRAM_H
#define SEQUENCEDIAGRAM_H

#include <QByteArray>
#include <QColor>
#include <QList>
#include <QPolygonF>
#include <QRectF>
#include <QSizeF>
#include <QString>

#include "usbanalysis.h"

class QPainter;

// Sequence diagram of an analysis. The layout is done once, and then used for
// both the screen and the SVG file.
class SequenceDiagram
{
  public:
    SequenceDiagram( const UsbTimeline& timeline,
            const UsbAnalysis::Occurrence& occurrence,
            const UsbAnalysis::Result& result );

    QSizeF size() const { return size_; }
    // The top of the diagram is the name of the lanes
    qreal headerHeight() const { return headerHeight_; }

    void paintHeader( QPainter* painter ) const;
    // Only what is visible in the passed rectangle
    void paintBody( QPainter* painter, const QRectF& visible ) const;

    // Index of the step at this height, -1 if there is none
    int stepAt( qreal y ) const;

    QByteArray toSvg() const;

    // The same diagram for Mermaid
    static QString toMermaid( const UsbTimeline& timeline,
            const UsbAnalysis::Result& result );

  private:
    struct Shape {
        enum Type { Line, Box, Polygon, Text } type;
        QRectF rect;        // Line: from top left to bottom right
        QColor color;
        QColor fill;
        bool dashed;
        bool bold;
        QPolygonF polygon;
        QString text;       // a single line, centered in rect
    };

    // Frame around the steps which are repeated, with the number of times. Returns
    // the new bottom of the last step.
    qreal addRepetitions( QList<Shape>* shapes,
            const UsbAnalysis::Result& result, int step, const QList<qreal>& tops,
            qreal bottom );
    void addText( QList<Shape>* shapes, const QRectF& rect, const QStringList& lines,
            const QColor& color, bool bold );
    static void paint( QPainter* painter, const Shape& shape );
    static QString toSvg( const Shape& shape );

    QList<Shape> header_;
    QList<Shape> body_;
    // Bottom of each step
    QList<qreal> stepBottoms_;
    QSizeF size_;
    qreal headerHeight_ = 0;
};

#endif
