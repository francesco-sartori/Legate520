# Y520 Center — Inventory and Master Plan (Ubuntu 26.04 + GNOME 50 + C++)

> Inventory file: the single record of the project. Last updated: 2026-11-27.
> Target machine: LENOVO / Lenovo Y520-15IKBN / 80WK (verified through DMI on this machine).
> Required stack: native GNOME libraries (GTK4 + libadwaita + GDBus/gio) and C++ where possible.

## 1. Verified hardware inventory (this machine)

| Item | Tested value | Command | Conclusion |
|------|--------------|---------|------------|
| sys_vendor | `LENOVO` | `cat /sys/devices/virtual/dmi/id/sys_vendor` | Nerve OK |
| product_name | `80WK` | `cat .../product_name` | machine type (Lenovo swaps name/version) |
| product_version | `Lenovo Y520-15IKBN` | `cat .../product_version` | exact target |
| kbd_backlight | `platform::kbd_backlight` exists | `ls /sys/class/leds/` | White, 2 levels via ideapad_acpi, NOT USB RGB |
| USB ITE 048d:c963/c965 | absent | `lsusb \| grep 048d` | keyboard-led repo NOT directly applicable, fallback only |
| conservation_mode | `VPC2004:00`, value `1` | `cat /sys/bus/platform/drivers/ideapad_acpi/VPC*/conservation_mode` | Supported |
| hwmon | hwmon0-4 | `ls /sys/class/hwmon` | Sensors available |
| OS | Ubuntu 26.04.1, GNOME Shell 50.1, g++ 15.2.0, GTK 4.22, Adwaita 1.9 (runtime) | `lsb_release`, `gnome-shell --version` | Need to install `-dev` + meson/ninja |

## 2. Repository analysis (what is reused)

### 2.1 kkYrusobad/ExtremeCoolingy520 (critical base, ported 1:1 to C++)
- `ec4Linux.py`: EC through IO ports `EC_SC=0x66`, `EC_DATA=0x62`, `RD_EC=0x80`, `WR_EC=0x81`, register `0xBD`, `0x40=on / 0x00=off`.
- `ec_wait(port,flag,val)`: loop of 100×1 ms over `inb`, timeout → exception.
- `inicializate()`: `ioperm(0x62,1,1)` + `ioperm(0x66,1,1)`, requires root/CAP_SYS_RAWIO.
- Detection: LENOVO + chassis 9/10/14 + 0xBD read ∈ {0x40,0x00,0x80}.
- CLI: `enable/disable/change-state/status/check`. GTK3 GUI + `exec4Linux.sh` (pkexec). GPL-3.0 license → this project must be GPL-3.0.

### 2.2 InstinctEx/lenovo-ideapad-legion-keyboard-led (NOT directly for the Y520)
- USB `048d:c963`, `ctrl_transfer(0x21,0x09,0x03CC)` with a 32-byte payload `[cc,16,effect,speed,brightness,4×RGB,...]`.
- The Y520 has no such USB device → implement a `KbdBackend` with priority: (1) `/sys/class/leds/platform::kbd_backlight/brightness` (0/1/2), (2) USB ITE if it appears on other Y520s, (3) informational UI only. + udev rule + documentation.

### 2.3 johnfanv2/LenovoLegionLinux (architecture, not the driver)
- The 2017 Y520 EC ≠ 8227, no fan-curve table and no WMI powermode → do NOT port `legion-laptop.c`.
- Reuse: the `legion_cli` idea + Qt GUI → Adw here, standard `hwmon`, `fan_unlock` as an analogue of ExtremeCooling, `conservation_mode`, profiles through `power-profiles-daemon`.

### 2.4 cszach/linux-on-lenovo-legion (applicable scripts)
- Battery: `echo 1/0 > .../VPC2004*/conservation_mode`.
- Hybrid GPU: `__NV_PRIME_RENDER_OFFLOAD=1 __GLX_VENDOR_LIBRARY_NAME=nvidia`, `DRI_PRIME=1`.
- Backlight: `amdgpu.backlight=0`, xrandr fallback. Fingerprint: ignore (the Y520 has none).

## 3. Target architecture (native GNOME + C++)

