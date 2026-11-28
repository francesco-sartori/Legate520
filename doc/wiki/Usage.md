# Usage

## Cooling

- **Extreme Cooling** switch: when on, the fans run at full speed. The
  switch shows the new state only after the daemon has written it and read
  it back. See [[Extreme-Cooling]].
- **About Extreme Cooling**: what the mode does and when to use it.
- Live temperatures for every sensor (bar + °C, scaled to the sensor's
  `temp_max`/`temp_crit` limit; the bar turns orange, then red, near the
  limit). Per-core readings are in the **Processor Cores** row.

## Battery

- **Battery Conservation**: stops charging at about 60% through
  `ideapad_acpi/conservation_mode`. See [[Battery]].
- Charge, charging state and the `power-profiles-daemon` power mode.

## Keyboard

Backlight on/off; the switch follows Fn+Space. Use Fn+Space to choose Low or
High brightness.
See [[Keyboard]].

## System

- Device, firmware and motherboard details (DMI).
- Live usage of every processor thread, refreshed every 2 seconds, in the
  **Usage** row.

## Top bar icon and start at login

Preferences (main menu, <kbd>Ctrl</kbd>+<kbd>,</kbd>), both off by default:

- **Run in Background**: closing the window hides it; Legate 520 stays in the
  top bar. The icon's menu has **Open Legate 520**, **Extreme Cooling** (a
  checkmark, same password prompt as the switch) and **Quit**. The icon is a
  fan, or a solid disc with the fan cut out while Extreme Cooling is on.
  Errors that happen while the window is hidden show as notifications.
- **Start at Login** (needs Run in Background): writes
  `~/.config/autostart/io.github.francesco_sartori.Legate520.desktop`, which
  runs `legate520 --background` at login. Turning it off removes the file.

The icon needs a StatusNotifierItem host: on Ubuntu the AppIndicator
extension (enabled by default); elsewhere, the "AppIndicator and
KStatusNotifierItem Support" extension. Without one, a hidden instance quits
after 15 seconds, and closing the window quits the app.

## Authorization

A single polkit action (`io.github.francesco_sartori.Legate520.manage`, `auth_admin_keep`): the
first change asks for the password, and it then covers cooling, battery and
keyboard for the rest of the session. The window stays responsive while the
password dialog is open.

## Keyboard shortcuts

- <kbd>Ctrl</kbd>+<kbd>W</kbd> — close the window
- <kbd>Ctrl</kbd>+<kbd>Q</kbd> — quit (also from the background)
- <kbd>Ctrl</kbd>+<kbd>,</kbd> — Preferences
