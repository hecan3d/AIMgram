@echo off
setlocal
cd /d "%~dp0"
call "C:\Program Files\Microsoft Visual Studio\18\Community\VC\Auxiliary\Build\vcvars32.bat" >nul 2>&1
if errorlevel 1 goto err
if not exist build mkdir build
rc /nologo /i src /fo build\aim.res res\aim.rc
if errorlevel 1 goto err
cl /nologo /W3 /O2 /MT /DUNICODE /D_UNICODE /D_WIN32_WINNT=0x0501 /DWINVER=0x0501 ^
  /Fobuild\ ^
  "src\app.cpp" "src\im.cpp" "src\ui.cpp" "src\sound.cpp" ^
  src\tg\tg_client.cpp src\tg\tl.cpp src\tg\mtproto.cpp src\tg\crypto.cpp src\tg\srp.cpp src\tg\emoji.cpp src\tg\puff.c ^
  build\aim.res /Fe:build\aimgram.exe ^
  /link /SUBSYSTEM:WINDOWS /MANIFEST:NO /INCREMENTAL:NO ^
  user32.lib gdi32.lib winmm.lib shell32.lib ws2_32.lib advapi32.lib oleaut32.lib ole32.lib
if errorlevel 1 goto err
echo BUILD OK
exit /b 0
:err
echo BUILD FAILED
exit /b 1
