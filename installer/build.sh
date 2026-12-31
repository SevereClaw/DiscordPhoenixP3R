#!/bin/sh
# Builds the Windows installer into installer/dist. Needs makensis, MinGW-w64, curl, unzip and Node.js 24.
set -eu
cd "$(dirname "$0")"

node_version=24.24.0
node_sha256=97cde0e6f2bfc44422cdb37ea507ca06f257b8bd70852ee532d44684e46561fc
node_name="node-v$node_version-win-x64"

rm -rf dist
mkdir -p dist/runtime
x86_64-w64-mingw32-windres splash.rc -O coff -o dist/splash.res
x86_64-w64-mingw32-g++ -std=c++17 -O2 -Wall -Wextra -static -s -D_WIN32_WINNT=0x0A00 -mwindows -municode -Wl,--no-insert-timestamp \
    -o dist/splash.exe ../splash/main.cpp dist/splash.res -lgdiplus -lgdi32 -lole32 -luuid \
    -ld2d1 -ldwrite -ld3d11 -ld3dcompiler_47 -ldwmapi -lwinmm -lruntimeobject -lshlwapi
version=$(node bundle.ts dist dist/splash.exe)

mkdir -p cache
if ! echo "$node_sha256  cache/$node_name.zip" | sha256sum --check --status 2>/dev/null; then
    curl -fsSL -o "cache/$node_name.zip" "https://nodejs.org/dist/v$node_version/$node_name.zip"
    echo "$node_sha256  cache/$node_name.zip" | sha256sum --check
fi
unzip -qj "cache/$node_name.zip" "$node_name/node.exe" "$node_name/LICENSE" -d dist/runtime

makensis -V2 -INPUTCHARSET UTF8 -DOUTPUT=dist launcher.nsi
makensis -V2 -INPUTCHARSET UTF8 -DOUTPUT=dist -DVERSION="$version" setup.nsi
ls -l dist/*.exe dist/mod.json
