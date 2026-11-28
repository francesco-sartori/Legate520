// SPDX-License-Identifier: GPL-3.0-or-later
/*
 * Legate 520 — read-only sysfs and procfs helpers for the GUI.
 * Nothing here needs root; writes always go through the daemon.
 */
#pragma once

#include <string>
#include <vector>

namespace sysfs {

/* First line of a file, trimmed; empty if unreadable. */
std::string read_line(const std::string &path);

/* Field from /sys/devices/virtual/dmi/id (e.g. "product_name"). */
std::string dmi(const char *field);

/* ideapad_acpi conservation_mode: 1 on, 0 off, -1 unknown. */
int conservation_mode();

/* Keyboard backlight (platform::kbd_backlight): -1 when absent. */
bool kbd_backlight_present();
int kbd_brightness();
int kbd_max_brightness();

/* The laptop's own battery (ignores peripherals such as wireless mice). */
struct Battery {
  bool present = false;
  int capacity = -1;  // percent, -1 unknown
  std::string status; // raw sysfs value: Charging, Discharging, Full, ...
};
Battery system_battery();

/* hwmon temperature sensors, discovered once at startup. */
struct TempSensor {
  std::string input_path;
  std::string driver; // hwmon "name", e.g. coretemp, nvme, acpitz
  std::string label;  // tempN_label, may be empty
  double max_c = 100.0;
};
std::vector<TempSensor> discover_temp_sensors();

/* Current reading in °C, or a negative value below -999 if unreadable. */
double read_temp_c(const std::string &input_path);

/* Per-CPU counters from /proc/stat (cpu0..cpuN). */
struct CpuSample {
  std::vector<unsigned long long> idle;
  std::vector<unsigned long long> total;
};
CpuSample cpu_sample();

/* Usage percent (0–100) per CPU between two samples. */
std::vector<double> cpu_usage(const CpuSample &prev, const CpuSample &cur);

} // namespace sysfs
