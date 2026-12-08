#!/bin/sh
# Cross-compile MoodMusic.exe with Zig (pip install ziglang)
set -e
mkdir -p dist
python3 -m ziglang cc -target x86_64-windows-gnu -O2 -municode \
  src/main_win.c src/ui.c src/ui_icons.c src/ui_timer.c src/ui_editor.c src/ui_viz.c src/ui_tour.c src/canvas_gdip.c src/engine.c res/app.rc -o dist/MoodMusic.exe \
  -luser32 -lgdi32 -lwinmm -lgdiplus -ladvapi32 -lshell32 -lcomdlg32 -Wl,--subsystem,windows
rm -f dist/MoodMusic.pdb
