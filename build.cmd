@echo off
setlocal
pushd "%~dp0"
if not exist build mkdir build
cl /nologo /utf-8 /std:c17 /O2 /MT /W3 /Fo:build\ haru.c store.c /Fe:Haru.exe /link /MANIFEST:EMBED /SUBSYSTEM:WINDOWS user32.lib gdi32.lib
set result=%errorlevel%
popd
exit /b %result%
