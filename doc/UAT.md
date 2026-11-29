# User Acceptance Test plan

Target: Lenovo Legion Y520-15IKBN (80WK), Ubuntu 24.04+ with GNOME.
Covers the GUI, the daemon `y520d`, the CLI `y520-cli` and the `.deb` package.

## 0. Hardware safety rules (mandatory)

These rules override every test case below. If a step would break one, skip
the step and record it as **Blocked (safety)**.

1. **Only three hardware writes are ever allowed:** EC register `0xBD` with
   `0x40`/`0x00` (through the daemon or CLI), `conservation_mode` with `0`/`1`,
   and `kbd_backlight` with `0..max_brightness`. Never use `ec_sys`,
   `ectool`, `outb`, `/dev/port`, `isaset`, `acpi_call` or any other EC/ACPI
   writer, not even to "check something".
2. **Fuzzing, flooding, crash and kill tests run only in environment E0**
   (dry daemon on a private bus, see §2). They never run against the real
   daemon.
3. **Never run a dry-mode daemon as root.** Since the D3 fix a dry daemon
   simulates every write in memory, but it also skips polkit when polkit is
   unreachable; running it unprivileged keeps a second line of defense.
4. **On real hardware, malicious calls must request the current state** (for
   example `SetExtremeCooling false` while it is already off). That way, even if
   authorization wrongly succeeds, nothing changes physically.
5. **Extreme Cooling limits:** at most 10 minutes on per session, at least
   60 s between two toggles, at most 10 toggles per test day. It
   reduces fan lifespan when abused.
6. **Thermal abort:** watch `sensors` (or the System tab) during any load.
   Stop the load immediately if the CPU package goes above **90 °C** or any
   fan reads 0 RPM under load. Load tests use ordinary loads (a build, a video), never a
   synthetic torture test longer than 2 minutes.
7. **Never kill or stop the real daemon while a write is in progress** (polkit
   prompt confirmed, switch still pending). An interrupted EC transaction is
   tested only in E0.
8. Before starting a session on real hardware, write down the current state
   (`y520-cli status` or the three Get methods) and restore it at the end.
9. Keep the laptop on AC with the battery above 30 % for every test on real
   hardware.

## 1. Entry and exit criteria

**Entry:** clean build with zero warnings, `meson test` passes, `.deb` built
with `packaging/mkdeb.sh`, changes committed so the tested revision is known.

