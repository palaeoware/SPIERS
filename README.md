# SPIERS Software

Coded by:

 - Mark Sutton (m.sutton@imperial.ac.uk)
 - Russell J. Garwood (russell.garwood@gmail.com)
 - Alan R.T. Spencer (alan.spencer@imperial.ac.uk)

<p align="center">
  <img width="250" height="250" src="./resources/palaeoware_logo_square.png">
</p>

______

## Relevant references:
<b>Sutton, M.D., Garwood, R.J., Siveter, D.J. &amp; Siveter, D.J.</b> 2012. Spiers and VAXML; A software toolkit for tomographic visualisation, and a format for virtual specimen interchange. <a href="http://palaeo-electronica.org/content/issue-2-2012-technical-articles/226-virtual-palaeontology-toolkit"><i>Palaeontologia Electronica</i> 15(2): 15.2.5T</a>

_____


CONTENTS:

1. Copyright and Licence
2. Introduction
3. Installation
4. Minimum Requirements
5. Documentation
6. Contributing to the code
7. Bug reporting and feature requests

_____

## 1. Copyright and Licence

All SPIERS code is released under the GNU General Public License. See LICENSE.md files in the programme directories.

This program is free software; you can redistribute it and/or modify it under the terms of the GNU General Public License as published by the Free Software Foundation; either version 3 of the License, or (at your option) any later version. This program is distributed in the hope that it will be useful, but **without any warranty**.

_____

## 2. Introduction

SPIERS (Serial Palaeontological Image Editing and Rendering System) is a package of three programs for the reconstruction and analysis of tomographic (serial image) datasets, such as those obtained from serial-grinding of specimens, or from CT scanning. More details are available in the documentation for each program.
______

## 3. Installation

