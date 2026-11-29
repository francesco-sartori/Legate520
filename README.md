# Legate 520

<img src="data/icons/io.github.francesco_sartori.Legate520.svg" width="128" align="right" alt="Legate 520 icon">

<!-- SPDX-License-Identifier: GPL-3.0-or-later -->

A native GNOME app (GTK4 + libadwaita + GDBus/gio, C++17) for the
Lenovo Legion Y520-15IKBN (80WK): Extreme Cooling through the EC, battery
conservation mode, white keyboard backlight and live system information.

Legate 520 is an independent project, not affiliated with or endorsed by
Lenovo. Lenovo and Legion are trademarks of Lenovo. It was previously called
*Y520 Center*.

## Tour

### Cooling

Turn **Extreme Cooling** on or off. When it is on, the fans run at full
speed (EC register `0xBD`, see the safety note below). The switch only shows
the new state once the daemon has written it and read it back. Live
temperatures sit right below, with the per-core readings in an expandable
row. **About Extreme Cooling** explains what the mode does and when to use it.

![Cooling](doc/screenshots/cooling.png)

![About Extreme Cooling](doc/screenshots/extreme-cooling-dialog.png)

### Battery

**Battery Conservation** stops charging at about 60% through `ideapad_acpi`.
The page also shows the charge, the charging state and the active
`power-profiles-daemon` power mode.

![Battery](doc/screenshots/battery.png)

### Keyboard

A switch that turns the white backlight on or off and follows Fn+Space.
The keyboard has three levels (Off / Low / High), but this Y520 only tells
the system whether the light is on: Low and High read the same, and software
can only set Low. Use Fn+Space to choose Low or High.

![Keyboard](doc/screenshots/keyboard.png)

### System

Device, firmware and motherboard details from DMI, plus live usage of every
processor thread (refreshed every 2 seconds).

![System](doc/screenshots/system.png)

The window adapts to narrow sizes: below 550 px the page switcher moves to
the bottom of the window.

### Top bar icon and start at login

In **Preferences** (main menu, <kbd>Ctrl</kbd>+<kbd>,</kbd>), both off by default:

- **Run in Background**: closing the window keeps Legate 520 running with an
  icon in the top bar. Its menu has **Open Legate 520**, **Extreme Cooling**
  (a checkmark; it asks for the password like the switch) and **Quit**. The
  icon turns into a solid disc while Extreme Cooling is on.
- **Start at Login**: starts Legate 520 in the top bar, without a window, when
  you log in (`~/.config/autostart/io.github.francesco_sartori.Legate520.desktop`,
  running `legate520 --background`).

GNOME shows top bar icons through the AppIndicator extension, which Ubuntu
enables by default. Without it, closing the window quits the app as usual.

## Install on Ubuntu (Launchpad PPA, recommended)

The best way to install Legate 520 on Ubuntu is the Launchpad PPA:

```sh
sudo add-apt-repository ppa:francesco-sartori/legate520
sudo apt install legate520
```

The daemon is enabled and started by the package. Updates arrive with the
other system updates. Packages are built for Ubuntu 24.04 LTS, 26.04 LTS
and 26.10, and work on Ubuntu-based distributions of the same base (Linux
Mint, Pop!_OS, Zorin OS…). If the old `y520-center` package is installed,
`legate520` replaces it.

## Install (from .deb, other Debian-based systems)

For systems that can't use the PPA, every `v*` tag builds a `.deb` attached
to the GitHub Release (`.github/workflows/release.yml`). It doesn't update
by itself: download the new one for each release.

```sh
sudo apt install ./legate520_<version>_amd64.deb
sudo systemctl enable --now y520d
```

## Install (from source, Ubuntu 26.04)

```sh
sudo apt update && sudo apt install -y meson ninja-build g++ pkg-config \
  libgtk-4-dev libadwaita-1-dev libglib2.0-dev gettext lm-sensors
git clone https://github.com/francesco-sartori/Legate520.git
cd Legate520
meson setup build --prefix=/usr
ninja -C build
sudo meson install -C build
sudo systemctl daemon-reload
sudo systemctl enable --now y520d
```

> `--prefix=/usr` is required: D-Bus, polkit and systemd only read paths
> under `/usr` (with `/usr/local` the daemon does not register).

Install locations: binaries to `bindir` (`y520-cli`, `y520d`, `legate520`, plus a `y520-center` alias),
the policy to `/usr/share/polkit-1/actions`, the D-Bus config to
`/usr/share/dbus-1/system.d`, the GUI's session D-Bus activation file to
`/usr/share/dbus-1/services`, the service to `/usr/lib/systemd/system`, the
`.desktop` file to `applications`,
the icon to `icons/hicolor` and the metainfo to `metainfo`.

Build the `.deb` locally (from `debian/`; needs `debhelper libxml2-utils
systemd-dev` besides the build dependencies above):

```sh
./packaging/mkdeb.sh [version]   # output in packaging/out/
```

## Publish a release

1. Bump the version in `meson.build`, add a `<release>` to the metainfo and
   a matching entry at the top of `debian/changelog` (same version).
2. Commit, push, wait for CI to pass, then tag:

   ```sh
   git tag v0.2.1 && git push origin v0.2.1
   # → GitHub Actions builds, packages and attaches the .deb to the Release
   ```

