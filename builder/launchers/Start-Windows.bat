@echo off
rem SPDX-License-Identifier: GPL-2.0-or-later
title GRRport builder
if not exist "%~dp0builder\tools\python\python.exe" (
    echo This folder is not complete. Unpack the whole download first ^(right-click it, Extract All^),
    echo then start this file from the unpacked folder.
    pause
    exit /b 1
)
"%~dp0builder\tools\python\python.exe" -E -s -B "%~dp0builder\start.py" %*
if errorlevel 1 if "%~1"=="" pause
