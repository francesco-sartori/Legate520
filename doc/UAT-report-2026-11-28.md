# UAT report: Legate 520 0.1.0 (2026-11-28)

Revision tested: `132b4ce` (`francesco-sartori/Legate520`, `main`), package
`legate520_0.1.0_amd64.deb` built by `packaging/mkdeb.sh`. Test plan:
[UAT.md](UAT.md).

## Verdict

**No Critical or High defects found.** Every test that could run without root
or real hardware writes passed, after two fixes to the test harness (not to
the app; see *Notes on the method*). Five Low findings and one Info note, plus the two open
defects D4 and D5 from the plan, are listed below. They don't block a
release.

**Release still blocked on the hardware part of the UAT**: the E2 tests need
the package installed (root) and your polkit password, and the project rules
forbid an agent from toggling Extreme Cooling on the real laptop. They are
listed under *Not run*.

| | Count |
|---|---|
| Run, passed | 33 |
| Run, passed with a finding (UAT-1 to UAT-6) | 6 |
| Run, measured an open defect (D4, D5) | 2 |
| Not run (needs you / root / a VM) | 37 |

## Hardware safety

- No EC write was made on the real laptop. Every daemon used in testing ran
  with `Y520_DRY=1` as an unprivileged user on a private D-Bus bus. A guard
  in the harness refused to start unless `DBUS_SYSTEM_BUS_ADDRESS` pointed to
  that bus.
- The only real-hardware interaction was read-only: DMI and sensor files, the
  CLI's `status`/`check` (which stop at `ioperm` without root, before any port
  access) and two `RequestName` calls on the system bus (both refused).
- The battery and keyboard files were never written. After the tests:
  `conservation_mode` = 0 and keyboard backlight = 1, as before.
- GNOME settings were kept in memory (`GSETTINGS_BACKEND=memory`); the
  desktop's settings were not touched.

## Results

E0 = dry daemon on a private bus (fake polkit where noted). E2-ro = real
laptop, read-only. Static = package and data files.

### Daemon (E0)

| Test | Result | Evidence |
|---|---|---|
| M8 wrong types / arity | PASS | `"x"` for `b`, `-1` for `u`, extra argument and no argument all rejected (`InvalidArgs` from the server for the raw `dbus-send`); daemon kept running |
| M9 boundaries | PASS | `SetKbdBacklight` 0 → 0; 2, 3 and 4294967295 → clamped to max (2); no wrap-around |
| M10 unknown method / path / interface | PASS | `UnknownMethod` for each; introspection shows only the documented API at both paths |
| M11 read flood | PASS | 8 × 500 parallel `GetExtremeCooling` in 5 s, RSS 7900 → 7920 KB, daemon alive |
| M12 write flood | PASS | 200 alternating `SetExtremeCooling`: 1 real change, 100 `LimitsExceeded`, 99 no-ops |
| M13 polkit held open | PASS | `GetExtremeCooling` answered in 0.0 s while a `Set` waited 5 s on polkit |
| M14 client killed mid-call | PASS | daemon unaffected, next call answered |
| B4 / D3 dry writes | PASS | dry `SetConservation`/`SetKbdBacklight` succeed in memory; real files unchanged |
| polkit denial | PASS | `AccessDenied`, journal line "polkit denied … for :1.x" |
| P2b legacy API (E0 part) | PASS | `org.lenovo.Y520` at `/org/lenovo/Y520` answers; `ExtremeCoolingChanged` emitted on both paths |
| M15 environment injection | PASS (by design) | the daemon reads only its own environment; `Y520_DRY` in a client's environment has no effect |

### GUI (E0, real app window in a headless GNOME Shell, driven by code)

| Test | Result | Evidence |
|---|---|---|
| G1 start | PASS | no banner, switch reflects the daemon (off) |
| F2 turn Extreme Cooling on (E0 variant) | PASS | one polkit call, switch commits after reply, daemon `true` |
| Rate limit in the GUI | PASS | second change within 10 s: switch snaps back, toast "Changed too recently, try again in a few seconds" |
| F5 polkit denied (E0 variant) | PASS, finding UAT-2 | switch snaps back, daemon unchanged |
| W6 double click while pending | PASS | three switch changes → one polkit call, switch and daemon agree |
| W4 daemon frozen (`SIGSTOP`) with a write pending | PASS | longest main-loop gap 92 ms over 6 s; after `SIGCONT` the write completes and the switch commits |
| W1 daemon gone | PASS, finding UAT-1 | banner "System service is not running…", switch insensitive |
| W2 daemon back | PASS | banner hidden, controls usable again, no restart needed |
| W3 daemon killed while a write waits on polkit | PASS | switch snaps back, longest gap 107 ms, banner shown |
| G7 daemon running but EC unreachable | PASS, finding UAT-3 | banner shown, settings read-only |
| G8 recovery | PASS | banner hidden after the dry daemon is back |
| W14 narrow window (360 px) | PASS | bottom view switcher, no clipped text |
| W14 high contrast (dark) | PASS | pattern removed, plain background, readable |
| Background, light and dark | PASS | correct tile at startup in each style (live switching is W16, not run) |