3. Upload to the Launchpad PPA (signed with your GPG key; needs
   `devscripts dput-ng distro-info`):

   ```sh
   ./packaging/ppa-upload.sh -n ppa:francesco-sartori/legate520   # dry run
   ./packaging/ppa-upload.sh ppa:francesco-sartori/legate520      # noble, resolute, stonking
   ```

   Each Ubuntu release gets the version `<version>~<release>.1` (for example
   `0.2.1~24.04.1`). Use `-r 2` to re-upload the same version after a
   packaging-only fix.

## Architecture

- `src/ec/Y520EC.{h,cpp}` — EC access through IO ports (`0x66`/`0x62`,
  `RD_EC=0x80`, `WR_EC=0x81`, register `0xBD`, `0x40=on`/`0x00=off`).
  Requires root / `CAP_SYS_RAWIO` (`ioperm`).
- `src/cli/y520-cli.cpp` — command-line tool; needs root only for IO and
  sysfs writes.
- `src/daemon/y520d.cpp` — system D-Bus daemon `io.github.francesco_sartori.Legate520`
  (`/io/github/francesco_sartori/Legate520`) with a polkit check; the only component that touches
  the EC as root. It also answers on the legacy name `org.lenovo.Y520`
  (`/org/lenovo/Y520`) used by Y520 Center 0.1.0.
- `src/gui/` — `AdwApplication` `io.github.francesco_sartori.Legate520`:
  - `main.cpp` (app, actions, About), `window.cpp` (window, toasts, errors),
    `daemon-client.cpp` (asynchronous D-Bus: the window never freezes while
    polkit asks for the password), `sysfs.cpp` (read-only hardware info),
    `page-*.cpp` (Cooling, Battery, Keyboard, System).
  - `ui/*.ui` — GtkBuilder layouts, bundled with `style.css` and the fan
    icon in a GResource.
  - Without the daemon, a banner explains that settings are read-only; the
    information keeps updating from sysfs. The GUI never touches the EC.
- `po/` — gettext translations (English is the source language).
- `data/` — `io.github.francesco_sartori.Legate520.policy` (polkit, single action
  `io.github.francesco_sartori.Legate520.manage`), `io.github.francesco_sartori.Legate520.conf` (system D-Bus),
  `y520d.service` (systemd),
  `.desktop.in` + icon + `.metainfo.xml.in`.
- `tests/test_ec_dry.cpp` — dry-run test without hardware or root.

## Dry-run tests (no root, no hardware)

```sh
Y520_DRY=1 ./build/tests/test_ec_dry
meson test -C build      # also validates the desktop file and the metainfo
```

`Y520_DRY=1` simulates the EC in memory: `initialize()`/`ec_wait()` do no IO,
`ec_read`/`ec_write` work on virtual registers and `detect_supported()`
returns true. The daemon also accepts `Y520_DRY=1`: it then simulates the EC,
battery conservation and keyboard backlight in memory (no hardware file is
ever written) and, only in dry-run, allows calls if PolicyKit does not
answer. `doc/UAT.md` §2 shows how to run it on a private D-Bus bus. The CLI accepts
`Y520_CONSERVATION_PATH` and `Y520_KBD_PATH` to redirect sysfs in tests.

## CLI usage

```sh
sudo ./build/src/cli/y520-cli check     # detects LENOVO 80WK, reads 0xBD
y520-cli status                          # on / off
sudo y520-cli enable|disable|toggle
y520-cli conservation status             # reads conservation_mode (VPC*)
sudo y520-cli conservation on|off
y520-cli kbd status                      # reads platform::kbd_backlight
sudo y520-cli kbd 0|1|2
```

Exit codes: 0 ok, 1 error, 2 unsupported.

## GUI usage

```sh
legate520
```

Single polkit authorization (`io.github.francesco_sartori.Legate520.manage`, `auth_admin_keep`):
the first change asks for the password, and it then covers cooling, battery
and keyboard for the rest of the session.

## Keyboard note

The verified Y520-15IKBN uses `platform::kbd_backlight` (white; the firmware
offers 3 levels with Fn+Space but sysfs exposes `max_brightness=1`: Low and
High both read 1, also in UPower and the ideapad debugfs status). It has no
USB ITE RGB controller (`lsusb | grep 048d` shows nothing), so Legate 520
ships no udev rule for one (versions up to 0.2.0 shipped an unused,
world-writable fallback rule; it was removed).

## Authors

- [ArkSentinel](https://github.com/ArkSentinel) — original author.
- Francesco Sartori <sartori.francesco.9307@gmail.com> — GNOME HIG redesign and English translation.

See [AUTHORS](AUTHORS).

## License

GPL-3.0-or-later. See the SPDX headers in each source file.

## Credits

- [kkYrusobad/ExtremeCoolingy520](https://github.com/kkYrusobad/ExtremeCoolingy520) —
  the foundation: the EC protocol (`ec4Linux.py`) ported 1:1 to C++. GPL-3.0.
- [InstinctEx/lenovo-ideapad-legion-keyboard-led](https://github.com/InstinctEx/lenovo-ideapad-legion-keyboard-led) —
  USB ITE `048d:c963` protocol as a keyboard fallback (not directly
  applicable to the verified Y520).
- [johnfanv2/LenovoLegionLinux](https://github.com/johnfanv2/LenovoLegionLinux) —
  architecture (`legion_cli`, `fan_unlock`, `conservation_mode`, PPD, hwmon).
- [cszach/linux-on-lenovo-legion](https://github.com/cszach/linux-on-lenovo-legion) —
  applicable scripts (battery, hybrid GPU, backlight).
