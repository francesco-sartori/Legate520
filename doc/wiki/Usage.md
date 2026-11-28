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

## Authorization

A single polkit action (`io.github.francesco_sartori.Legate520.manage`, `auth_admin_keep`): the
first change asks for the password, and it then covers cooling, battery and
keyboard for the rest of the session. The window stays responsive while the
password dialog is open.

## Keyboard shortcuts

- <kbd>Ctrl</kbd>+<kbd>W</kbd> — close the window
- <kbd>Ctrl</kbd>+<kbd>Q</kbd> — quit
