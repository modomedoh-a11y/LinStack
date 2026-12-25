#!/usr/bin/env bash
set -e
ROOT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
APPDIR="$ROOT_DIR/build_appimage/Tarsia.AppDir"

rm -rf "$APPDIR"
cmake -S "$ROOT_DIR/Tarsia" -B "$ROOT_DIR/build_appimage/cmake" -DCMAKE_INSTALL_PREFIX=/usr -DCMAKE_BUILD_TYPE=Release
cmake --build "$ROOT_DIR/build_appimage/cmake" -j"$(nproc)"
DESTDIR="$APPDIR" cmake --install "$ROOT_DIR/build_appimage/cmake"

cp -f "$APPDIR/usr/share/applications/Tarsia.desktop" "$APPDIR/Tarsia.desktop"
cp -f "$APPDIR/usr/share/icons/hicolor/512x512/apps/tarsia.png" "$APPDIR/tarsia.png"

cat > "$APPDIR/AppRun" << 'EOF'
#!/usr/bin/env bash
HERE="$(dirname "$(readlink -f "${0}")")"
export PATH="$HERE/usr/bin:$PATH"
export LD_LIBRARY_PATH="$HERE/usr/lib:$HERE/usr/lib64:$LD_LIBRARY_PATH"
export QT_PLUGIN_PATH="$HERE/usr/plugins"
export PYTHONPATH="$HERE/usr/share/tarsia/Tarsia_core:$PYTHONPATH"
exec "$HERE/usr/bin/Tarsia" "$@"
EOF
chmod +x "$APPDIR/AppRun"

if command -v linuxdeploy >/dev/null 2>&1; then
    linuxdeploy --appdir "$APPDIR" --plugin qt --output appimage
elif command -v appimagetool >/dev/null 2>&1; then
    ARCH="$(uname -m)" appimagetool "$APPDIR" "$ROOT_DIR/Tarsia-1.0.0-$(uname -m).AppImage"
else
    echo "AppDir جاهز في: $APPDIR (ثبّت linuxdeploy أو appimagetool لإخراج ملف .AppImage النهائي)"
fi