### CLI

| Test | Result | Evidence |
|---|---|---|
| C1 help / status (real, unprivileged) | PASS | usage, exit 1; `status`/`check` exit 2 with "ioperm failed … root or CAP_SYS_RAWIO required"; `conservation status` → off (0); `kbd status` → 1 (0-1) |
| C2 write subcommands (dry + redirected sysfs) | PASS, finding UAT-5 | `enable`/`status`/`toggle` exit 0; `conservation on` → file 1; `kbd 2` → file 2 |
| C3 invalid arguments | PASS | `kbd 99`, `kbd -1`, `kbd abc`, `conservation maybe`, unknown command → usage, exit 1, file unchanged |
| M16 malformed sysfs | PASS, finding UAT-6 | no crash for huge numbers, empty or binary content |
| Dry-run log | PASS, finding UAT-4 | — |

### Real laptop, read-only (E2-ro)

| Test | Result | Evidence |
|---|---|---|
| S1 System tab vs hardware | PASS | model "Lenovo Y520-15IKBN", 80WK, LENOVO, BIOS 4KCN45WW 01/11/2019, board Provence-5R1 / SDK0J40709 WIN: identical to `/sys/devices/virtual/dmi/id` |
| F8 temperatures vs `sensors` | PASS | Processor 42 °C vs Package 42.0; Chipset 47–48; SSD 26/26/33 vs 26.9/26.9/32.9; Wi-Fi 44 vs 44.0 |
| M6 own the bus names as a user | PASS | both `io.github.francesco_sartori.Legate520` and `org.lenovo.Y520` refused by the system bus policy |

### Package and data (static)

