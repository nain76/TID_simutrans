@echo off
rem TID_simutrans: adds the Japanese texts to text\ja.tab (see ja_tsuiki.ps1)
powershell -NoProfile -ExecutionPolicy Bypass -File "%~dp0ja_tsuiki.ps1" %*
pause
