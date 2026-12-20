#!/bin/sh
set -e
x86_64-w64-mingw32-windres -I. app.rc -O coff -o app_res.o
x86_64-w64-mingw32-g++ -std=c++17 -O2 -municode -o QuickStats.exe \
  main.cpp ui.cpp data.cpp metrics.cpp overlay.cpp sysinfo.cpp app_res.o \
  -mwindows -static -static-libgcc -static-libstdc++ \
  -lgdiplus -lgdi32 -luser32 -lshell32 -lole32 -liphlpapi -lws2_32 -lshlwapi -lpdh -lpsapi
x86_64-w64-mingw32-strip QuickStats.exe