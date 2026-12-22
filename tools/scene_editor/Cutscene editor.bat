@echo off
rem Places characters in cutscenes by hand, without the game (TODO 5.42).
cd /d "%~dp0"
dotnet run -c Release || pause
