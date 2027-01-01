/**
 * @file
 * Header: Main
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

#ifndef MAIN_H
#define MAIN_H

#include <QApplication>
#include <QString>
#include <QEvent>
#include <QKeyEvent>

class MainWindow;

class main : public QApplication
{
    Q_OBJECT
public:
    main(int &argc, char *argv[]);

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

    /**
     * @brief The file to open at start, from the command line or a FileOpen event
     * @note This is a macOS only value
     */
    QString fname;

    /**
     * @brief The window, once made: a file opened later starts another copy if it has a file
     * @note This is a macOS only value
     */
    MainWindow *window = nullptr;
};

#endif // MAIN_H
