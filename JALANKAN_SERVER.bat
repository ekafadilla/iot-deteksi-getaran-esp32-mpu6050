@echo off
title Server Monitoring Getaran IoT + Database SQLite
cd /d "%~dp0server"
where python >nul 2>&1
if %errorlevel%==0 (
    python app_server.py
) else (
    where py >nul 2>&1
    if %errorlevel%==0 (
        py app_server.py
    ) else (
        echo Python belum terpasang di Windows Anda.
        echo Silakan unduh di https://www.python.org/downloads/ dan centang "Add python.exe to PATH".
        pause
    )
)
