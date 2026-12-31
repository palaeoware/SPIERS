/**
 * @file
 * Header: The icons of the editing modes, Undo and Redo, coloured for the theme
 *
 * All SPIERS code is released under the GNU General Public License.
 * See LICENSE.md files in the programme directory.
 *
 * All SPIERS code is Copyright 2008-2026 by Russell J. Garwood, Mark D. Sutton,
 * and Alan R.T. Spencer.
 *
 * This program is free software; you can redistribute it and/or modify
 * it under the terms of the GNU General Public License as published by
 * the Free Software Foundation; either version 3 of the License, or (at
 * your option) any later version. This program is distributed in the
 * hope that it will be useful, but WITHOUT ANY WARRANTY.
 */

#include "gui/widgets/actionicons.h"

#include <QImage>
#include <QPixmap>
#include <QString>

// Checked against the backgrounds in tests/editcore (TestEditing::actionIconsContrastWithTheme)
static constexpr QRgb CURVE_NODES_DARK = 0xFFFFFF;  /// The curve icon's nodes (white in the .bmp), dark theme
static constexpr QRgb CURVE_NODES_LIGHT = 0x000000; /// The curve icon's nodes, light theme
static constexpr QRgb LOCK_DARK = 0xB8B8FF;         /// The lock icon (dark blue in the .bmp), dark theme
static constexpr QRgb LOCK_LIGHT = 0x1F1F86;        /// The lock icon, light theme (as in the .bmp)
static constexpr QRgb MASK_DOTS = 0xFFFFFF;            /// The mask icon's dots, as in the .bmp (dark theme)
static constexpr QRgb MASK_DOTS_LIGHT = 0x4D4D4D;      /// The mask icon's dots, light theme
static constexpr QRgb MASK_GREEN_EDGE = 0x1A4605;      /// The mask icon's green outline, as in the .bmp
static constexpr QRgb MASK_GREEN_EDGE_DARK = 0xD4F7C4; /// The mask icon's green outline, dark theme
static constexpr QRgb MASK_GREEN_EDGE_LIGHT = 0x0F2A03; /// The mask icon's green outline, light theme
static constexpr QRgb MASK_GREEN_FILL = 0x4CCA0D;      /// The mask icon's green fill, as in the .bmp
static constexpr QRgb MASK_GREEN_FILL_DARK = 0x8EE06A; /// The mask icon's green fill, dark theme
static constexpr QRgb MASK_GREEN_FILL_LIGHT = 0x2A7010; /// The mask icon's green fill, light theme
static constexpr QRgb MASK_RED_EDGE = 0x3F0F18;        /// The mask icon's red outline, as in the .bmp (light theme)
static constexpr QRgb MASK_RED_EDGE_DARK = 0xFFD6DD;   /// The mask icon's red outline, dark theme
static constexpr QRgb MASK_RED_FILL = 0x861F32;        /// The mask icon's red fill, as in the .bmp (light theme)
static constexpr QRgb MASK_RED_FILL_DARK = 0xFF9AAA;   /// The mask icon's red fill, dark theme
static constexpr QRgb PLAIN_DARK = 0xCCCCCC;        /// One-colour icons, dark theme (as in the .bmp files)
static constexpr QRgb PLAIN_LIGHT = 0x333333;       /// One-colour icons, light theme

/**
 *
 * The resource path of an action's picture.
 *
 **/
static QString actionIconPath(ActionIcon icon)
{
    switch (icon)
    {
    case ActionIcon::Brighten:
        return QStringLiteral(":/icons/bulb.bmp");
    case ActionIcon::Segment:
        return QStringLiteral(":/icons/segment.bmp");
    case ActionIcon::Recalc:
        return QStringLiteral(":/icons/Recalc.bmp");
    case ActionIcon::Curve:
        return QStringLiteral(":/icons/Curves.bmp");
    case ActionIcon::Lock:
        return QStringLiteral(":/icons/Lock.bmp");
    case ActionIcon::Mask:
        return QStringLiteral(":/icons/Masks.bmp");
    case ActionIcon::Undo:
        return QStringLiteral(":/icons/undo.bmp");
    case ActionIcon::Redo:
        return QStringLiteral(":/icons/redo.bmp");
    }
    return QString();
}

/**
 *
 * The colour (without alpha) a pixel of an action's picture takes in a theme.
 *
 **/
static QRgb themedColour(ActionIcon icon, QRgb original, bool light)
{
    switch (icon)
    {
    case ActionIcon::Brighten:
    case ActionIcon::Segment:
    case ActionIcon::Recalc:
    case ActionIcon::Undo:
    case ActionIcon::Redo:
        return light ? PLAIN_LIGHT : PLAIN_DARK;
    case ActionIcon::Curve:
        if (original == CURVE_NODES_DARK)
        {
            return light ? CURVE_NODES_LIGHT : CURVE_NODES_DARK;
        }
        return light ? PLAIN_LIGHT : PLAIN_DARK;
    case ActionIcon::Lock:
        return light ? LOCK_LIGHT : LOCK_DARK;
    case ActionIcon::Mask:
        // Fills too: at 16 or 24 pixels the one-pixel outlines blend with them
        switch (original)
        {
        case MASK_RED_EDGE:
            return light ? MASK_RED_EDGE : MASK_RED_EDGE_DARK;
        case MASK_RED_FILL:
            return light ? MASK_RED_FILL : MASK_RED_FILL_DARK;
        case MASK_GREEN_EDGE:
            return light ? MASK_GREEN_EDGE_LIGHT : MASK_GREEN_EDGE_DARK;
        case MASK_GREEN_FILL:
            return light ? MASK_GREEN_FILL_LIGHT : MASK_GREEN_FILL_DARK;
        case MASK_DOTS:
            return light ? MASK_DOTS_LIGHT : MASK_DOTS;
        default:
            break;
        }
        return original;
    }
    return original;
}

QIcon themedActionIcon(ActionIcon icon, ThemeMode mode)
{
    const bool light = mode == ThemeMode::Light;
    QImage image = QImage(actionIconPath(icon)).convertToFormat(QImage::Format_ARGB32);
    for (int y = 0; y < image.height(); y++)
    {
        QRgb *line = reinterpret_cast<QRgb *>(image.scanLine(y));
        for (int x = 0; x < image.width(); x++)
        {
            const int alpha = qAlpha(line[x]);
            if (alpha == 0)
            {
                continue;
            }
            const QRgb colour = themedColour(icon, line[x] & 0xFFFFFF, light);
            line[x] = qRgba(qRed(colour), qGreen(colour), qBlue(colour), alpha);
        }
    }
    return QIcon(QPixmap::fromImage(image));
}
