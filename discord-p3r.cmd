@echo off
title Discord Phoenix P3R
where node >nul 2>nul || (
    echo Install Node.js 24 or newer from https://nodejs.org and try again.
    pause
    exit /b 1
)
node "%~dp0scripts\launch.ts" %* || pause