```
y520-center/
  PLAN-Y520-NERVE-CENTER.md      # this inventory
  meson.build                    # top level (gtk4, adwaita, gio, i18n, gnome)
  src/ec/Y520EC.{h,cpp}          # ec_wait/read/write, activate/deactivate/is_active/detect (sys/io.h)
  src/cli/y520-cli.cpp           # enable|disable|toggle|status|check + conservation + kbd
  src/daemon/y520d.cpp           # system D-Bus org.lenovo.Y520, polkit check, systemd service
  src/gui/                       # AdwApplicationWindow: Cooling/Battery/Keyboard/System
    main.cpp window.cpp daemon-client.cpp sysfs.cpp page-*.cpp
    ui/*.ui style.css icons/     # GtkBuilder layouts in a GResource
  po/                            # gettext (English source)
  data/org.lenovo.Y520.policy    # polkit
  data/org.lenovo.Y520.conf      # system dbus
  data/y520d.service             # systemd system
  data/10-y520-kbd.rules         # udev (ITE if present)
  data/org.lenovo.Y520Center.{desktop,metainfo.xml}.in
  debian/ (phase 2)
```

D-Bus `org.lenovo.Y520` (/org/lenovo/Y520):
- `SetExtremeCooling(b on)`, `GetExtremeCooling()→b`, `ToggleExtremeCooling()→b`
- `SetConservation(b)`, `GetConservation()→b`
- `SetKbdBacklight(u level 0-2)`, `GetKbdBacklight()→u`
- `GetSystemInfo()→a{ss}` (dmi + bios + gpu)
- Signal `ExtremeCoolingChanged(b)`

Security: root daemon with `CAP_SYS_RAWIO`, unprivileged GUI, `polkit auth_admin_keep`, `ioperm` only in the daemon. Verify by reading back after every write. Warn about prolonged use of the fans at 100%.

## 4. Split into parallel sub-agents

- **A-ec-core**: `src/ec/*`, `src/cli/*`, `tests/test_ec_dry.cpp` (dry mode without IO for CI). Exclusive owner of those paths.
- **B-daemon**: `src/daemon/*`, `data/*.policy`, `data/*.conf`, `data/*.service`. Depends on the Y520EC interface (uses a stub until A finishes; does not edit src/ec).
- **C-gui**: `src/gui/*`, `data/*.metainfo.xml`, `.desktop`. Talks D-Bus through gio, mocks when the daemon is absent. Does not touch daemon/ec.
- **D-build**: `meson.build`, `meson.options`, `README.md`, `data/10-y520-kbd.rules`, verification with `meson setup build && ninja`. Only creates/updates those + installs dev deps through apt.

Order: A+B+C in parallel, D integrates at the end. All with GPL-3.0 headers.

## 5. Ubuntu 26.04 dependencies (for D)

```
sudo apt update && sudo apt install -y meson ninja-build g++ pkg-config \
 libgtk-4-dev libadwaita-1-dev libpolkit-gobject-1-dev libglib2.0-dev gettext \
 lm-sensors power-profiles-daemon
```

## 6. Verification on the Y520 (acceptance criteria)

1. `sudo ./build/src/cli/y520-cli check` → detects LENOVO 80WK, reads 0xBD without an exception.
2. `y520-cli status` ↔ GUI switch in sync; `toggle` switches 0x40↔0x00 and reads back the same.
3. `cat /sys/class/leds/platform::kbd_backlight/max_brightness` ≥1; the GUI control writes brightness 0-2.
4. `conservation_mode` reads/writes 0/1 from GUI + CLI.
5. `sensors` shows CPU/GPU temperatures in the GUI; `meson test` in dry mode passes without root.
6. No regression on Wayland/GNOME 50, no python portio/gi.

## 7. Explicit limits (do not promise)

- No 10-point curves or RPM per level (the Y520 EC does not have them, only on/off at 100%).
- No 4-zone RGB unless `lsusb 048d` shows up; the verified Y520 = white.
- No CPU/GPU overclocking in v1; only profiles through PPD + NVIDIA offload info.

## 8. Status (module D-build, 2026-10-11)

Real files verified with `ls -R`:

```
y520/:
  PLAN-Y520-NERVE-CENTER.md
  README.md                    # new (D)
  meson.build                  # new (D, top level)
  data/
    10-y520-kbd.rules          # new (D, udev ITE fallback)
    org.lenovo.Y520.conf       # exists (B)
    org.lenovo.Y520.policy     # exists (B)
    org.lenovo.Y520Center.desktop      # exists (C)
    org.lenovo.Y520Center.metainfo.xml # exists (C)
    y520d.service              # exists (B)
  src/
    cli/meson.build + y520-cli.cpp     # meson new (D), source exists (A)
    daemon/meson.build + y520d.cpp     # meson new (D), source exists (B)
    ec/meson.build + Y520EC.{h,cpp}    # meson new (D), sources exist (A)
    gui/meson.build + y520-center.cpp  # meson new (D), source exists (C)
  tests/meson.build + test_ec_dry.cpp  # meson new (D), source exists (A)
```

