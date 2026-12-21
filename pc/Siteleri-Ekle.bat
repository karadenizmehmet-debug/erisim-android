@echo off
rem Mehmet Karadeniz, 2026-2027
echo Siteler Chrome a ekleniyor, acik Chrome penceresi kapanacak...
start "" /wait "%~dp0Erisim-32bit.exe" /ekle
if errorlevel 1 (echo OLMADI. Chrome u bir kez acip kapat, tekrar dene.) else (echo TAMAM.)
timeout /t 5
