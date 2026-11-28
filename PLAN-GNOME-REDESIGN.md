# Y520 Center — GNOME redesign, English translation, custom Extreme Cooling speed

Status: workstreams A and B implemented on 2026-11-27, keeping the app's features unchanged (no auto-off timer, keyboard keeps Off/Low/High, no new acknowledgements). Workstream C was not done. Plan date: 2026-11-26.

Three workstreams:

1. **English everywhere** — code, comments, logs, GUI, CLI, data files, docs.
2. **GNOME HIG redesign** — make the app look and behave like a core GNOME app (Settings, Disk Usage Analyzer, Power Statistics).
3. **User-defined Extreme Cooling speed** — let the user pick something other than 100 %.

---

## 0. What is wrong today (audit of `src/gui/y520-center.cpp`)

| Problem | Where | Why it looks or feels wrong |
|---|---|---|
| The view switcher sits *inside the body* under a separator, not in the header bar | `build_window` | Not how GNOME apps do it. The header bar title is a plain label that repeats the window title |
| An "About" button is centered at the bottom of the window, below a separator | `build_window` | HIG: About goes in the primary menu (☰) in the header bar |
| A "Readme" tab holds a hard-wrapped text block in a `GtkTextView` | Readme page | A view tab is not a place for documentation. The hard line breaks look broken at any width |
| Fan page: centered bold title, **an empty label used as padding**, a 128 px logo, then a bare label + switch | Fan page | A hand-built layout that ignores Adw boxed lists. The logo carries no information |
| Both a **switch and a "Toggle" button** for the same setting | Fan page | Redundant controls make people unsure which one is the real one |
| Long sentences packed into row suffixes ("Batería: 85 % (Charging) — conservation: activado (límite ~60 %)") | Energy page | HIG: a row shows a short title and one value. Wrapped suffix labels look cramped |
| A "Nota" row whose subtitle is a paragraph | Keyboard page | Explanations belong in the group description |
| Mixed page containers: some pages are `AdwPreferencesPage`, others a `GtkBox` with manual margins | all pages | Spacing and width differ from page to page. Nothing clamps the width, so rows stretch across wide windows |
| **Double scrolling**: the stack is wrapped in a `GtkScrolledWindow`, and `AdwPreferencesPage` already scrolls | `build_window` | Odd scroll behavior and odd sizing |
| Magic margins: 18, 12, 24, 40, 20, 10, 5 px | all over | Spacing does not follow a consistent 6/12/18/24 rhythm |
| **All D-Bus calls are synchronous on the UI thread, with a 60 s timeout** | `proxy_call_set` | The window **freezes** while polkit asks for the password. This is the main reason the app "feels untrustworthy" |
| Raw D-Bus error strings shown in modal dialogs. Cancelling polkit also shows an error | `show_error` callers | Cancelling the password prompt is not an error. Technical messages put people off |
| Keyboard combo offers "High" even though this machine's sysfs maximum is 1 (High == On) | `kbd_level_label` | The UI offers a level the software path cannot actually set |
| The CPU section shows 8 always-visible rows of level bars | System page | Visual noise that has nothing to do with the app's purpose |
| Mixed Spanish and English in the same window ("Fan Control", "Energía", "System", "Teclado") | everywhere | — |
| The daemon has its **own copy of the EC protocol** instead of using `src/ec/Y520EC` | `src/daemon/y520d.cpp` | Two implementations with different `ec_wait` semantics (bit index vs mask). The tested library is not the code that runs on the hardware |
| The version is hardcoded in two places (`kAboutVersion`, `meson.build`) | — | They drift apart |

---

## 1. Workstream A — English everywhere

Do this first, outside the GUI file. The GUI gets rewritten in English in workstream B, so translating it now would be wasted effort.

**A1. Code and build**
- `src/ec/*`, `src/daemon/*`, `src/cli/*`, `tests/*`, all `meson.build` files, `packaging/mkdeb.sh`, `.github/workflows/*`: translate comments, log messages, exception texts and D-Bus error strings.
- CLI: drop the bilingual "Uso / Usage" output and keep English only.

**A2. System data files**
- `data/org.lenovo.Y520.policy`: English `<description>` and `<message>` (this is what the polkit password dialog shows).
- `.desktop`: English `Comment`. Add `Keywords=fan;cooling;battery;keyboard;backlight;lenovo;legion;`.
- `metainfo.xml`: English summary, description and release notes. Remove the `lang="es"` blocks (those come from translations now, see A4). Add `<screenshots>` and `<branding>`. Validate with `appstreamcli validate`.