No pre-existing file (A/B/C) was modified; D only created
`meson.build` (top level + 5 submodules), `data/10-y520-kbd.rules` and `README.md`.

Pending (no sudo/apt attempted in this session):

```
sudo apt update && sudo apt install -y meson ninja-build g++ pkg-config \
  libgtk-4-dev libadwaita-1-dev libpolkit-gobject-1-dev libglib2.0-dev \
  lm-sensors power-profiles-daemon
meson setup build && ninja -C build
```

Verification `meson setup build --wipe` (2026-10-11): FAILS as expected —
`meson: command not found` (neither meson nor the `-dev` packages are installed).
Noted: retry after installing the dependencies.

## 9. Post dev-install verification (2026-10-11, Ubuntu 26.04.1, GNOME 50.1)

- `meson setup build --wipe`: OK (gtk4 4.22.4, adwaita 1.9.1, gio 2.88.0, gcc 15.2.0; systemd/udev with fallback).
- GUI fixes applied: `adw_preferences_page_add(page, g)` without `GTK_WIDGET()`, `show_error` with `AdwDialog*`, `adw_action_row_set_subtitle` on SwitchRows.
- `ninja -C build`: OK, 3 binaries (`y520-cli` 580K, `y520d`, `y520-center`).
- `meson test`: 1/1 OK (ec dry).
- `Y520_DRY=1 y520-cli status/check`: OK on 80WK (DMI LENOVO/80WK/Y520-15IKBN/chassis 10, 0xBD=0x00).
- Without real root: fails cleanly with exit 2 + ioperm/CAP_SYS_RAWIO message (expected).
- `desktop-file-validate`: OK, metainfo XML: OK.
- Pending: `sudo ./build/src/cli/y520-cli check` with real root + install (`meson install`) + test GUI/daemon.
- Real HW with sudo (2026-10-11, reported by the user): `ioperm OK on 0x62 and 0x66`, `read 0xBD=0x00`, `System supported`. Direct EC access works on the 80WK.
- GUI redesign as a replica of the original Glade (2026-10-11): non-resizable `ExtremeCooling4Linux` window, centered StackSwitcher + separators, pages `Fan Control` (title + SVG logo + `Enable Extreme Cooling` + Switch), `System` (9 Model/Bios/Board rows), `Readme` (original text), + extra `Energía`/`Teclado`, About button with the original v0.3 credits. Icons found (not generated): `weather-windy/battery-good/input-keyboard/computer/help-contents-symbolic` + legion SVG from LenovoLegionLinux in `data/icons/`. Daemon installed OK with `/usr` prefix, service active.
- GUI fix (2026-10-11): `daemon_system_info` used a stack `GVariantIter` with `g_variant_get(..., &iter)` → CRITICAL `is_valid_iter`; changed to a heap `GVariantIter*` as the API requires. Verified: builds, `meson test` 1/1.
- Wayland window fix (2026-10-11): without a HeaderBar there are no CSD buttons (close/min/max) and the stack stretched the window. Added `AdwHeaderBar`, `resizable=TRUE`, stack inside a `GtkScrolledWindow`. D-Bus writes (Set/Toggle) with a 60 s timeout instead of 5 s (the polkit prompt took longer than 5 s and the button seemed not to work).
- Daemon polkit fix (2026-10-11): `CheckAuthorization` requires `((sa{sv})sa{ss}us)` with double parentheses; the builder used `(sa{sv}sa{ss}us)` → `InvalidArgs`, denying every Set/Toggle. Fixed `g_variant_builder_init`. Verified: builds, `meson test` 1/1.
- Double prompt/dialog fix (2026-10-11): when a Set failed, the refresh reverted the switch and that programmatic change re-triggered `notify` → a second Set (double password + double error). The three refreshes now guard the programmatic change with `*_changing`. Verified: builds, `meson test` 1/1.
- polkit reply fix (2026-10-11): this polkitd returns `((bba{ss}))` instead of `(bba{ss})`; the call now uses `reply_type NULL` and parses both forms defensively. Verified: builds, `meson test` 1/1.
- Single password + richer GUI (2026-10-11): single polkit action `org.lenovo.Y520.manage` with `auth_admin_keep` (one prompt for cooling/battery/keyboard); 620x800 window with scrolling; `CPU (per-core usage)` section with `GtkLevelBar` + live % every 2 s from `/proc/stat`; live temperatures too (one bar per sensor + °C, scaled to `temp_max/crit`); About with details + GPL license only (no credits). Verified: builds, `meson test` 1/1.
- Keyboard by real maximum (2026-10-11): this Y520 has `max_brightness=1` (Off/On only, no "High"; Fn+Space confirms it at firmware level). Combo and CLI now used 0–detected max (`Off/On` here) instead of a fixed 0–2. Verified: `kbd status` → `(0-1)`, `kbd 2` rejected.
- Keyboard 3 levels restored (2026-10-11, on request): Off/Low/High like the firmware; UI note that through sysfs High equals On (max 1). CLI accepts 0–2 with a warning when it clamps. Verified: builds, `meson test` 1/1.
- Repository on GitHub (2026-10-11): https://github.com/ArkSentinel/y520-center — renamed to **Y520 Center** (user-visible names + package `y520-center`; internal IDs `org.lenovo.Y520*` unchanged), ArkSentinel identity + noreply, branch `main` + tag `v0.1.0` pushed. CI and Release .deb in progress.
- Release v0.1.0 published with `y520-center_0.1.0_amd64.deb`. Repository About (description + topics) done. Versioned wiki in `doc/wiki/` pending provisioning (create the first page on the web). README with icon + 5 screenshots (`doc/screenshots/`) provided by the user.

