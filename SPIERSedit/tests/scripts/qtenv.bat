@echo off
rem ----------------------------------------------------------------------------------------------
rem Runs a build command with MSVC, Qt and OpenCV set up (Windows; used by common.sh).
rem   qtenv.bat qmake ...                       any command, run after vcvars64.bat
rem   qtenv.bat spiersmake JOBS [targets...]    jom -j JOBS targets, or nmake targets without jom
rem Overrides: SPIERS_VCVARS, QTDIR, SPIERS_JOM_DIR, OPENCV_DIR (see common.sh).
rem No labels or goto: this file has LF line ends, which cmd's label search does not handle.
rem ----------------------------------------------------------------------------------------------
if "%SPIERS_VCVARS%"=="" set "SPIERS_VCVARS=C:\Program Files\Microsoft Visual Studio\2022\Community\VC\Auxiliary\Build\vcvars64.bat"
if "%QTDIR%"=="" set "QTDIR=C:\Qt\6.12.1\msvc2022_64"
if "%SPIERS_JOM_DIR%"=="" set "SPIERS_JOM_DIR=C:\Qt\Tools\QtCreator\bin\jom"
if "%OPENCV_DIR%"=="" set "OPENCV_DIR=C:/opencv/opencv"
call "%SPIERS_VCVARS%" >nul
set "PATH=%QTDIR%\bin;%SPIERS_JOM_DIR%;%OPENCV_DIR%\build\x64\vc16\bin;%PATH%"
if not "%1"=="spiersmake" (
    %*
    exit /b
)
where jom >nul 2>nul
if errorlevel 1 (
    nmake /nologo %3 %4 %5 %6 %7 %8 %9
) else (
    jom -j %2 %3 %4 %5 %6 %7 %8 %9
)
exit /b
