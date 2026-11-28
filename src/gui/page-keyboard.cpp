// SPDX-License-Identifier: GPL-3.0-or-later
/*
 * Legate 520 — Keyboard page: backlight on/off.
 *
 * The firmware (Fn+Space) has three levels: Off, Low and High. The kernel
 * exposes only on/off for this Y520 (max_brightness=1): Low and High both
 * read 1 in sysfs, in UPower and in the ideapad debugfs status (measured
 * 2026-11-28), and software can only set Low. So the page shows a switch
 * that follows the keyboard, and leaves Low/High to Fn+Space.
 */
#include <glib/gi18n.h>

#include "app-state.h"
#include "daemon-client.h"

namespace {

bool backlight_on() { return sysfs::kbd_brightness() > 0; }

gboolean on_backlight_state_set(GtkSwitch *, gboolean state, gpointer data) {
  auto *st = static_cast<AppState *>(data);
  if (st->backlight.guard)
    return FALSE;
  if (st->backlight.pending || !st->daemon_available)
    return TRUE;

  st->backlight.pending = true;
  keyboard_page_sync(st);
  guint32 level = state ? 1 : 0;
  daemon_call(st, "SetKbdBacklight", g_variant_new("(u)", level), true,
              [st](GVariant *, const GError *error) {
                st->backlight.pending = false;
                if (error)
                  report_error(st, _("Could not change the keyboard backlight"), error);
                // Either way, show what the hardware reports now.
                delayed_switch_set(&st->backlight, backlight_on());
                keyboard_page_sync(st);
              });
  return TRUE;
}

} // namespace

GtkWidget *keyboard_page_new(AppState *st) {
  GtkBuilder *b = nullptr;
  GtkWidget *page = page_from_resource("/io/github/francesco_sartori/Legate520/ui/page-keyboard.ui", &b);
  st->backlight_group = ADW_PREFERENCES_GROUP(gtk_builder_get_object(b, "backlight_group"));
  st->backlight.widget = GTK_SWITCH(gtk_builder_get_object(b, "backlight_switch"));
  g_signal_connect(st->backlight.widget, "state-set", G_CALLBACK(on_backlight_state_set), st);
  g_object_unref(b);
  return page;
}

void keyboard_page_sync(AppState *st) {
  if (!st->backlight.widget)
    return;
  bool present = sysfs::kbd_backlight_present();
  if (present && !st->backlight.pending)
    delayed_switch_set(&st->backlight, backlight_on());
  gtk_widget_set_sensitive(GTK_WIDGET(st->backlight.widget),
                           present && st->daemon_available && !st->backlight.pending);
  adw_preferences_group_set_description(st->backlight_group,
                                        present ? nullptr
                                                : _("No keyboard backlight was found."));
}

void keyboard_page_tick(AppState *st) {
  // Follow changes made elsewhere (Fn+Space, y520-cli).
  if (!st->backlight.widget || st->backlight.pending)
    return;
  if (sysfs::kbd_brightness() < 0)
    return;
  bool on = backlight_on();
  if (gtk_switch_get_state(st->backlight.widget) != on)
    delayed_switch_set(&st->backlight, on);
}