SPIERS may be compiled using QT from the source code or installed from the binary releases on our [GitHub](https://github.com/palaeoware).

### Compiling from source

#### Windows 10/11 64-bit - Qt Creator + Qt 6.x and OpenCV 4.x using MSVC 2022 (64-bit)

1. Install Visual Studio 2022 (the free Community edition is fine) with the **Desktop development with C++** workload: https://visualstudio.microsoft.com/

2. Install Qt 6 and Qt Creator with the Qt Online Installer: https://www.qt.io/download-qt-installer
  - Under Qt, pick a Qt 6 version (6.5 or later; SPIERS is developed with Qt 6.12) and tick its **MSVC 2022 64-bit** component.
  - The Qt modules SPIERS needs (Core, GUI, Widgets, Network, OpenGL, OpenGL Widgets, Concurrent and XML) are all part of the default install.

3. SPIERSedit requires OpenCV (for its machine-learning tools). Download the Windows release of OpenCV 4.x from https://opencv.org/releases/ and run it to extract it, for example to `C:\opencv`, so that `C:\opencv\opencv\build\include` exists.
  - The build finds OpenCV by itself in `C:\opencv\opencv`, `C:\opencv`, `C:\tools\opencv`, `C:\local\opencv`, or an `opencv` folder in your Downloads or Documents folder.
  - If you put it anywhere else, pass its location to qmake: `qmake OPENCV_DIR=D:/path/to/opencv` (in Qt Creator: Projects > Build > Build Steps > qmake > Additional arguments). This is the folder that contains `build`.
  - The OpenCV DLL is copied next to `SPIERSedit64.exe` when SPIERSedit is built, so it runs straight from Qt Creator.

4. Download the source code, or clone it using Git:

  `git clone https://github.com/palaeoware/SPIERS.git`

5. Open `SPIERS.pro` in Qt Creator, choose the **Desktop Qt 6.x MSVC2022 64bit** kit, and build in the Debug or Release configuration. Each program (SPIERSalign64, SPIERSedit64, SPIERSview64 and SPIERScrashhandler64) is placed in the `bin` folder of its own sub-folder of the build directory.

6. Alternatively build from the command line. Open the **x64 Native Tools Command Prompt for VS 2022**, add Qt to the path (for example `set PATH=C:\Qt\6.12.1\msvc2022_64\bin;%PATH%`), then in an empty build folder:

  `qmake C:\path\to\SPIERS\SPIERS.pro`

  `nmake` (or `jom`, which comes with Qt Creator and builds in parallel)

7. To run the programs outside Qt Creator, copy the Qt libraries next to each executable with Qt's `windeployqt` tool, for example:

  `windeployqt --release SPIERSedit\bin\SPIERSedit64.exe`

  Repeat for SPIERSalign64.exe, SPIERSview64.exe and SPIERScrashhandler64.exe, and keep the OpenCV DLL (`opencv_world4xxx.dll`) next to SPIERSedit64.exe. The Windows installer is made with Inno Setup from `inno/SPIERSinstaller.iss`, which packs everything in `inno/bin`.

8. (Optional) SPIERSedit has regression tests in `SPIERSedit/tests/tests.pro`. They are not part of `SPIERS.pro`. The scripts in `SPIERSedit/tests/scripts/` build and run them from Git Bash; see [SPIERSedit/tests/README.md](SPIERSedit/tests/README.md).

#### Ubuntu 22.04/24.04 64-bit - QT v6.x and OpenCV 4.10.0 using GCC (64-bit)

1. Install GCC and QT6.X on your system. You can do this two ways, by using system packages:

  `sudo apt-get install build-essential libgl1-mesa-dev cmake`

  `sudo apt install qt6-base-dev libqt6core5compat6-dev`

  Or by downloading and running the installer from Qt: https://download.qt.io/official_releases/qt/

2. SPIERSedit requires OpenCV: The Linux version of SPIERSedit uses a packaged version, that can be installed from the Ubuntu packages:

  `sudo apt-get install libopencv-dev`

3. Download source code, or clone using Git:

  `git clone https://github.com/palaeoware/SPIERS.git`

  You can then compile SPIERS by opening the .pro file in QT creator and following standard debug/release procedure (or see alternative below). The resulting executables will be placed in their individual bin folders. SPIERS is set up to work with this directory structure. Copy the build folders to your required location if this differs from the build location.

4. Alternatively you can build using the following commands -  navigate into the SPIERS source folder in a terminal window:

  `cd SPIERS`

  Create a makefile:

  `qmake6 ./SPIERS.pro`

  Build by running the make command:

  `make`

  You can then copy the build folders to your desired location.

5. Should you wish to create desktop icons or for SPIERS to appear in your launcher, we provide exemplar desktop entries in the SPIERS/examples folder of the repository, coupled with icons for these. Place the icons in the same folder alongside the executable files, and place this folder wherever you would like it to live on your system. The edit the paths to the executables and icons by replacing XXXXX in the example files with your path. Double clicking on the desktop entry will ask you to trust and launch the program. Placing the entry on your desktop will create an icon that launches the software. Additionally, if you open a terminal at the location where the desktop entry is stored, and copy it from there to /usr/share/applications/ using this command:

  `sudo cp SPIERSalign.desktop /usr/share/applications/`

  `sudo cp SPIERSedit.desktop /usr/share/applications/`

  `sudo cp SPIERSview.desktop /usr/share/applications/`

  This will create entries for each package in the GNOME activities overview / launcher. Alternatively you can use alacarte to achieve this process using a GUI:

  `sudo apt-get update`
  `sudo apt-get install alacarte`

#### macOS 13 (Ventura) or later - Qt Creator + Qt 6.x and OpenCV 4.x using Clang/Xcode

The macOS programs are built as universal binaries (arm64 and x86_64) for macOS 13 or later.

1. Install Xcode from the Apple App Store (or the Xcode command line tools).

2. Install Qt 6 for macOS and Qt Creator with the Qt Online Installer: https://www.qt.io/download-qt-installer

3. SPIERSedit requires OpenCV, linked as the single `opencv_world` library. Because the programs are universal, OpenCV must be built for both architectures. Build it from source with CMake, for example:

  `cmake -DBUILD_opencv_world=ON -DCMAKE_OSX_ARCHITECTURES="arm64;x86_64" -DCMAKE_OSX_DEPLOYMENT_TARGET=13.0 -DCMAKE_INSTALL_PREFIX=/path/to/OpenCV ../opencv`

  `make -j8 && make install`

  Then pass that install folder (the one containing `include/opencv4` and `lib`) to qmake: `qmake OPENCV_DIR=/path/to/OpenCV` (in Qt Creator: Projects > Build > Build Steps > qmake > Additional arguments). Without it the build looks in `~/Documents/Programing/OpenCV`, `~/Documents/OpenCV`, `~/opencv`, `/usr/local/opencv` and `/opt/opencv`.

4. SPIERSview links the ICU library from Homebrew (`icu4c`), expected under `/usr/local/homebrew/opt/icu4c`. Install it with Homebrew (https://brew.sh/), or change the paths in the `macx` block of `SPIERSview/SPIERSview.pro` to match your Homebrew install.

5. Download the source code, or clone it using Git:

  `git clone https://github.com/palaeoware/SPIERS.git`

6. Open `SPIERS.pro` in Qt Creator and build with the Qt 6 macOS kit, or from a terminal: `qmake SPIERS.pro OPENCV_DIR=/path/to/OpenCV && make`. Each program is placed in the `bin` folder of its own sub-folder of the build directory.

7. To package the programs (bundling Qt with `macdeployqt` and making a DMG), see [PACKAGING.md](PACKAGING.md).

_____

## 4. Minimum Requirements

SPIERS is designed to run on a wide range of hardware, rather than being restricted to workstations. The exact requirements for use depend on the data being processed.

Supported systems: Windows 10/11 (64-bit), macOS 13 (Ventura) or later, and Ubuntu 22.04/24.04 (64-bit).

_____

## 5. Documentation

All documentation for SPIERS is online at Read the Docs. Links are found on the [SPIERS website](https://spiers-software.org/). This is a version controlled user manual automatically parsed from the .rst found under the docs folders in our software folders.

_____

## 6. Contributing to the code

Contribution to the code in this repository is welcome. Please read the [Repository Contribution](https://github.com/palaeoware/repoconventions) document for information on our licencing, code of conduct, coding style, and repository structure before submitting any code updates.

- **Tests:** before submitting a change to SPIERSedit, run its full check (`SPIERSedit/tests/scripts/fullcheck.sh`), which builds and runs the regression tests under several conditions. How to set it up and read its output: [SPIERSedit/tests/README.md](SPIERSedit/tests/README.md).
- **Refactoring tools:** scripts for large mechanical changes (renaming across many files, camelCase names with clang-tidy, making members private, clean-ups) are in [tools/refactor/](tools/refactor/README.md).
- **Notes for developers and AI agents:** the working rules (architecture, testing method, conventions, and how SPIERSedit was refactored) are in `.claude/rules/`, listed in [CLAUDE.md](CLAUDE.md).

_____


## 7. Bug reporting and feature requests

Bug reporting and feature requests should be made through the [GitHub Issues](../../issues) page for this repository. We will aim to respond to all issues and feature requests in a timely manner.

_____

w:spiers-software.org/

t:@palaeoware

e:palaeoware@gmail.com

w:https://github.com/palaeoware
