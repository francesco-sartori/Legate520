// SPDX-License-Identifier: GPL-3.0-or-later
/*
 * Legate 520 — Cooling page: Extreme Cooling switch and live temperatures.
 */
#include <glib/gi18n.h>

#include <algorithm>
#include <string>

#include "app-state.h"
#include "daemon-client.h"
#include "tray.h"

namespace {

// Fractions of a sensor's limit where the meter turns orange, then red.
constexpr double kWarmFraction = 0.80;
constexpr double kHotFraction = 0.95;

struct SensorInfo {
  std::string title;
  int rank;     // display order, lower first
  bool is_core; // per-core CPU sensor, shown inside the expander
};

int trailing_number(const std::string &s) {
  size_t pos = s.find_last_not_of("0123456789");
  if (pos == std::string::npos || pos + 1 >= s.size())
    return -1;
  return std::stoi(s.substr(pos + 1));
}

/* Friendly names for common hwmon sensors; unknown ones keep their raw name. */
SensorInfo describe_sensor(const sysfs::TempSensor &s) {
  const std::string &d = s.driver;
  const std::string &l = s.label;
  if (d == "coretemp" || d == "k10temp" || d == "zenpower") {
    if (l.rfind("Core", 0) == 0) {
      int n = trailing_number(l);
      char *t = n >= 0 ? g_strdup_printf(_("Core %d"), n + 1) : g_strdup(l.c_str());
      SensorInfo info{t, 1, true};
      g_free(t);
      return info;
    }
    return {_("Processor"), 0, false};
  }
  if (d.rfind("pch_", 0) == 0)
    return {_("Chipset"), 2, false};
  if (d == "nouveau" || d == "amdgpu" || d == "radeon" || d == "nvidia")
    return {_("Graphics Card"), 2, false};
  if (d == "acpitz")
    return {_("System"), 3, false};
  if (d == "nvme") {
    if (l.empty() || l == "Composite")
      return {_("SSD"), 4, false};
    int n = trailing_number(l);
    char *t = n >= 0 ? g_strdup_printf(_("SSD Sensor %d"), n) : g_strdup(l.c_str());
    SensorInfo info{t, 5, false};
    g_free(t);
    return info;
  }
  if (d.rfind("iwlwifi", 0) == 0)
    return {_("Wi-Fi"), 6, false};
  return {l.empty() ? d : d + " (" + l + ")", 7, false};
}

GtkLevelBar *temperature_meter_new() {
  GtkLevelBar *bar = meter_new("temperature");
  gtk_level_bar_add_offset_value(bar, "normal", kWarmFraction);
  gtk_level_bar_add_offset_value(bar, "warm", kHotFraction);
  gtk_level_bar_add_offset_value(bar, "hot", 1.0);
  return bar;
}

void build_temperature_rows(AppState *st, AdwPreferencesGroup *group) {
  auto sensors = sysfs::discover_temp_sensors();
  if (sensors.empty()) {
    auto *row = ADW_ACTION_ROW(adw_action_row_new());
    adw_preferences_row_set_title(ADW_PREFERENCES_ROW(row), _("No temperature sensors found"));
    adw_preferences_group_add(group, GTK_WIDGET(row));
    return;
  }

  struct Item {
    sysfs::TempSensor sensor;
    SensorInfo info;
  };
  std::vector<Item> items;
  for (const auto &s : sensors)
    items.push_back({s, describe_sensor(s)});
  std::stable_sort(items.begin(), items.end(),
                   [](const Item &a, const Item &b) { return a.info.rank < b.info.rank; });

  for (const auto &item : items) {
    GtkLevelBar *bar = temperature_meter_new();
    GtkLabel *value = meter_label_new(6);
    AdwActionRow *row = meter_row_new(item.info.title.c_str(), bar, value);
    std::string raw = item.sensor.driver;
    if (!item.sensor.label.empty())
      raw += " · " + item.sensor.label;
    gtk_widget_set_tooltip_text(GTK_WIDGET(row), raw.c_str());

    if (item.info.is_core) {
      if (!st->cores_expander) {
        st->cores_expander = ADW_EXPANDER_ROW(adw_expander_row_new());
        adw_preferences_row_set_title(ADW_PREFERENCES_ROW(st->cores_expander),
                                      _("Processor Cores"));
        adw_preferences_group_add(group, GTK_WIDGET(st->cores_expander));
      }
      adw_expander_row_add_row(st->cores_expander, GTK_WIDGET(row));
    } else {
      adw_preferences_group_add(group, GTK_WIDGET(row));
    }
    st->temperature_rows.push_back({item.sensor, bar, value});
  }
}

gboolean on_cooling_state_set(GtkSwitch *, gboolean state, gpointer data) {
  auto *st = static_cast<AppState *>(data);
  if (st->cooling.guard)
    return FALSE; // our own change: let GTK apply it
  cooling_request(st, state);
  return TRUE; // keep the old state until the daemon confirms
}

void on_learn_more(AdwActionRow *, gpointer data) {
  auto *st = static_cast<AppState *>(data);
  GtkBuilder *builder =
      gtk_builder_new_from_resource("/io/github/francesco_sartori/Legate520/ui/extreme-cooling-dialog.ui");
  auto *dialog = ADW_DIALOG(gtk_builder_get_object(builder, "dialog"));
  adw_dialog_present(dialog, GTK_WIDGET(st->window));
  g_object_unref(builder);
}

} // namespace

