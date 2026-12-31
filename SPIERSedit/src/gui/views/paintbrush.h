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
        Cube = 2,   /// 3D square brush: a cube, half-width size - 0.5, as deep as it is wide (see threeDBrushSection())
        Ball = 3    /// 3D round brush: a ball of radius size (see threeDBrushSection())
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
    void brushFlagRestart();
    void segment(int x, int y, int effect);
    void recalc(int x, int y, int segment, QVector<uchar> *sample, QByteArray *locks);
    /// True if the 3D brush of @p shape, centred offset slices away (in stretch units), still paints a pixel of
    /// that slice (half or more of the centre pixel inside its section)
    bool threeDBrushReaches(double offset, Shape shape) const;
    //more to follow!
    int pixelCount; //applies to all three lists above

private:
    QList <int> xPos;
    QList <int> yPos;
    QList <double> dist;
    QList <int> soft;
    int radius;
    QList <int> leftLinesY;
    QList <int> rightLinesY;
    QList <int> topLinesY;
    QList <int> bottomLinesY;
    QList <int> leftLinesX;
    QList <int> rightLinesX;
    QList <int> topLinesX;
    QList <int> bottomLinesX;
    int leftLinesCount;
    int rightLinesCount;
    int topLinesCount;
    int bottomLinesCount;
    bool restartFlag;
    QList <QGraphicsLineItem *> lineList;
    void threeDBrushPixels(QList <int> *pixelsX, QList <int> *pixelsY, int *pointCount, double offset, Shape shape);
    /// The 3D brush's section offset slices away, in working pixels (the disc's radius or the square's
    /// half-width); 0 or less outside the shape
    double threeDBrushSection(double offset, Shape shape) const;
    int segBuffer[256];

    void recalcForML(int x, int y, QByteArray *locks);
};


#endif // PAINTBRUSH_H
