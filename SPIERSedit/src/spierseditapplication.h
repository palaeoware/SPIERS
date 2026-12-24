/**
 * @file
 * Header: SPIERSedit Application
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

#ifndef SPIERSEDITAPPLICATION_H
#define SPIERSEDITAPPLICATION_H

#ifdef __APPLE__

#include <QApplication>
#include <QString>
#include <QEvent>
#include <QKeyEvent>

class SpiersEditApplication : public QApplication
{
    Q_OBJECT
public:
    /**
     * @brief SpiersEditApplication
     * @param argc
     * @param argv
     */
    SpiersEditApplication(int &argc, char *argv[]);

    /**
     * @brief Override of the main event function
     * @note This only does stuff on macOS, all other OS just pass the QEvent to the application.
     * @return
     */
    bool event(QEvent *) override;

    /**
     * @brief Flag to ignore subsequent FileOpenEvent
     * @note This is a macOS only flag
     */
    bool ignoreFileOpenEvent;

    /**
     * @brief Flag stating if a file name has been recieved
     * @note This is a macOS only flag
     */
    bool hasReceivedFileName;

    /**
     * @brief Holds the received file name to open
     * @note This is a macOS only flag
     */
    QString receivedFileName;
};

#endif

#endif // SPIERSEDITAPPLICATION_H
