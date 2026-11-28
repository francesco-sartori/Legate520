// SPDX-License-Identifier: GPL-3.0-or-later
/*
 * Legate 520 — System page: DMI details and live processor usage.
 */
#include <glib/gi18n.h>

#include <algorithm>
#include <string>

#include "app-state.h"

namespace {

void set_dmi(GtkBuilder *b, const char *row_id, const char *field) {
  auto *row = ADW_ACTION_ROW(gtk_builder_get_object(b, row_id));
  std::string value = sysfs::dmi(field);
  adw_action_row_set_subtitle(row, value.empty() ? _("Unknown") : value.c_str());
}

char *percent_text(double v) {
  /* Translators: processor usage, e.g. "42%". */
  return g_strdup_printf(_("%d%%"), static_cast<int>(v + 0.5));
}

} // namespace

GtkWidget *system_page_new(AppState *st) {
  GtkBuilder *b = nullptr;
  GtkWidget *page = page_from_resource("/io/github/francesco_sartori/Legate520/ui/page-system.ui", &b);

  // Lenovo stores the marketing name in product_version and the machine
  // type (e.g. 80WK) in product_name, the reverse of most vendors.
  std::string vendor = sysfs::dmi("sys_vendor");
  bool lenovo = g_ascii_strncasecmp(vendor.c_str(), "LENOVO", 6) == 0;
  set_dmi(b, "product_name_row", lenovo ? "product_version" : "product_name");
  set_dmi(b, "product_version_row", lenovo ? "product_name" : "product_version");
  if (lenovo)
    adw_preferences_row_set_title(
        ADW_PREFERENCES_ROW(gtk_builder_get_object(b, "product_version_row")),
        _("Machine Type"));
  set_dmi(b, "sys_vendor_row", "sys_vendor");
  set_dmi(b, "bios_version_row", "bios_version");
  set_dmi(b, "bios_date_row", "bios_date");
  set_dmi(b, "bios_vendor_row", "bios_vendor");
  set_dmi(b, "board_name_row", "board_name");
  set_dmi(b, "board_version_row", "board_version");
  set_dmi(b, "board_vendor_row", "board_vendor");

  st->cpu_expander = ADW_EXPANDER_ROW(gtk_builder_get_object(b, "cpu_expander"));
  g_object_unref(b);

  st->cpu_prev = sysfs::cpu_sample();
  for (size_t i = 0; i < st->cpu_prev.total.size(); ++i) {
    char *title = g_strdup_printf(_("CPU %zu"), i + 1);
    GtkLevelBar *bar = meter_new("usage");
    GtkLabel *value = meter_label_new(5);
    AdwActionRow *row = meter_row_new(title, bar, value);
    g_free(title);
    adw_expander_row_add_row(st->cpu_expander, GTK_WIDGET(row));
    st->cpu_rows.push_back({bar, value});
  }
  return page;
}

void system_page_tick(AppState *st) {
  sysfs::CpuSample cur = sysfs::cpu_sample();
  std::vector<double> usage = sysfs::cpu_usage(st->cpu_prev, cur);
  st->cpu_prev = cur;

  double sum = 0.0;
  for (size_t i = 0; i < st->cpu_rows.size() && i < usage.size(); ++i) {
    double v = std::clamp(usage[i], 0.0, 100.0);
    sum += v;
    gtk_level_bar_set_value(st->cpu_rows[i].bar, v / 100.0);
    char *text = percent_text(v);
    gtk_label_set_text(st->cpu_rows[i].value, text);
    g_free(text);
  }
  if (st->cpu_expander && !usage.empty()) {
    char *avg = percent_text(sum / static_cast<double>(usage.size()));
    /* Translators: subtitle of the processor usage list, e.g. "Average: 12%". */
    char *subtitle = g_strdup_printf(_("Average: %s"), avg);
    adw_expander_row_set_subtitle(st->cpu_expander, subtitle);
    g_free(subtitle);
    g_free(avg);
  }
}