## 10. English + GNOME HIG redesign (2026-11-27)

See `PLAN-GNOME-REDESIGN.md` (workstreams A and B; workstream C, custom fan speed, not done: the Y520 EC has no known fan-speed register).

- **English everywhere**: code comments, logs, D-Bus errors, CLI messages (no more ES/EN pairs), polkit message, desktop entry, metainfo, README, wiki (pages renamed), this document. gettext set up with English as the source (`po/`); the desktop entry and metainfo are merged through `i18n.merge_file`.
- **GUI rewritten** into `src/gui/` (main, window, daemon-client, sysfs, one file per page) with GtkBuilder `.ui` files in a GResource. Same features as before.
  - Window: `AdwToolbarView`, `AdwViewSwitcher` in the header bar, `AdwViewSwitcherBar` at the bottom below 550 sp (`AdwBreakpoint`), primary menu with About, `AdwBanner` for the read-only fallback. Every tab is an `AdwPreferencesPage` (standard clamp and spacing); no manual margins, spacer labels or separators.
  - Cooling: switch row with status subtitle (the duplicate Toggle button and the logo are gone), "About Extreme Cooling" dialog (the former Readme tab), temperatures moved here with friendly names and per-core readings in an expander.
  - Battery: conservation switch + separate Charge / State / Power Mode rows. Keyboard: combo + group description. System: property rows (Lenovo model name shown correctly), per-thread usage in an expander.
  - **Asynchronous D-Bus**: the window no longer freezes while polkit asks for the password; switches use GTK delayed state; errors become toasts (cancelled authentication → "Not authorized", other failures → "Details"). The daemon is watched with `g_bus_watch_name`, so the banner follows the service.
  - Fixes: the battery row ignored peripherals' batteries only by luck (now skips `scope=Device`, e.g. wireless mice); NVMe sensors with a bogus 65261 °C limit now use 100 °C.
  - API capped at GLib 2.80 / GTK 4.14 / libadwaita 1.5 (Ubuntu 24.04 CI) through `*_VERSION_MAX_ALLOWED`.
- `meson test` also validates the desktop file and the metainfo. Verified: builds with no warnings, 3/3 tests OK, app runs with no GTK warnings against the installed daemon.

## 11. Rename to Legate 520 (2026-11-28)

