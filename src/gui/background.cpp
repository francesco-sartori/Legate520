// SPDX-License-Identifier: GPL-3.0-or-later
/*
 * Legate 520 — background mode: settings, top bar icon lifetime, autostart
 * and the Preferences dialog.
 *
 * "Run in Background" keeps the process alive (application hold) with the
 * top bar icon, and closing the window only hides it. "Start at Login"
 * writes ~/.config/autostart/<app id>.desktop, which runs
 * `legate520 --background`. Both are off by default.
 *
 * Without a top bar host (no AppIndicator extension) a hidden instance would
 * be unreachable, so it quits after a grace period.
 */
#include <glib/gi18n.h>
#include <glib/gstdio.h>

#include "app-state.h"
#include "config.h"
#include "tray.h"

namespace {

constexpr guint kOrphanGraceSeconds = 15;
constexpr const char *kAutostartMarker = "X-Legate520-Autostart=true";

char *autostart_path() {
  return g_build_filename(g_get_user_config_dir(), "autostart", APP_ID ".desktop", nullptr);
}

void sync_autostart(AppState *st) {
  bool want = st->settings && g_settings_get_boolean(st->settings, "run-in-background") &&
              g_settings_get_boolean(st->settings, "start-at-login");
  char *path = autostart_path();
  if (want) {
    char *dir = g_path_get_dirname(path);
    g_mkdir_with_parents(dir, 0755);
    g_free(dir);
    char *contents = g_strdup_printf("[Desktop Entry]\n"
                                     "Type=Application\n"
                                     "Name=Legate 520\n"
                                     "Comment=%s\n"
                                     "Exec=legate520 --background\n"
                                     "Icon=%s\n"
                                     "Terminal=false\n"
                                     "NoDisplay=true\n"
                                     "X-GNOME-Autostart-enabled=true\n"
                                     "%s\n",
                                     "Start Legate 520 in the top bar", APP_ID, kAutostartMarker);
    GError *error = nullptr;
    if (!g_file_set_contents(path, contents, -1, &error)) {
      g_warning("Could not write %s: %s", path, error->message);
      g_error_free(error);
    }
    g_free(contents);
  } else {
    // Remove only a file this app wrote.
    char *contents = nullptr;
    if (g_file_get_contents(path, &contents, nullptr, nullptr) &&
        strstr(contents, kAutostartMarker))
      g_remove(path);
    g_free(contents);
  }
  g_free(path);
}

bool window_visible(const AppState *st) {
  return st->window && gtk_widget_get_visible(GTK_WIDGET(st->window));
}

bool is_orphan(const AppState *st) {
  return background_enabled(st) && !tray_is_shown(st) && !window_visible(st);
}

gboolean on_orphan_timeout(gpointer data) {
  auto *st = static_cast<AppState *>(data);
  st->orphan_timer = 0;
  if (is_orphan(st)) {
    g_message("No top bar icon host (AppIndicator extension) is running: quitting the "
              "background instance");
    g_application_quit(G_APPLICATION(st->app));
  }
  return G_SOURCE_REMOVE;
}

/* Starts or cancels the grace timer for a hidden instance without an icon. */
void check_orphan(AppState *st) {
  bool orphan = is_orphan(st);
  if (orphan && !st->orphan_timer)
    st->orphan_timer = g_timeout_add_seconds(kOrphanGraceSeconds, on_orphan_timeout, st);
  if (!orphan && st->orphan_timer) {
    g_source_remove(st->orphan_timer);
    st->orphan_timer = 0;
  }
}

void apply(AppState *st) {
  bool want = background_enabled(st);
  if (want)
    tray_start(st);
  else
    tray_stop(st);

  if (want && !st->held) {
    g_application_hold(G_APPLICATION(st->app));
    st->held = true;
  } else if (!want && st->held) {
    g_application_release(G_APPLICATION(st->app));
    st->held = false;
  }

  if (st->window) {
    gtk_window_set_hide_on_close(st->window, want);
    // Turned off while hidden: nothing could show the window again.
    if (!want && !window_visible(st))
      gtk_window_destroy(st->window);
  }
  check_orphan(st);
}

void on_settings_changed(GSettings *settings, const char *key, gpointer data) {
  auto *st = static_cast<AppState *>(data);
  if (g_strcmp0(key, "run-in-background") == 0) {
    if (!g_settings_get_boolean(settings, "run-in-background") &&
        g_settings_get_boolean(settings, "start-at-login"))
      g_settings_set_boolean(settings, "start-at-login", FALSE); // re-enters for that key
    apply(st);
  }
  sync_autostart(st);
}

} // namespace

bool background_enabled(const AppState *st) {
  return st->settings && g_settings_get_boolean(st->settings, "run-in-background");
}

void background_init(AppState *st) {
  GSettingsSchemaSource *source = g_settings_schema_source_get_default();
  GSettingsSchema *schema =
      source ? g_settings_schema_source_lookup(source, APP_ID, TRUE) : nullptr;
  if (!schema) {
    g_message("GSettings schema %s is not installed: background mode is unavailable", APP_ID);
    return;
  }
  g_settings_schema_unref(schema);
  st->settings = g_settings_new(APP_ID);
  g_signal_connect(st->settings, "changed", G_CALLBACK(on_settings_changed), st);
  apply(st);
  sync_autostart(st);
}

void background_shutdown(AppState *st) {
  // Settings first: with them gone, stopping the icon can't arm the orphan
  // timer again.
  if (st->settings)
    g_signal_handlers_disconnect_by_data(st->settings, st);
  g_clear_object(&st->settings);
  tray_stop(st);
  if (st->orphan_timer) {
    g_source_remove(st->orphan_timer);
    st->orphan_timer = 0;
  }
  if (st->held) {
    g_application_release(G_APPLICATION(st->app));
    st->held = false;
  }
}

void background_tray_changed(AppState *st) { check_orphan(st); }

void background_window_changed(AppState *st) {
  if (st->window)
    gtk_window_set_hide_on_close(st->window, background_enabled(st));
  check_orphan(st);
}

void preferences_show(AppState *st) {
  if (!st->window)
    return;
  GtkBuilder *b =
      gtk_builder_new_from_resource("/io/github/francesco_sartori/Legate520/ui/preferences-dialog.ui");
  auto *dialog = ADW_DIALOG(gtk_builder_get_object(b, "dialog"));
  auto *group = ADW_PREFERENCES_GROUP(gtk_builder_get_object(b, "background_group"));
  GObject *run_row = gtk_builder_get_object(b, "run_row");
  GObject *login_row = gtk_builder_get_object(b, "login_row");

  if (!st->settings) {
    gtk_widget_set_sensitive(GTK_WIDGET(run_row), FALSE);
    gtk_widget_set_sensitive(GTK_WIDGET(login_row), FALSE);
    adw_preferences_group_set_description(
        group, _("Unavailable: the app's settings are not installed."));
  } else {
    g_settings_bind(st->settings, "run-in-background", run_row, "active",
                    G_SETTINGS_BIND_DEFAULT);
    g_settings_bind(st->settings, "start-at-login", login_row, "active", G_SETTINGS_BIND_DEFAULT);
    g_object_bind_property(run_row, "active", login_row, "sensitive", G_BINDING_SYNC_CREATE);
    if (!tray_host_present(st))
      adw_preferences_group_set_description(
          group, _("The top bar icon needs the AppIndicator extension, which is not running. "
                   "Without it, Legate 520 quits when its window is closed."));
  }
  adw_dialog_present(dialog, GTK_WIDGET(st->window));
  g_object_unref(b);
}
