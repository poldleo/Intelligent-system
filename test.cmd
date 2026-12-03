@echo off
setlocal
pushd "%~dp0"
if not exist build mkdir build
cl /nologo /utf-8 /std:c17 /MT /Fo:build\ test_store.c store.c /Fe:build\test_store.exe winsqlite3.lib && build\test_store.exe
if errorlevel 1 exit /b 1
cl /nologo /utf-8 /std:c17 /MT /Fo:build\ test_ui.c store.c /Fe:build\test_ui.exe /link /SUBSYSTEM:CONSOLE /MANIFEST:EMBED user32.lib gdi32.lib && build\test_ui.exe
set result=%errorlevel%
popd
exit /b %result%
