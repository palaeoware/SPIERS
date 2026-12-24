/**
 * @file
 * Header: Paint Brush
 *
 * All SPIERS code is released under the GNU General Public License.
 * See LICENSE.md files in the programme directory.
 *
 * All SPIERS code is Copyright 2008-2026 by Mark D. Sutton, Russell J. Garwood,
 * and Alan R.T. Spencer.
 *
 * This program is free software; you can redistribute it and/or modify
 * it under the terms of the GNU General Public License as published by
 * the Free Software Foundation; either version 3 of the License, or (at
 * your option) any later version. This program is distributed in the
 * hope that it will be useful, but WITHOUT ANY WARRANTY.
 */

#ifndef PAINTBRUSH_H
#define PAINTBRUSH_H

#include <QList>
#include <QGraphicsLineItem>

/**
 * @brief The PaintBrush class
 */
class PaintBrush
{
public:
    /// The brush's shape. (The code used to pass these as plain ints 0 to 3.)
    enum class Shape
    {
        Square = 0, /// 2D square, 2 x size - 1 pixels across
        Round = 1,  /// 2D round: a disc
        Cube = 2,   /// 3D square brush; drawn as a ball, like Ball: a cube has never been implemented
        Ball = 3    /// 3D round brush: a ball, in mm (see threeDBrushSectionRadius())
    };
    /// The shape the brush settings ask for: square or round, 2D or 3D
    static Shape shapeFor(bool square, bool threeD);

    PaintBrush();
    ~PaintBrush();
    /// Set up the brush: @p size is the radius in working pixels; for a 3D shape, @p offset is the slice's
    /// distance from the brush centre (in stretch units), and the brush is that slice's section of the ball
    void resize(int size, Shape shape, double offset);
    bool draw(int x, int y);
    void brighten(int x, int y, int segment, int effect);
    void lock(int x, int y, int effect); //effect is true or false in this case
    void mask(int x, int y, int mask);
    void Brush_Flag_Restart();
    void segment(int x, int y, int effect);
    void recalc(int x, int y, int segment, QVector<uchar> *sample, QByteArray *locks);
    /// True if the 3D brush, centred offset slices away (in stretch units), still covers a pixel of that slice
    bool threeDBrushReaches(double offset) const;
    //more to follow!
    int PixelCount; //applies to all three lists above

private:
    QList <int> Xpos;
    QList <int> Ypos;
    QList <double> Dist;
    QList <int> Soft;
    int Radius;
    QList <int> LeftLinesY;
    QList <int> RightLinesY;
    QList <int> TopLinesY;
    QList <int> BottomLinesY;
    QList <int> LeftLinesX;
    QList <int> RightLinesX;
    QList <int> TopLinesX;
    QList <int> BottomLinesX;
    int LeftLinesCount, RightLinesCount, TopLinesCount, BottomLinesCount;
    bool RestartFlag;
    QList <QGraphicsLineItem *> LineList;
    void ThreeDBrushPixels(QList <int> *X, QList <int> *Y, int *PointCount, double offset, Shape shape);
    /// Radius in working pixels of the 3D brush's section offset slices away; 0 or less outside it
    double threeDBrushSectionRadius(double offset) const;
    int segBuffer[256];

    void recalcForML(int x, int y, QByteArray *locks);
};


#endif // PAINTBRUSH_H
