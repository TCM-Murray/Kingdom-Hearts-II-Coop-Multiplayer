@echo off
rem KH2 Coop: puts this PC's logs of the last 24 hours in one zip on the Desktop, to send when something went wrong (TODO 6.5).
rem Steam names and IDs, the Windows user and PC name and IP addresses are taken out of the copies in the zip. The logs
rem themselves, in <OpenKH folder>\mod\kh2\dll, are only read; nothing is sent. The work is in SendLogs.dll, next to this
rem file (source: tools/send_logs), and runs on .NET, which OpenKH needs too. No PowerShell (TODO 7.14).
"%ProgramFiles%\dotnet\dotnet.exe" "%~dp0SendLogs.dll" "%~dp0..\..\..\mod"
if errorlevel 1 echo No zip was made. If no reason stands above, install .NET 8 (OpenKH uses it too) and try again.
pause
