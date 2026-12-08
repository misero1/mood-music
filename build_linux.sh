#!/bin/sh
# Builds the Linux version.
#   ./build_linux.sh          portable build with Zig (runs on glibc 2.27+), packaged as dist/MoodMusic-linux-x86_64.tar.gz
#   ./build_linux.sh native   quick build with the system compiler: out/moodmusic
# Needs the development headers once: sudo apt install libsdl2-dev libcairo2-dev libfontconfig-dev
set -e
SRC="src/main_linux.c src/engine.c src/ui.c src/ui_icons.c src/ui_timer.c src/ui_editor.c src/ui_viz.c src/ui_tour.c src/canvas_cairo.c"
if [ "$1" = "native" ]; then
    mkdir -p out
    cc -std=c99 -D_GNU_SOURCE -O2 -Wall -Isrc $SRC -o out/moodmusic $(pkg-config --cflags --libs sdl2 cairo fontconfig) -lm
    echo "built out/moodmusic"; exit 0
fi
# Zig must not see the whole /usr/include, only the three libraries' headers
INC=out/linuxinc
rm -rf $INC; mkdir -p $INC
for d in SDL2 cairo fontconfig; do cp -r /usr/include/$d $INC/; done
cp /usr/include/x86_64-linux-gnu/SDL2/* $INC/SDL2/ 2>/dev/null || true
mkdir -p dist/linux
python3 -m ziglang cc -target x86_64-linux-gnu.2.28 -std=c99 -D_GNU_SOURCE -D_REENTRANT -O2 -s \
  -Isrc -I$INC -I$INC/SDL2 -I$INC/cairo $SRC -o dist/linux/moodmusic \
  -L/usr/lib/x86_64-linux-gnu -lSDL2 -lcairo -lfontconfig -lm -Wl,--allow-shlib-undefined
cp res/linux/moodmusic.desktop res/linux/moodmusic.png res/linux/install.sh dist/linux/
cp README.md dist/linux/README.md
rm -rf dist/MoodMusic-linux-x86_64; mv dist/linux dist/MoodMusic-linux-x86_64
tar -C dist -czf dist/MoodMusic-linux-x86_64.tar.gz MoodMusic-linux-x86_64
rm -rf dist/MoodMusic-linux-x86_64
echo "built dist/MoodMusic-linux-x86_64.tar.gz"
