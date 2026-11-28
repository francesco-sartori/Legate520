// SPDX-License-Identifier: GPL-3.0-or-later
/*
 * Legate 520 — Keyboard page: backlight level (Off / Low / High).
 *
 * The firmware (Fn+Space) has three levels, 0/1/2. This Y520 exposes
 * max_brightness=1 through sysfs, so the kernel clamps 2 to 1: only the
 * firmware can set the real High level. The page still offers all three
 * levels, like the physical keyboard, and explains the limit.
 */
#include <glib/gi18n.h>

#include "app-state.h"
#include "daemon-client.h"

namespace {

constexpr guint kLevels = 3;

void set_selected(AppState *st, guint level) {
  st->brightness_guard = true;
  adw_combo_row_set_selected(st->brightness_row, level);
  st->brightness_guard = false;
}

void on_brightness_selected(GObject *, GParamSpec *, gpointer data) {
  auto *st = static_cast<AppState *>(data);
  if (st->brightness_guard || st->brightness_pending)
    return;
  guint level = adw_combo_row_get_selected(st->brightness_row);
  if (level >= kLevels || level == st->brightness_level)
    return;
  if (!st->daemon_available) {
    set_selected(st, st->brightness_level);
    return;
  }

  st->brightness_pending = true;
  keyboard_page_sync(st);
  daemon_call(st, "SetKbdBacklight", g_variant_new("(u)", level), true,
              [st, level](GVariant *, const GError *error) {
                st->brightness_pending = false;
                if (error) {
                  report_error(st, _("Could not change the keyboard backlight"), error);
                  set_selected(st, st->brightness_level);
                } else {
                  st->brightness_level = level;
                }
                keyboard_page_sync(st);
              });
}

} // namespace

GtkWidget *keyboard_page_new(AppState *st) {
  GtkBuilder *b = nullptr;
  GtkWidget *page = page_from_resource("/io/github/francesco_sartori/Legate520/ui/page-keyboard.ui", &b);
  st->backlight_group = ADW_PREFERENCES_GROUP(gtk_builder_get_object(b, "backlight_group"));
  st->brightness_row = ADW_COMBO_ROW(gtk_builder_get_object(b, "brightness_row"));
  g_object_unref(b);

  int level = sysfs::kbd_brightness();
  st->brightness_level = level >= 0 && level < static_cast<int>(kLevels) ? level : 0;
  set_selected(st, st->brightness_level);
  g_signal_connect(st->brightness_row, "notify::selected", G_CALLBACK(on_brightness_selected),
                   st);
  return page;
}

void keyboard_page_sync(AppState *st) {
  if (!st->brightness_row)
    return;
  bool present = sysfs::kbd_backlight_present();
  gtk_widget_set_sensitive(GTK_WIDGET(st->brightness_row),
                           present && st->daemon_available && !st->brightness_pending);

  const char *description = nullptr;
  if (!present)
    description = _("No keyboard backlight was found.");
  else if (sysfs::kbd_max_brightness() < 2)
    description = _("Fn+Space cycles through all three levels. This laptop exposes only one "
                    "level to software, so Low and High look the same when set from here.");
  adw_preferences_group_set_description(st->backlight_group, description);
}
