#!/bin/bash
# packaging/mkdeb.sh [version] — builds legate520_<ver>_amd64.deb
# (Debian package names must be lowercase, hence "legate520".)
# Usage: ./packaging/mkdeb.sh [0.1.0]   (default: the version in meson.build)
# Requires: meson ninja-build g++ pkg-config libgtk-4-dev libadwaita-1-dev
#           libglib2.0-dev gettext dpkg-dev
set -euo pipefail
cd "$(dirname "$0")/.."

VERSION="${1:-}"
if [ -z "$VERSION" ]; then
    VERSION="$(sed -n "s/^ *version *: *'\([^']*\)'.*/\1/p" meson.build | head -1)"
fi
OUT="packaging/out"
PKG="legate520"
ROOT="$OUT/root/${PKG}_${VERSION}_amd64"

echo "==> Version: $VERSION"
rm -rf "$OUT"
mkdir -p "$ROOT"

echo "==> Configuring (prefix=/usr)"
meson setup "$OUT/build" --prefix=/usr --buildtype=release
echo "==> Building"
ninja -C "$OUT/build"
echo "==> Tests"
meson test -C "$OUT/build" --print-errorlogs

echo "==> Installing into DESTDIR"
DESTDIR="$PWD/$ROOT" meson install -C "$OUT/build"

echo "==> Debian control file"
mkdir -p "$ROOT/DEBIAN"
cat > "$ROOT/DEBIAN/control" <<EOF
Package: $PKG
Version: $VERSION
Section: utils
Priority: optional
Architecture: amd64
Depends: libgtk-4-1 (>= 4.14), libadwaita-1-0 (>= 1.5), libglib2.0-0t64 (>= 2.80) | libglib2.0-0, polkitd | policykit-1, power-profiles-daemon
Conflicts: y520-center
Replaces: y520-center
Provides: y520-center
Maintainer: Francesco Sartori <hollycez@gmail.com>
Homepage: https://github.com/francesco-sartori/Legate520
Description: Legate 520 - control center for the Lenovo Legion Y520
 Native GTK4/libadwaita app (C++) for the Lenovo Y520-15IKBN (80WK):
 Extreme Cooling fan mode via EC, battery conservation mode, white
 keyboard backlight and live CPU/temperature monitors, through a
 privileged D-Bus system daemon with polkit authorization.
 .
 WARNING: no warranty. Extreme Cooling runs the fans at 100%; use it
 only for short periods.
 .
 Formerly packaged as y520-center (Y520 Center); this package replaces it.
 Not affiliated with or endorsed by Lenovo.
EOF
cat > "$ROOT/DEBIAN/postinst" <<'EOF'
#!/bin/sh
set -e
[ -d /run/systemd/system ] && systemctl daemon-reload || true
[ -d /run/systemd/system ] && systemctl enable y520d.service >/dev/null || true
# Restart so an upgrade runs the new binary under the new D-Bus name.
[ -d /run/systemd/system ] && systemctl restart y520d.service || true
udevadm control --reload-rules 2>/dev/null || true
gtk-update-icon-cache -q /usr/share/icons/hicolor 2>/dev/null || true
exit 0
EOF
chmod 755 "$ROOT/DEBIAN/postinst"
cat > "$ROOT/DEBIAN/prerm" <<'EOF'
#!/bin/sh
set -e
# On removal (not on upgrade) stop and disable the daemon.
if [ "$1" = "remove" ] && [ -d /run/systemd/system ]; then
    systemctl disable --now y520d.service >/dev/null 2>&1 || true
fi
exit 0
EOF
chmod 755 "$ROOT/DEBIAN/prerm"

echo "==> dpkg-deb"
dpkg-deb --build --root-owner-group "$ROOT" "$OUT/${PKG}_${VERSION}_amd64.deb"
echo "==> OK: $OUT/${PKG}_${VERSION}_amd64.deb"
ls -l "$OUT"/*.deb
