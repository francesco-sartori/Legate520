// SPDX-License-Identifier: GPL-3.0-or-later
/*
 * Legate 520 — read-only sysfs and procfs helpers for the GUI.
 */
#include "sysfs.h"

#include <algorithm>
#include <cctype>
#include <cstdio>
#include <cstring>
#include <dirent.h>
#include <fstream>
#include <sstream>

namespace sysfs {

namespace {

constexpr const char *kKbdDir = "/sys/class/leds/platform::kbd_backlight";
constexpr const char *kIdeapadDir = "/sys/bus/platform/drivers/ideapad_acpi";
constexpr const char *kPowerSupplyDir = "/sys/class/power_supply";
constexpr const char *kHwmonDir = "/sys/class/hwmon";

// Above this, a reported limit is treated as bogus (some NVMe sensors report
// 65261 °C) and the default limit is used instead.
constexpr double kMaxPlausibleLimit = 150.0;
constexpr double kDefaultLimit = 100.0;

std::string trim(std::string s) {
  auto not_space = [](unsigned char c) { return !std::isspace(c); };
  s.erase(s.begin(), std::find_if(s.begin(), s.end(), not_space));
  s.erase(std::find_if(s.rbegin(), s.rend(), not_space).base(), s.end());
  return s;
}

bool to_int(const std::string &s, int &out) {
  if (s.empty())
    return false;
  try {
    out = std::stoi(s);
    return true;
  } catch (...) {
    return false;
  }
}

std::vector<std::string> list_dir(const char *path) {
  std::vector<std::string> names;
  DIR *d = opendir(path);
  if (!d)
    return names;
  while (dirent *e = readdir(d)) {
    if (e->d_name[0] != '.')
      names.emplace_back(e->d_name);
  }
  closedir(d);
  std::sort(names.begin(), names.end());
  return names;
}

double limit_c(const std::string &base, int index) {
  for (const char *kind : {"max", "crit"}) {
    char suffix[32];
    snprintf(suffix, sizeof(suffix), "/temp%d_%s", index, kind);
    int milli = 0;
    if (to_int(read_line(base + suffix), milli)) {
      double c = milli / 1000.0;
      if (c > 0 && c <= kMaxPlausibleLimit)
        return c;
    }
  }
  return kDefaultLimit;
}

} // namespace

std::string read_line(const std::string &path) {
  std::ifstream f(path);
  if (!f.good())
    return {};
  std::string line;
  std::getline(f, line);
  return trim(line);
}

std::string dmi(const char *field) {
  return read_line(std::string("/sys/devices/virtual/dmi/id/") + field);
}

int conservation_mode() {
  for (const auto &name : list_dir(kIdeapadDir)) {
    if (name.rfind("VPC", 0) != 0)
      continue;
    std::string v = read_line(std::string(kIdeapadDir) + "/" + name + "/conservation_mode");
    if (v == "1")
      return 1;
    if (v == "0")
      return 0;
  }
  return -1;
}

bool kbd_backlight_present() {
  std::ifstream f(std::string(kKbdDir) + "/brightness");
  return f.good();
}

int kbd_brightness() {
  int v = -1;
  return to_int(read_line(std::string(kKbdDir) + "/brightness"), v) ? v : -1;
}

int kbd_max_brightness() {
  int v = -1;
  return to_int(read_line(std::string(kKbdDir) + "/max_brightness"), v) ? v : -1;
}

Battery system_battery() {
  Battery best;
  for (const auto &name : list_dir(kPowerSupplyDir)) {
    std::string base = std::string(kPowerSupplyDir) + "/" + name;
    if (read_line(base + "/type") != "Battery")
      continue;
    // Peripherals (mice, keyboards, headsets) report scope=Device.
    if (read_line(base + "/scope") == "Device")
      continue;
    Battery b;
    b.present = read_line(base + "/present") != "0";
    to_int(read_line(base + "/capacity"), b.capacity);
    b.status = read_line(base + "/status");
    best = b;
    if (name.rfind("BAT", 0) == 0)
      break; // the laptop battery; stop looking
  }
  return best;
}

std::vector<TempSensor> discover_temp_sensors() {
  std::vector<TempSensor> out;
  for (const auto &entry : list_dir(kHwmonDir)) {
    std::string base = std::string(kHwmonDir) + "/" + entry;
    std::string driver = read_line(base + "/name");
    if (driver.empty())
      driver = entry;
    for (int i = 1; i <= 16; ++i) {
      char input[32];
      snprintf(input, sizeof(input), "/temp%d_input", i);
      if (read_line(base + input).empty())
        continue;
      char label[32];
      snprintf(label, sizeof(label), "/temp%d_label", i);
      TempSensor s;
      s.input_path = base + input;
      s.driver = driver;
      s.label = read_line(base + label);
      s.max_c = limit_c(base, i);
      out.push_back(s);
    }
  }
  return out;
}

double read_temp_c(const std::string &input_path) {
  int milli = 0;
  if (!to_int(read_line(input_path), milli))
    return -1000.0;
  return milli / 1000.0;
}

CpuSample cpu_sample() {
  CpuSample s;
  std::ifstream f("/proc/stat");
  std::string line;
  while (std::getline(f, line)) {
    // Only cpu0..cpuN, not the aggregate "cpu " line.
    if (line.compare(0, 3, "cpu") != 0 || line.size() < 4 ||
        !std::isdigit(static_cast<unsigned char>(line[3])))
      continue;
    std::istringstream is(line.substr(line.find(' ')));
    unsigned long long v = 0, total = 0, idle = 0;
    int col = 0;
    while (is >> v) {
      total += v;
      if (col == 3 || col == 4)
        idle += v; // idle + iowait
      ++col;
    }
    s.idle.push_back(idle);
    s.total.push_back(total);
  }
  return s;
}

std::vector<double> cpu_usage(const CpuSample &prev, const CpuSample &cur) {
  std::vector<double> pct(cur.total.size(), 0.0);
  if (prev.total.size() != cur.total.size())
    return pct;
  for (size_t i = 0; i < cur.total.size(); ++i) {
    unsigned long long dt = cur.total[i] - prev.total[i];
    unsigned long long di = cur.idle[i] - prev.idle[i];
    if (dt > 0 && di <= dt)
      pct[i] = 100.0 * static_cast<double>(dt - di) / static_cast<double>(dt);
  }
  return pct;
}

} // namespace sysfs
