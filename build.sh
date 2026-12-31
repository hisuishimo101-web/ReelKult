#!/bin/sh
# needs: mingw-w64, nsis, and the VST3 "pluginterfaces" folder next to this script
set -e
cd src
x86_64-w64-mingw32-windres version.rc -O coff -o ../version.o
x86_64-w64-mingw32-g++ -std=c++17 -O3 -shared -static -s -municode -DUNICODE -D_UNICODE -I.. plugin.cpp ../pluginterfaces/base/coreiids.cpp ../version.o -o ../REELKULT.vst3 -lmfplat -lmfreadwrite -lmfuuid -lole32 -lshell32 -lgdi32 -luser32 -luuid -lwinmm
makensis setup.nsi