- **Name**: *Legate 520* (a legate commanded a Roman legion; 520 for the Y520). "Lenovo" and "Legion" are Lenovo trademarks and Flathub forbids vendor names and logos in an app's name or icon, so neither is used. README and metainfo state that the project is not affiliated with Lenovo.
- **IDs**: app ID `io.github.francesco_sartori.Legate520`, tied to `github.com/francesco-sartori/Legate520` (Flathub verifies io.github IDs through the repository owner's GitHub login; the dash in the username becomes an underscore). Desktop file, metainfo, icon, GResource prefix and gettext data follow it.
- **D-Bus / polkit**: daemon name, object path and interface `io.github.francesco_sartori.Legate520` (`/io/github/francesco_sartori/Legate520`); polkit action `io.github.francesco_sartori.Legate520.manage`. The daemon **also** owns the legacy `org.lenovo.Y520` and exports the same API at `/org/lenovo/Y520`, emitting signals on both, so 0.1.0 clients keep working. The old polkit action is gone (local polkit rules for it must be rewritten).
- **Package and version**: the `.deb` is now `legate520` (Debian names are lowercase), version **0.1.0** as a new project, built as `legate520_0.1.0_amd64.deb`. It declares `Conflicts`/`Replaces`/`Provides: y520-center`, so `apt install ./legate520_…deb` removes the old package and takes over its files. `mkdeb.sh` takes its default version from `meson.build` (no longer `git describe`, which picked up the old `v0.1.0` tag). Binaries (`y520d`, `y520-cli`, `y520-center`) and the systemd unit keep their names for now. The `.deb` postinst now restarts `y520d` (an upgrade otherwise kept the old daemon under the old name until reboot), and a prerm stops and disables it on removal.
- **Look**: new original icon (grey low-poly square, red fan) and a seamless low-poly grey window background, light and dark tiles, off in high contrast. Both come from `tools/generate-artwork.py`. The background deliberately departs from the GNOME HIG at the owner's request. Dark/high-contrast switching is done from code (AdwStyleManager → CSS classes) because `style-dark.css` is deprecated in libadwaita ≥ 1.6 and media queries need GTK 4.16.
- **Flathub**: a Flatpak cannot ship the root daemon, polkit policy, D-Bus system config, systemd unit or udev rule, and Flathub rejects apps whose core function relies on host components; acceptance would be case by case. The `.deb` stays the primary distribution.

## 12. Daemon hardening before the first Legate 520 release (2026-11-28)

- polkit `CheckAuthorization` is asynchronous (5 min limit): a password dialog left open no longer blocks other callers (UAT D1).
- Extreme Cooling: at most one real change every 10 s (`LimitsExceeded` otherwise, GUI toast "Changed too recently"); requests for the current state write nothing (D2).
- Dry mode simulates conservation and keyboard backlight in memory; a dry daemon never writes real sysfs (D3).
- sysfs writes check `fprintf`/`fclose` and are read back; `GetKbdBacklight` returns an error when unreadable (D6, D7).
- EC access only when DMI is `LENOVO` / `80WK`; elsewhere cooling calls return `NotSupported` and the GUI banner says the laptop is not supported (D9).
- Copyright lines credit "Y520 Center contributors (ArkSentinel)" for the original code, plus Francesco Sartori.
- Git history restarted in `francesco-sartori/Legate520` with a single import commit pointing at `ArkSentinel/y520-center` 5de14fa.
- GUI binary renamed to `legate520` (owner's request, so the app starts by typing its name); `y520-center` stays as a symlink alias for scripts and old launchers. The desktop file runs `legate520` and has `legate520` as a search keyword. `y520d`, `y520-cli`, the systemd unit and the gettext domain keep their names.
- Hardware UAT K1 (2026-11-28): the 80WK firmware applies keyboard backlight writes 15-30 ms late, so the immediate read-back failed although the change worked (GUI showed an error and snapped back to the wrong level). The daemon now re-reads every 20 ms for up to 500 ms, asynchronously, for keyboard backlight and conservation mode; it still fails the call if the value never arrives. The Keyboard tab now follows sysfs on the 2 s tick (Fn+Space, CLI).
- Keyboard tab is now an on/off switch (owner's decision, 2026-11-28). Measured with the owner: Off = 0, Low = 1, High = 1 in sysfs, UPower and the ideapad debugfs `HALS` word, so the app can neither set High nor tell it from Low. The switch turns the backlight on (Low) or off and follows Fn+Space; the row subtitle points to Fn+Space for Low/High. The D-Bus API (`SetKbdBacklight u`) is unchanged.
- Top bar icon and start at login (owner's request, 2026-11-29). GNOME has no tray; Ubuntu ships the AppIndicator extension, which hosts StatusNotifierItems. libayatana-appindicator needs GTK 3 (can't share a process with GTK 4) and the GLib-only variant isn't in Ubuntu 24.04, so `src/gui/tray.cpp` implements org.kde.StatusNotifierItem + com.canonical.dbusmenu with GIO. Menu: Open Legate 520, Extreme Cooling (checkmark), Quit; the icon becomes a solid disc with the fan cut out while Extreme Cooling is on (owner's choices). Preferences dialog with "Run in Background" and "Start at Login" (GSettings, both off by default); start at login writes `~/.config/autostart/<app id>.desktop` running `legate520 --background`. The daemon client now lives with the app instead of the window; errors while hidden become notifications. Without a host, a hidden instance quits after 15 s rather than linger invisible. Another deliberate GNOME HIG deviation (GNOME discourages tray icons).