**A3. Docs**
- `README.md`, `PLAN-Y520-NERVE-CENTER.md`, `doc/wiki/*`. Rename the wiki pages to English (`Bateria.md` → `Battery.md`, `Teclado.md` → `Keyboard.md`, `Instalacion.md` → `Installation.md`, `Uso.md` → `Usage.md`, `Solucion-de-problemas.md` → `Troubleshooting.md`, `Compilar-desde-fuente.md` → `Building-from-source.md`) and fix the cross-links.
- Screenshots: rename (`energia.png` → `power.png`, `teclado.png` → `keyboard.png`) and **retake them all after workstream B**.

**A4. Proper i18n (recommended, cheap)**
- Wrap every GUI string in `_()` (gettext), with English as the source language. Add `po/` with `POTFILES.in` and `LINGUAS`, and use meson's `i18n` module for the `.desktop`, metainfo and policy files.
- Optional: keep a Spanish `es.po` built from the current Spanish strings so existing users lose nothing. The work is already done, only the plumbing is new.

---

## 2. Workstream B — GNOME HIG redesign

### B1. Window shell (the change that matters most visually)

```
┌──────────────────────────────────────────────────────────┐
│        [❄ Cooling] [🔋 Battery] [⌨ Keyboard] [💻 System]  ☰ │  ← AdwHeaderBar, AdwViewSwitcher as title widget
├──────────────────────────────────────────────────────────┤
│ ⚠ System service is not running. Settings are read-only. [Retry] │  ← AdwBanner (top bar of AdwToolbarView)
│                                                          │
│        ┌───────────────── clamp ~600 px ──────────────┐  │
│        │  boxed lists, standard Adw spacing           │  │  ← AdwPreferencesPage per tab
│        └──────────────────────────────────────────────┘  │
└──────────────────────────────────────────────────────────┘
  narrow (< 550 sp): the switcher moves to an AdwViewSwitcherBar at the bottom (AdwBreakpoint)
```

- `AdwApplicationWindow` → `AdwToolbarView` → top: `AdwHeaderBar` (title widget = `AdwViewSwitcher`, policy wide) + `AdwBanner`. Content: `AdwViewStack`. Bottom: `AdwViewSwitcherBar`, revealed by an `AdwBreakpoint` at `max-width: 550sp`.
- **Primary menu** (`open-menu-symbolic`) holding **Keyboard Shortcuts** and **About Y520 Center**. Remove the bottom About button and both separators.
- Every tab becomes an `AdwPreferencesPage`, which clamps the width and gives standard group spacing. **All manual margins, spacer labels, separators and the outer `GtkScrolledWindow` go away.** If anything custom remains, use the 6/12/18/24 px rhythm.
- Four tabs (HIG: 3–5). **Remove the Readme tab.** Its content moves to (a) the warning in the Extreme Cooling group description, (b) a "Learn More" link to the wiki, and (c) the About dialog.
- Default size about 640×720, minimum 360×294 (HIG small-screen size). Remember the window size between sessions with GSettings (needs a schema, see B6).
- Keyboard shortcuts: `Ctrl+Q` quit, `Ctrl+?` shortcuts window, `Ctrl+W` close, `Alt+1…4` switch tab.

### B2. Cooling page

```
Extreme Cooling                                   (group)
  Runs the fans above the automatic curve. Use for short periods: sustained
  maximum speed wears the fans faster. Learn More
  ┌───────────────────────────────────────────────┐
  │ Extreme Cooling                         [ ◯ ] │  AdwSwitchRow-style (delayed state, see B5)
  │ Fan speed                     ───●──── 70 %   │  slider row, see workstream C
  │ Turn Off Automatically          Never      ▾  │  optional, AdwComboRow
  └───────────────────────────────────────────────┘
Temperatures                                      (group, moved here from System)
  │ CPU Package                       ▬▬▬▬▬░░ 62 °C │
  │ GPU                               ▬▬▬░░░░ 48 °C │
```

- Remove the logo, the centered title, the "Toggle" button and the "State:" row. The switch *is* the state, and the subtitle can say "On — fans at 70 %".
- Temperatures belong next to the control they inform. Use friendly sensor names (map `coretemp Package id 0` → "CPU Package", `acpitz` → "System", `nvme` → "SSD") and keep the raw name in a tooltip. Use a `GtkLevelBar` with offsets so it turns orange or red near `temp_max`.
- Optional, and good for trust: a **"Turn Off Automatically"** timer (Never / 15 min / 30 min / 1 h), enforced by the daemon. This puts the readme's "short periods only" advice into the app.

