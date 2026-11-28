// SPDX-License-Identifier: GPL-3.0-or-later
/*
 * Legate 520 — Battery page: conservation mode, charge and power mode.
 */
#include <glib/gi18n.h>

#include <string>

#include "app-state.h"
#include "daemon-client.h"

namespace {

const char *battery_state_label(const std::string &status) {
  if (status == "Charging")
    return _("Charging");
  if (status == "Discharging")
    return _("Discharging");
  if (status == "Full")
    return _("Fully Charged");
  if (status == "Not charging")
    return _("Not Charging");
  return _("Unknown");
}

const char *power_profile_label(const char *profile) {
  if (g_strcmp0(profile, "power-saver") == 0)
    return _("Power Saver");
  if (g_strcmp0(profile, "balanced") == 0)
    return _("Balanced");
  if (g_strcmp0(profile, "performance") == 0)
    return _("Performance");
  return profile;
}

gboolean on_conservation_state_set(GtkSwitch *, gboolean state, gpointer data) {
  auto *st = static_cast<AppState *>(data);
  if (st->conservation.guard)
    return FALSE;
  if (st->conservation.pending || !st->daemon_available)
    return TRUE;

  st->conservation.pending = true;
  battery_page_sync(st);
  bool want = state;
  daemon_call(st, "SetConservation", g_variant_new("(b)", want), true,
              [st](GVariant *, const GError *error) {
                st->conservation.pending = false;
                if (error)
                  report_error(st, _("Could not change Battery Conservation"), error);
                // Either way, show what the hardware reports now.
                delayed_switch_set(&st->conservation, sysfs::conservation_mode() == 1);
                battery_page_sync(st);
              });
  return TRUE;
}

} // namespace

GtkWidget *battery_page_new(AppState *st) {
  GtkBuilder *b = nullptr;
  GtkWidget *page = page_from_resource("/io/github/francesco_sartori/Legate520/ui/page-battery.ui", &b);
  st->conservation.widget = GTK_SWITCH(gtk_builder_get_object(b, "conservation_switch"));
  st->charge_row = ADW_ACTION_ROW(gtk_builder_get_object(b, "charge_row"));
  st->state_row = ADW_ACTION_ROW(gtk_builder_get_object(b, "state_row"));
  st->power_mode_row = ADW_ACTION_ROW(gtk_builder_get_object(b, "power_mode_row"));
  g_signal_connect(st->conservation.widget, "state-set", G_CALLBACK(on_conservation_state_set),
                   st);
  g_object_unref(b);
  return page;
}

void battery_page_sync(AppState *st) {
  if (!st->conservation.widget)
    return;
  int mode = sysfs::conservation_mode();
  if (!st->conservation.pending && mode >= 0)
    delayed_switch_set(&st->conservation, mode == 1);
  gtk_widget_set_sensitive(GTK_WIDGET(st->conservation.widget),
                           mode >= 0 && st->daemon_available && !st->conservation.pending);

  // Power mode from power-profiles-daemon (information only).
  const char *mode_text = _("Unavailable");
  GVariant *profile = nullptr;
  char *owner = st->ppd ? g_dbus_proxy_get_name_owner(st->ppd) : nullptr;
  if (owner)
    profile = g_dbus_proxy_get_cached_property(st->ppd, "ActiveProfile");
  if (profile && g_variant_is_of_type(profile, G_VARIANT_TYPE_STRING))
    mode_text = power_profile_label(g_variant_get_string(profile, nullptr));
  adw_action_row_set_subtitle(st->power_mode_row, mode_text);
  if (profile)
    g_variant_unref(profile);
  g_free(owner);

  battery_page_tick(st);
}

void battery_page_tick(AppState *st) {
  if (!st->charge_row)
    return;
  sysfs::Battery battery = sysfs::system_battery();
  if (!battery.present) {
    adw_action_row_set_subtitle(st->charge_row, _("No battery found"));
    adw_action_row_set_subtitle(st->state_row, "—");
  } else {
    char *charge = battery.capacity >= 0
                       /* Translators: battery charge, e.g. "85%". */
                       ? g_strdup_printf(_("%d%%"), battery.capacity)
                       : g_strdup(_("Unknown"));
    adw_action_row_set_subtitle(st->charge_row, charge);
    g_free(charge);
    adw_action_row_set_subtitle(st->state_row, battery_state_label(battery.status));
  }

  // Follow changes made elsewhere (e.g. with y520-cli).
  if (!st->conservation.pending) {
    int mode = sysfs::conservation_mode();
    if (mode >= 0 && gtk_switch_get_state(st->conservation.widget) != (mode == 1))
      delayed_switch_set(&st->conservation, mode == 1);
  }
}
