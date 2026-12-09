@echo off
setlocal
cd /d "%~dp0"
rem MinGW-w64 i686 (msvcrt runtime) must be in PATH: g++, gcc, windres
if not exist build mkdir build
windres -I src -O coff -o build\aim_xp_res.o res\aim.rc
if errorlevel 1 goto err
gcc -m32 -O2 -DUNICODE -D_UNICODE -D_WIN32_WINNT=0x0501 -DWINVER=0x0501 -c src\tg\puff.c -o build\puff_xp.o
if errorlevel 1 goto err
g++ -m32 -O2 -s -static -static-libgcc -static-libstdc++ -DUNICODE -D_UNICODE ^
  -D_WIN32_WINNT=0x0501 -DWINVER=0x0501 -D_WIN32_IE=0x0501 -mwindows -fno-exceptions -fno-rtti -Wno-format ^
  -o build\aimgram-xp.exe ^
  src\app.cpp src\im.cpp src\ui.cpp src\sound.cpp ^
  src\tg\tg_client.cpp src\tg\tl.cpp src\tg\mtproto.cpp src\tg\crypto.cpp src\tg\srp.cpp src\tg\emoji.cpp ^
  build\puff_xp.o build\aim_xp_res.o ^
  -luser32 -lgdi32 -lwinmm -lshell32 -lws2_32 -ladvapi32 -loleaut32 -lole32 -luuid ^
  -Wl,--major-subsystem-version,5,--minor-subsystem-version,1
if errorlevel 1 goto err
echo BUILD OK
exit /b 0
:err
echo BUILD FAILED
exit /b 1