GtkWidget *cooling_page_new(AppState *st) {
  GtkBuilder *b = nullptr;
  GtkWidget *page = page_from_resource("/io/github/francesco_sartori/Legate520/ui/page-cooling.ui", &b);
  st->cooling.widget = GTK_SWITCH(gtk_builder_get_object(b, "cooling_switch"));
  st->cooling_row = ADW_ACTION_ROW(gtk_builder_get_object(b, "cooling_row"));
  g_signal_connect(st->cooling.widget, "state-set", G_CALLBACK(on_cooling_state_set), st);
  g_signal_connect(gtk_builder_get_object(b, "learn_more_row"), "activated",
                   G_CALLBACK(on_learn_more), st);
  build_temperature_rows(st, ADW_PREFERENCES_GROUP(gtk_builder_get_object(b, "temperatures_group")));
  g_object_unref(b);
  return page;
}

void cooling_request(AppState *st, bool want) {
  if (st->cooling.pending || !st->daemon_available)
    return;
  st->cooling.pending = true;
  cooling_page_sync(st);
  daemon_call(st, "SetExtremeCooling", g_variant_new("(b)", want), true,
              [st, want](GVariant *, const GError *error) {
                st->cooling.pending = false;
                if (error) {
                  report_error(st, _("Could not change Extreme Cooling"), error);
                  delayed_switch_set(&st->cooling, st->cooling_state == 1);
                } else {
                  st->cooling_state = want ? 1 : 0;
                  delayed_switch_set(&st->cooling, want);
                }
                cooling_page_sync(st);
              });
}

void cooling_apply_state(AppState *st, int state) {
  st->cooling_state = state;
  if (!st->cooling.pending && state >= 0)
    delayed_switch_set(&st->cooling, state == 1);
  cooling_page_sync(st);
}

void cooling_page_sync(AppState *st) {
  if (!st->daemon_available)
    st->cooling_state = -1; // the EC can only be read through the daemon
  tray_update(st);
  if (!st->cooling.widget)
    return;
  gtk_widget_set_sensitive(GTK_WIDGET(st->cooling.widget),
                           st->daemon_available && !st->cooling.pending);

  const char *subtitle;
  if (!st->daemon_available)
    subtitle = _("Unavailable while the system service is not running");
  else if (st->cooling.pending)
    subtitle = _("Applying…");
  else if (st->cooling_state == 1)
    subtitle = _("On — fans at full speed");
  else if (st->cooling_state == 0)
    subtitle = _("Off — fans controlled automatically");
  else
    subtitle = _("Status unknown");
  adw_action_row_set_subtitle(st->cooling_row, subtitle);
}

void cooling_page_tick(AppState *st) {
  double hottest_core = -1000.0;
  for (auto &row : st->temperature_rows) {
    double c = sysfs::read_temp_c(row.sensor.input_path);
    if (c < -999.0) {
      gtk_label_set_text(row.value, "—");
      gtk_level_bar_set_value(row.bar, 0.0);
      continue;
    }
    c = std::max(c, 0.0);
    gtk_level_bar_set_value(row.bar, std::min(c / row.sensor.max_c, 1.0));
    /* Translators: a temperature in degrees Celsius, e.g. "45 °C". */
    char *text = g_strdup_printf(_("%.0f °C"), c);
    gtk_label_set_text(row.value, text);
    g_free(text);
    if (describe_sensor(row.sensor).is_core)
      hottest_core = std::max(hottest_core, c);
  }
  if (st->cores_expander && hottest_core > -999.0) {
    /* Translators: subtitle of the per-core list, e.g. "Hottest: 52 °C". */
    char *text = g_strdup_printf(_("Hottest: %.0f °C"), hottest_core);
    adw_expander_row_set_subtitle(st->cores_expander, text);
    g_free(text);
  }
}