### B3. Battery page (renamed from "Energía")
- `AdwSwitchRow` **Battery Conservation**, subtitle "Limits charging to about 60 % to extend battery lifespan".
- Separate rows in a "Status" group, styled with the libadwaita `property` style: **Charge** `85 %`, **State** `Charging`. No more concatenated sentences.
- **Power Mode**: show the PPD profile as a value row ("Balanced"). Optionally add a row that opens GNOME Settings › Power instead of duplicating it.

### B4. Keyboard page
- `AdwComboRow` **Backlight**. Move the explanatory note into the **group description** and rewrite it in one short sentence.
- **Open question:** offer only the levels sysfs really supports (Off/On on this machine) or keep Off/Low/High? Showing only real levels is more trustworthy. This was changed back to three levels on request before, so you decide.

### B5. System page
- Groups **Device**, **Firmware**, **Motherboard**, with `property`-style rows (small dim title, value as subtitle, selectable), as in GNOME Settings › About.
- CPU usage: one `AdwExpanderRow` "Processor Usage" with the average in the subtitle; per-core rows only when expanded. Or drop it, since GNOME has System Monitor. Recommendation: the expander.
- Temperatures move to the Cooling page.

### B6. Behavior and trust
- **Asynchronous D-Bus** everywhere (`g_dbus_proxy_call` + callback). While a write is pending, the switch uses GtkSwitch *delayed state* (`state-set` returns TRUE and the state is committed after the daemon confirms). The UI never freezes during the polkit prompt.
- Subscribe to daemon signals/properties for **all** settings (today only cooling). Replace polling with a `PropertiesChanged`-based model where possible.
- Errors: a polkit cancel or dismiss → silently revert, no dialog. Recoverable failures → `AdwToast` with readable text ("Could not change Extreme Cooling"), technical detail in the log only. A modal `AdwAlertDialog` only when the user has to do something.
- Banner: "System service is not running. Settings are read-only." with a **Retry** button that reconnects. Watch the bus name with `g_bus_watch_name` so the banner hides itself when `y520d` starts.
- About: `adw_about_dialog_new_from_appdata()` so the version, links and release notes come from the metainfo. Add issue tracker and support links. Add an **Acknowledgements** section for ExtremeCooling4Linux and LenovoLegionLinux. Their code and art are reused under GPL, and crediting them is good practice. (Developer credits were removed earlier on request; acknowledgements are a separate thing, your call.)
- Version from meson via a generated `config.h` (single source of truth).

### B7. Code structure (so the UI is maintainable)
- Move the UI out of imperative C into **Blueprint** (`.blp`, compiled to `.ui`, which is what new GNOME apps use) or plain GtkBuilder `.ui` files, bundled with `gnome.compile_resources` into a GResource. Blueprint needs `blueprint-compiler` at build time (it is in Ubuntu 26.04 and must be added to CI and the `.deb` build deps).
- Split the 1,235-line file into: `main.cpp`, `window.{h,cpp}`, `cooling-page`, `battery-page`, `keyboard-page`, `system-page`, `daemon-client.{h,cpp}` (async D-Bus wrapper), `sysfs.{h,cpp}` (hwmon, power_supply, DMI).
- Add a GSettings schema `org.lenovo.Y520Center.gschema.xml` for window size and last tab.
- Bundle one or two symbolic icons from GNOME's Icon Library (for example a real fan icon, since `weather-windy-symbolic` is a stand-in) in the GResource.

---

## 3. Workstream C — user-defined Extreme Cooling speed

### The hard constraint

Today's protocol only knows **register `0xBD`: `0x40` = Extreme Cooling (100 %), `0x00` = automatic.** No known register sets a fan duty or RPM on the Y520 / Y720 EC:

- A Lenovo community thread reports that the extracted DSDT shows no fan speed control registers for the Y720/Y520.
- An NBFC attempt on the Y520 found readable fan-speed and target registers, but writing the target had no effect.
- `PLAN-Y520-NERVE-CENTER.md` §7 already records "on/off at 100 % only".

So "set the fans to 70 %" cannot be done as a direct hardware setting with what is known today. Three ways forward:

