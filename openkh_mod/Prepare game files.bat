@echo off
rem KH2 Coop: makes the files the mod needs from this PC's own copy of the game (tools/make_roxas/Prepare.cs says what).
rem The download has none of the game's files in it. It sits in <OpenKH folder>\mods\kh2\KH2 Coop.
setlocal
title KH2 Coop: prepare game files
echo KH2 Coop: making Roxas, the co-op labels and two motions from your own game files.
echo This takes about a minute. Close the game first, and leave this window open.
echo.
set "DOTNET=%ProgramFiles%\dotnet\dotnet.exe"
if not exist "%DOTNET%" set "DOTNET=dotnet"
"%DOTNET%" "%~dp0prepare\PrepareFiles.dll" prepare
if errorlevel 2 (
  echo.
  echo It couldn't start. It needs .NET 8, the same one OpenKH's Mods Manager needs:
  echo   https://dotnet.microsoft.com/download/dotnet/8.0  ^(".NET Desktop Runtime 8", x64^)
)
echo.
pause
