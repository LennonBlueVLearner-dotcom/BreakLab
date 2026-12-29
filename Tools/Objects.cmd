@echo off
setlocal
start "" /D "%~dp0." "%~dp0BreakLab.exe" -d3d11 -windowed -ResX=1600 -ResY=900 -NoSplash -NoScreenMessages -Objects