| Test | Result | Evidence |
|---|---|---|
| CI on Ubuntu 24.04 | PASS | build, 3/3 tests, `.deb` ([run 46185462331](https://github.com/francesco-sartori/Legate520/actions/runs/46185462331)) |
| Desktop file, metainfo | PASS | `desktop-file-validate`, `appstreamcli validate` (meson test) |
| XML well-formed | PASS | polkit policy, D-Bus config, metainfo, 6 `.ui` files |
| M5 polkit defaults | PASS | `auth_admin` / `auth_admin` / `auth_admin_keep`; never `yes` |
| M7 file owners / modes | PASS | all `root:root`, binaries 0755, data 0644 |
| P1/P2 install and upgrade (apt simulation) | PASS | `Remv y520-center [0.1.0]`, `Inst legate520 (0.1.0)`: one step |
| P4 systemd exposure | MEASURED: D5 open | `systemd-analyze security`: 7.2 MEDIUM |
| P6 udev rule | MEASURED: D4 open | still `MODE="0666"` for 048d:c963/c965 |

## Findings

| Id | Sev | Finding | Suggested fix |
|---|---|---|---|
| UAT-1 | Low | With the daemon gone, the Extreme Cooling switch keeps showing the last known state (for example **on**, greyed out) next to "Unavailable while the system service is not running". The state is really unknown. | Show the switch off (or hide the knob state) while unavailable; the subtitle already explains why |
| UAT-2 | Info | Two errors in quick succession: the second toast ("Not authorized…") waits until the first one is dismissed (libadwaita queues toasts). Not a bug | None, or dismiss the previous toast before showing a new one |
| UAT-3 | Low | When the daemon runs but cannot reach the EC (for example without `CAP_SYS_RAWIO`), the banner says "System service is not running", which is wrong | A third banner text, for example "The system service cannot access the hardware" |
| UAT-4 | Low | `Y520EC` dry-run log prints the register in decimal with a hex prefix: `ec_read(0x189)` means 189 = `0xBD`. Correct register, misleading log | Format with `%02X` |
| UAT-5 | Low | `y520-cli kbd` accepts 0–2 regardless of `max_brightness` (1 on this laptop) and says "set to 2"; the kernel clamps it to 1 | Clamp to `max_brightness` and report the real value, as the daemon does |
| UAT-6 | Low | `y520-cli` with malformed sysfs content: `conservation status` reports "off (0)" for garbage and `kbd status` prints the raw text. Only reachable through the test overrides | Report "unknown" and exit non-zero |
| D4 | Medium (open) | udev rule makes the USB ITE keyboard controller world-writable | Drop `MODE="0666"`, keep `TAG+="uaccess"` (or drop the rule) |
| D5 | Medium (open) | systemd unit exposure 7.2 | Add sandboxing (`NoNewPrivileges`, `ProtectSystem=strict`, `ProtectHome`, `PrivateTmp`, `RestrictAddressFamilies=AF_UNIX`, …), then retest on hardware |

## Not run (needs you, root or a VM)

| Tests | Why |
|---|---|
| F1–F7 on the real daemon (switch, fans audible, cancel and wrong password in the real polkit dialog, dialog text) | needs the installed package and your password; agents must not toggle Extreme Cooling on the laptop |
| B1–B3 battery, K1–K3 keyboard on real sysfs | real writes need root through the installed daemon |
| S2 load, S3 SMT off | load and BIOS changes on your hardware |
| C2 real writes through the CLI | root |
| W5 real polkit prompt open 5 min, W7 suspend, W8 reboot, W10 two instances on the real desktop, W11 unload `ideapad_laptop`, W12 no polkit agent, W13 disk full | real session, root or a VM |
| W9 non-Y520 machine | needs a VM (do not use another real laptop) |
| W15 keyboard-only + Orca, W16 live theme switching | interactive desktop |
| M1–M4 unauthorized user, cached authorization | needs a throwaway user (`sudo useradd`) and the real polkit |
| P1–P3 real install, upgrade, remove; P2b on the real bus | root (`sudo apt install ./legate520_0.1.0_amd64.deb`) |
| P5 lintian | `lintian` not installed |
| P6 `udevadm test` | root or a VM |

## Notes on the method

- GUI tests used a harness compiled from the app's own sources (the real
  window and pages), run in a headless GNOME Shell. It changes switches the
  same way a click does (`gtk_switch_set_active` → `state-set`), checks
  switch and daemon state, and measures main-loop gaps every 50 ms.
- Two harness problems were found and fixed during the run. Neither was a
  problem in the app:
  1. A restarted daemon kept the harness's output pipe open, so a synchronous
     helper call never returned.
  2. The battery switch reads the **real** `conservation_mode` (correct for
     the GUI), while the dry daemon only changes its in-memory copy (D3 fix),
     so double-click and recovery tests were moved to the Extreme Cooling
     switch, whose state comes from the daemon. Those tests wait out the 10 s
     rate limit.
- The fake polkit allows or denies on command and can delay its answer. It
  runs only on the private bus.

## Addendum: first hardware session (E2), 2026-11-28 evening

Run by the owner on the Y520 with `legate520` 0.1.0 installed over
`y520-center` 0.1.0.

| Test | Result | Notes |
|---|---|---|
| P1/P2 install over `y520-center` | PASS | one `apt install` step; daemon restarted, owns both names; desktop file and icon installed |
| P1 launch from the GNOME overview | FAIL → fixed | `DBusActivatable=true` but no session D-Bus service file; added `io.github.francesco_sartori.Legate520.service`. Retested: PASS |
| Start by typing `legate520` | Changed | GUI binary renamed `legate520` (alias `y520-center`), `legate520` search keyword |
| F2/F3 Extreme Cooling on/off | PASS | logged by the daemon |
| B1/B2 conservation on/off | PASS | |
| K1 keyboard levels | FAIL → fixed (UAT-7, High) | the firmware applies writes 15-30 ms late; the immediate read-back failed although the light changed, and the GUI then showed the old level. The daemon now re-reads for up to 500 ms (keyboard and conservation) |
| K1/K2 levels from software | Changed | Off = 0, Low = 1, High = 1 (sysfs, UPower, ideapad debugfs). The Keyboard tab is now an on/off switch that follows Fn+Space |

Still to run after the fixes: K1/K2 retest with the switch, F4-F7, B3, K3,
W5, W7, W8, W10-W13, W15, W16, M1-M4, P3.