**Exit:** every test in §3–§6 is Pass or has an accepted defect, all
**Critical**/**High** defects fixed and retested, safety rules never broken,
and the real hardware ends in the state it started in.

Severity: **Critical** = hardware risk or privilege escalation; **High** =
denial of service, wrong state shown to the user, data loss; **Medium** = broken
feature with workaround; **Low** = cosmetic.

## 2. Environments

| Id | What | Used for |
|---|---|---|
| E0 | Dry daemon (`Y520_DRY=1`) on a private D-Bus bus, run as your normal user | Fuzzing, flooding, crashes, kill tests, GUI behavior without hardware |
| E1 | (optional) Ubuntu 24.04 VM | Install/upgrade/uninstall, "not a Y520" behavior |
| E2 | The real Y520 with the `.deb` installed | Functional and authorization tests within §0 |

### Setting up E0

```sh
S=$(mktemp -d)
cat > "$S/bus.conf" <<'EOF'
<!DOCTYPE busconfig PUBLIC "-//freedesktop//DTD D-BUS Bus Configuration 1.0//EN"
 "http://www.freedesktop.org/standards/dbus/1.0/busconfig.dtd">
<busconfig><type>custom</type><listen>unix:tmpdir=/tmp</listen><auth>EXTERNAL</auth>
<policy context="default"><allow user="*"/><allow own="*"/>
<allow send_destination="*"/><allow receive_sender="*"/></policy></busconfig>
EOF
dbus-daemon --config-file="$S/bus.conf" --fork --print-address=1 --print-pid=1 > "$S/bus.txt"
export DBUS_SYSTEM_BUS_ADDRESS=$(head -1 "$S/bus.txt")
[ "$(id -u)" -ne 0 ] || { echo "Do not run E0 as root"; exit 1; }
Y520_DRY=1 build/src/daemon/y520d &      # dry daemon, unprivileged
build/src/gui/legate520 &                # GUI talks to the dry daemon
# Helper: c GetExtremeCooling / c SetExtremeCooling true
c() { gdbus call --system -d io.github.francesco_sartori.Legate520 -o /io/github/francesco_sartori/Legate520 -m "io.github.francesco_sartori.Legate520.$@"; }
# Teardown: kill %1 %2; kill "$(sed -n 2p "$S/bus.txt")"
```

Because `DBUS_SYSTEM_BUS_ADDRESS` points to the private bus, nothing in E0
reaches the real `y520d` or the EC.

## 3. Functional tests

### 3.1 Cooling tab

| # | Env | Steps | Expected |
|---|---|---|---|
| F1 | E2 | Open the app | Switch shows the real state (same as `GetExtremeCooling`) |
| F2 | E2 | Turn Extreme Cooling on, enter password | Prompt appears, window stays responsive, switch commits only after reply, fans audibly ramp up, `GetExtremeCooling` → true |
| F3 | E2 | Wait ≥60 s, turn it off | Fans return to normal, state false |
| F4 | E2 | Turn on, **cancel** the polkit prompt | Switch snaps back, no error dialog (at most a quiet toast) |
| F5 | E2 | Turn on, type a wrong password 3 times | Switch snaps back, toast explains authorization failed |
| F6 | E2 | Change the state with `y520-cli` while the window is open | Window updates within ~2 s |
| F7 | E2 | Confirmation dialog for Extreme Cooling (if shown) | Text is clear, Cancel does nothing, Escape = Cancel |
| F8 | E2 | Temperatures and fan rows during a normal build | Values plausible, update every 2 s, no jumps to 0 or -1000 |

### 3.2 Battery tab

| # | Env | Steps | Expected |
|---|---|---|---|
| B1 | E2 | Turn conservation mode on | `cat …/conservation_mode` → 1; charging stops around 60 % |
| B2 | E2 | Turn it off | File → 0; charging resumes |
| B3 | E2 | Unplug AC while the tab is open | Status/percentage update, no warnings |
| B4 | E0 | Toggle conservation | Write succeeds in the dry daemon's memory; the real `conservation_mode` file is unchanged (the GUI tick then shows the real value again) |

### 3.3 Keyboard tab

| # | Env | Steps | Expected |
|---|---|---|---|
| K1 | E2 | Turn the backlight switch off and on a few times | Backlight changes, no error; file matches (0 off, 1 on) |
| K2 | E2 | Cycle Off/Low/High with **Fn+Space** while the app is open | Switch follows within ~2 s (on for Low and High) and does not fight the change |
| K3 | E2 | Lid closed/open, suspend/resume, then read the level | App and hardware agree |

### 3.4 System tab

| # | Env | Steps | Expected |
|---|---|---|---|
| S1 | E2 | Open the tab | DMI, BIOS, CPU and memory info correct (compare with `sudo dmidecode`, `lscpu`) |
| S2 | E2 | Run a build | Per-CPU bars move, no lag in the window |
| S3 | E2 | Hotplug CPUs is not expected; disable SMT in BIOS once (optional) | Row count matches online CPUs, no crash |

### 3.5 Top bar icon and background mode

| # | Env | Steps | Expected |
|---|---|---|---|
| T1 | E0 | `legate520 --background` with Run in Background off | Exits at once, no window |
| T2 | E0 | Same with it on but no StatusNotifierWatcher | Hidden instance quits after ~15 s |
| T3 | E0/E2 | Preferences → Run in Background on, close the window | Window hides, fan icon in the top bar, process keeps running |
| T4 | E0/E2 | Icon menu → Extreme Cooling | Password prompt (E2); daemon state, checkmark and icon (solid disc) follow; again after ≥60 s turns it off |
| T5 | E0/E2 | Icon menu → Open Legate 520, then click the app in the overview | Same window comes back each time, no second instance |
| T6 | E2 | Start at Login on, log out and in | Icon appears without a window; `~/.config/autostart/<app id>.desktop` exists |
| T7 | E0/E2 | Start at Login off / Run in Background off | Autostart file removed; closing the window quits |
| T8 | E2 | While hidden, make a change fail (e.g. cancel the polkit prompt from the menu, or toggle twice within 10 s) | Desktop notification instead of a toast |
| T9 | E0/E2 | Icon menu → Quit | Process exits, icon disappears |

### 3.6 CLI

| # | Env | Steps | Expected |
|---|---|---|---|
| C1 | E2 | `y520-cli --help`, `status` | Clear English output, exit code 0 |
| C2 | E2 | Every write subcommand | Same behavior and errors as the GUI; non-zero exit on failure |
| C3 | E0 | Invalid arguments (`kbd 99`, `kbd -1`, `kbd abc`, unknown command) | Usage error, non-zero exit, nothing written |

## 4. Worst-case and resilience tests

| # | Env | Scenario | Expected |
|---|---|---|---|
| W1 | E2 | Daemon not running: `sudo systemctl stop y520d` (nothing pending), open the app | Clear "service unavailable" state, read-only info still shown, no crash. Restart the daemon: app recovers without restart |
| W2 | E2 | Restart daemon while the window is idle | App reconnects; state still correct |
| W3 | E0 | Kill the dry daemon while a Set call is pending | Switch snaps back, error toast, no freeze |
| W4 | E0 | `kill -STOP` the dry daemon, then toggle a switch; `kill -CONT` after 2 min | Window never freezes; call times out or completes cleanly |
| W5 | E2 | Leave the polkit prompt open for 5 min, then confirm | Window stays responsive; write applies; no duplicate write |
| W6 | E2 | Double-click a switch quickly | Exactly one polkit prompt, one write |
| W7 | E2 | Suspend with Extreme Cooling **on**, resume | State after resume read back correctly; document whether firmware resets it |
| W8 | E2 | Reboot with Extreme Cooling on | Document state after boot; app shows the real value |
| W9 | E1 | Install on a non-Y520 machine / VM | Journal says "unsupported hardware … the EC will not be touched"; cooling calls return `NotSupported`; banner says "This laptop is not supported". **Do not run on another real laptop** |
| W10 | E2 | Two GUI windows/instances at once | Single instance (app activates) or both stay consistent |
| W11 | E2 | Missing sysfs (`sudo modprobe -r ideapad_laptop` – only if no other device depends on it; reload afterwards) | Battery/keyboard rows show unavailable; no crash |
| W12 | E2 | No polkit agent (run app from a TTY/SSH session with `DISPLAY` unset) | App/CLI reports "not authorized" quickly; nothing hangs |
| W13 | E2 | Disk full / read-only `$HOME` (use a VM if unsure) | App still starts (no settings write crash) |
| W14 | E2 | Dark mode, high contrast, large text, 360 px narrow window | Readable, no clipped text, layout adapts |
| W16 | E2 | Switch light ↔ dark ↔ high contrast in Settings while the window is open | Background tile follows at once (light tile, dark tile, none in high contrast); text stays readable over the pattern |
| W15 | E2 | Keyboard-only navigation and Orca screen reader | Every control reachable and labelled |

## 5. Malicious-use and security tests

Remember §0 rules 2–4: floods and fuzzing in E0; on E2 only calls that must be
denied and that request the current state.

### 5.1 Authorization (E2)

Create a throwaway user for these tests and delete it at the end:
`sudo useradd -m uattest` … `sudo userdel -r uattest`.

| # | Steps | Expected |
|---|---|---|
| M1 | As `uattest` (no active session): `sudo -u uattest gdbus call --system -d io.github.francesco_sartori.Legate520 -o /io/github/francesco_sartori/Legate520 -m io.github.francesco_sartori.Legate520.SetExtremeCooling <current state>` | `AccessDenied`; journal shows "polkit denied" |
| M2 | Same for `SetConservation <current>` and `SetKbdBacklight <current>` | `AccessDenied` |
| M3 | As `uattest`, call every **Get** method and `GetSystemInfo` | Allowed (reads); no sensitive data beyond DMI/levels |
| M4 | From your own session, authorize once (auth_admin_keep), then within 5 min call `SetKbdBacklight <current>` from a *different* process (`gdbus`) | Document whether the cached authorization applies to other processes in your session |
| M5 | `pkaction --verbose --action-id io.github.francesco_sartori.Legate520.manage` | Defaults are `auth_admin`/`auth_admin_keep`; never `yes` |
| M6 | Try to own the bus name as a user: `gdbus` script or `python3 -c` that calls `RequestName io.github.francesco_sartori.Legate520` on the system bus | Refused by D-Bus policy (only root may own it) |
| M7 | Check files: `ls -l /usr/bin/y520d /usr/share/polkit-1/actions/io.github.francesco_sartori.Legate520.policy /usr/share/dbus-1/system.d/io.github.francesco_sartori.Legate520.conf` | Owned by root, not writable by others |

### 5.2 Input fuzzing and flooding (E0 only)

| # | Steps | Expected |
|---|---|---|
| M8 | Wrong types and arity: `c SetExtremeCooling '"x"'`, `c SetKbdBacklight -- -1`, `c SetExtremeCooling true false`, raw `dbus-send` with no args | Rejected by D-Bus type checking; daemon keeps running |
| M9 | Boundary values: `c SetKbdBacklight 0`, `max`, `max+1`, `4294967295` | Clamped to max or rejected; never wraps around |
| M10 | Unknown methods, wrong interface, wrong object path, `Introspect` | Clean errors; introspection lists only the documented API |
| M11 | Flood reads: `for i in $(seq 10000); do c GetExtremeCooling >/dev/null; done` with 8 parallel loops | Daemon stays responsive, memory flat (`ps -o rss`) |
| M12 | Flood writes: 1000 × `SetExtremeCooling true/false` alternating | At most one real change every 10 s; the others get `LimitsExceeded`; asking for the current state is a no-op. GUI shows "Changed too recently" toast |
| M13 | Hold a polkit check open: on a dry daemon with a fake slow polkit, call a Set and in parallel a Get | Get answers at once while the Set waits (verified 2026-11-28: 0.0 s vs 5 s) |
| M14 | Disconnect the client mid-call (Ctrl+C on `gdbus` while a Set is pending) | Daemon keeps running, no leaked state |
| M15 | Environment injection: set `Y520_DRY=1` in your user environment and start the **real** GUI/CLI against the real daemon | No effect on the daemon (it reads only its own environment) |
| M16 | Malformed sysfs: in E0 point the CLI at a crafted file via `Y520_CONSERVATION_PATH` containing `999999999999999999999`, empty, binary junk | Clean error, no crash, no out-of-range write |

### 5.3 Packaging and system integration (E1, then E2)

| # | Steps | Expected |
|---|---|---|
| P1 | Fresh install of the `.deb` | Daemon enabled and running; app in the overview; icon shown |
| P2 | Upgrade from 0.1.0: `sudo apt install ./legate520_<ver>_amd64.deb` with `y520-center` 0.1.0 installed | `y520-center` is removed and `legate520` installed in one step; Daemon restarted with the new binary; `busctl --system list` shows both `io.github.francesco_sartori.Legate520` and `org.lenovo.Y520`; old `org.lenovo.Y520Center` desktop/metainfo/icon and `org.lenovo.Y520.policy`/`.conf` files gone; one launcher named Legate 520 in the overview |
| P2b | After the upgrade, call the **legacy** API: `gdbus call --system -d org.lenovo.Y520 -o /org/lenovo/Y520 -m org.lenovo.Y520.GetExtremeCooling` | Same answer as the new name; legacy Set calls ask for the new polkit action |
| P3 | `apt remove`, then `apt purge` | Daemon stopped, unit/policy/D-Bus files removed, no orphan processes |
| P4 | `systemd-analyze security y520d` | Record exposure score (currently minimal hardening, see D5) |
| P5 | `lintian` on the `.deb` | No errors |
| P6 | Upgrade from 0.2.0: check `/usr/lib/udev/rules.d/10-y520-kbd.rules` | File gone (D4: rule removed) |

## 6. Defects already found by code review

D1–D3 and D6–D9 were fixed on 2026-11-28 (tests M12, M13, B4, W9 cover them). D4 was fixed on 2026-11-29 (rule removed, P6 covers it). D5 is open.

These were found while preparing this plan. Each should become a failing test
before it is fixed.

| Id | Sev | Defect | Where |
|---|---|---|---|
| D1 | High | **Fixed (async `CheckAuthorization` (5 min limit)).** `polkit_check()` calls `CheckAuthorization` **synchronously with no timeout** in the daemon's main loop. While one user leaves a password prompt open, the daemon answers nobody else, and any local user can trigger this | `src/daemon/y520d.cpp` `polkit_check` |
| D2 | High | **Fixed (one real change per 10 s, no-op writes skipped).** No rate limit on Extreme Cooling writes. An authorized process (or one riding a cached `auth_admin_keep`) can toggle the fans in a tight loop | `src/daemon/y520d.cpp` `SetExtremeCooling`/`ToggleExtremeCooling` |
| D3 | High | **Fixed (dry mode simulates battery/keyboard in memory).** In dry mode the daemon allows writes when polkit is unreachable, and `SetConservation`/`SetKbdBacklight` still write **real** sysfs. A root daemon started with `Y520_DRY=1` would let anyone change them | `src/daemon/y520d.cpp` |
| D4 | Medium | **Fixed (rule removed: nothing used it).** The shipped udev rule sets `MODE="0666"` on USB ITE keyboard controllers, making them writable by every user (and not needed on the Y520-15IKBN) | `data/10-y520-kbd.rules` |
| D5 | Medium | The systemd unit has almost no sandboxing (`ProtectSystem`, `NoNewPrivileges`, `PrivateTmp`, `ProtectHome`, `RestrictAddressFamilies`, …) for a root service | `data/y520d.service` |
| D6 | Medium | **Fixed (errors checked, writes read back).** `write_int_file()` ignores `fprintf`/`fclose` errors (sysfs reports failures on close), and conservation/keyboard writes are not read back | `src/daemon/y520d.cpp` |
| D7 | Low | **Fixed (returns an error).** `GetKbdBacklight` returns `0` instead of an error when the file can't be read | `src/daemon/y520d.cpp` |
| D8 | Low | **Fixed (English).** Daemon log lines still contain Spanish ("por %s") | `src/daemon/y520d.cpp` |
| D9 | Info | **Fixed (EC used only on `LENOVO`/`80WK`).** No hardware check: the daemon pokes EC ports on any machine. It should refuse unless DMI says `LENOVO` / `80WK` (or a known-compatible model) | `src/daemon/y520d.cpp` `main` |

## 7. Reporting

For each failure record: test id, environment, revision (`git rev-parse
--short HEAD`), exact steps, expected vs actual, `journalctl -u y520d -b`
excerpt, screenshot if visual, and severity. At the end of each E2 session,
confirm the hardware state matches what you noted under §0 rule 8.
