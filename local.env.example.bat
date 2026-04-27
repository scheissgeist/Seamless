@echo off
REM Copy this file to local.env.bat and fill in your machine-specific values.
REM local.env.bat is gitignored and must never contain placeholder creds.

REM PC2 = the second test machine running the joiner (e.g. Batcomputer).
set PC2_HOST=BATCOMPUTER
set PC2_IP=192.168.0.17
set PC2_USER=REPLACE_ME
set PC2_PASS=REPLACE_ME

REM Share path to the joiner's DS2 Game folder. Either an admin share
REM (\\HOST\c$\path) if the user is local admin, or an explicit share.
set "PC2_GAME_SHARE=\\%PC2_HOST%\Dark Souls II Scholar of the First Sin\Game"

REM Local PC1 (host) DS2 Game folder.
set "PC1_GAME_DIR=C:\Program Files (x86)\Steam\steamapps\common\Dark Souls II Scholar of the First Sin\Game"
