@echo off
rem Starts the dedicated server with the settings below. Options given to this file go after them, and win.
rem The folder that holds the game's data folder. Empty: this one. For example: set DATA=%APPDATA%\reG2-3D
set DATA=
set PORT=27920
rem Empty: every map in data. Or some, by their .mmp file names (dir data\*.mmp), for example: set MAPS=res-6p,mp1-6p
set MAPS=
set PLAYERS=6
rem Bots on the server, for people to play against: a person who joins takes a bot's place
set BOTS=0
rem Any other options, for example: set OPTIONS=--gametype 2 --timelimit 10 --police
set OPTIONS=

rem This folder, without the backslash at its end
set HERE=%~dp0
set HERE=%HERE:~0,-1%
if not defined DATA set DATA=%HERE%
set MAPSOPT=
if defined MAPS set MAPSOPT=--maps %MAPS%
"%HERE%\reG23D-server.exe" --server --data "%DATA%" --port %PORT% %MAPSOPT% --players %PLAYERS% --bots %BOTS% %OPTIONS% %*
rem Keeps the window open after an error, to read it
if errorlevel 1 pause