| Option | How it works | Real fan % control? | Risk | Recommendation |
|---|---|---|---|---|
| **C0. Discovery (read-only)** | Add `y520-cli ec-dump` (reads 0x00–0xFF, **never writes**). Capture dumps at idle, under load, with Extreme Cooling on and off, and in Lenovo's Windows fan modes if Windows is available. Diff them to find a duty or target register | Only if a writable register exists | None while it only reads. Test-writing unknown registers is the dangerous part and needs a separate go-ahead | **Do this first.** It is cheap and settles the question |
| **C1. Intensity by duty-cycling** | The daemon alternates `0xBD` on/off within a fixed period (for example 60 %: 36 s on, 24 s off out of 60 s). Off phases fall back to the EC's automatic curve | No. It is an *average intensity*, and fans audibly ramp up and down | Low. Uses only the known-safe on/off writes | Implementable now. Label it honestly as "Intensity", not "Fan speed" |
| **C2. Temperature-triggered** | The user sets a threshold (for example 75 °C). The daemon turns Extreme Cooling on above it and off below threshold − 5 °C (hysteresis) | No, but it addresses the usual underlying goal (cooling without constant noise) | Low | Implementable now. Can be combined with C1 |

If C0 finds a real register, the UI is a real **Fan speed** slider (for example 40–100 % in 5 % steps). Otherwise the UI shows **Intensity** (C1) and/or **Turn On Above** (C2). Design the D-Bus API so the GUI does not care which backend runs.

### Daemon and API work (whichever option)
- **First, make the daemon use `src/ec/Y520EC`** instead of its private copy, so tests cover the code that touches the hardware.
- New D-Bus members, exposed as properties with `PropertiesChanged` instead of more method pairs:
  - `ExtremeCooling` (b, rw)
  - `CoolingLevel` (u 1–100, rw). 100 = classic behavior, always on
  - `CoolingMode` (s: `always` / `pulse` / `threshold`) and `CoolingThreshold` (u °C), only if C1/C2 are chosen
  - `AutoOffMinutes` (u, 0 = never), only if the timer from B2 is chosen
  - `Capabilities` (as: e.g. `["pulse","threshold"]`, plus `"duty"` only if C0 succeeds), so the GUI shows only controls the backend supports
- Keep `SetExtremeCooling`/`GetExtremeCooling`/`ToggleExtremeCooling` for CLI and backward compatibility.
- Pulse and threshold logic run in the **daemon** (a GLib timeout), so they keep working when the GUI closes.
- Persist settings in `/var/lib/y520d/state` (systemd `StateDirectory=y520d`) and restore them on boot.
- **Safety rules in the daemon:** on SIGTERM/stop, write `0x00` (back to automatic). If CPU temperature exceeds about 90 °C, force continuous Extreme Cooling whatever the level. Clamp all inputs. Re-verify `0xBD` after each write as today.
- CLI: `y520-cli level <1-100>`, `y520-cli mode <always|pulse|threshold>`, `y520-cli ec-dump`.
- Tests: extend the dry-mode tests to cover the pulse scheduler timing, threshold hysteresis, clamping and stop-restores-auto. Add a daemon test on a private session bus with `Y520_DRY=1`.

---

## 4. Order of work

1. **A1–A3**: translate EC, daemon, CLI, data and docs (mechanical, low risk). One commit per area.
2. **C0**: add read-only `ec-dump`. You collect dumps on the hardware, in parallel with step 3.
3. **B**: GUI rewrite: shell, then pages, then async D-Bus and errors, then Blueprint and file split, then i18n (A4). Written in English from the start.
4. **C**: switch the daemon to `Y520EC`, then properties and capabilities, then the backend chosen after C0, then the GUI controls, then the CLI.
5. Retake screenshots, update the README, wiki and metainfo, bump to **0.2.0**.

Each step ends with `meson test`, `desktop-file-validate`, `appstreamcli validate`, and a manual run on the Y520.

## 5. Out of scope / notes
- **App ID**: `org.lenovo.*` uses a domain owned by Lenovo. GNOME and Flathub expect an ID under a domain you control (for example `io.github.ArkSentinel.Y520Center`). Renaming touches the D-Bus name, polkit action, desktop file and installed paths, so it should be a separate decision.
- GPU / NVIDIA offload, RGB keyboard: unchanged (see the original plan §7).

## Sources for the fan-control constraint
- Lenovo Community — "Reducing fans noise on Lenovo Legion laptops": https://forums.lenovo.com/t5/Gaming-Laptops/Reducing-fans-noise-on-Lenovo-Legion-laptops/m-p/3809122?page=6
- hirschmann/nbfc issue #316 — Y520 attempt: https://github.com/hirschmann/nbfc/issues/316
