// SPDX-License-Identifier: GPL-3.0-or-later
/*
 * Legate 520 — native GNOME app for the Lenovo Legion Y520.
 * Not affiliated with or endorsed by Lenovo.
 * Copyright (C) 2026  Y520 Center contributors (ArkSentinel)
 * Copyright (C) 2026  Francesco Sartori
 *
 * This program is free software: you can redistribute it and/or modify
 * it under the terms of the GNU General Public License as published by
 * the Free Software Foundation, either version 3 of the License, or
 * (at your option) any later version.
 *
 * This program is distributed in the hope that it will be useful,
 * but WITHOUT ANY WARRANTY; without even the implied warranty of
 * MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
 * GNU General Public License for more details.
 *
 * You should have received a copy of the GNU General Public License
 * along with this program.  If not, see <https://www.gnu.org/licenses/>.
 *
 * Talks to the y520d system daemon over D-Bus
 * (io.github.francesco_sartori.Legate520) for every change. Without the daemon, the app shows
 * information read from sysfs and settings are read-only. The GUI never
 * accesses the EC directly.
 */
#include <glib/gi18n.h>

#include <clocale>

#include "app-state.h"
#include "config.h"
#include "daemon-client.h"

namespace {

void on_about(GSimpleAction *, GVariant *, gpointer data) {
  auto *st = static_cast<AppState *>(data);
  AdwDialog *dialog = adw_about_dialog_new();
  auto *about = ADW_ABOUT_DIALOG(dialog);
  adw_about_dialog_set_application_name(about, "Legate 520");
  adw_about_dialog_set_application_icon(about, APP_ID);
  adw_about_dialog_set_version(about, APP_VERSION);
  adw_about_dialog_set_developer_name(about, "Francesco Sartori");
  // Keep in sync with the AUTHORS file.
  const char *developers[] = {"ArkSentinel https://github.com/ArkSentinel",
                              "Francesco Sartori <sartori.francesco.9307@gmail.com>", nullptr};
  adw_about_dialog_set_developers(about, developers);
  adw_about_dialog_set_comments(
      about, _("Control Extreme Cooling, battery conservation and the keyboard backlight of "
               "the Lenovo Legion Y520."));
  adw_about_dialog_set_website(about, "https://github.com/francesco-sartori/Legate520");
  adw_about_dialog_set_issue_url(about, "https://github.com/francesco-sartori/Legate520/issues");
  adw_about_dialog_set_copyright(about, "© 2026 Y520 Center contributors (ArkSentinel)\n© 2026 Francesco Sartori");
  adw_about_dialog_set_license_type(about, GTK_LICENSE_GPL_3_0);
  /* Translators: replace with your name and email to be credited. */
  adw_about_dialog_set_translator_credits(about, _("translator-credits"));
  adw_dialog_present(dialog, st->window ? GTK_WIDGET(st->window) : nullptr);
}

void on_quit(GSimpleAction *, GVariant *, gpointer data) {
  auto *st = static_cast<AppState *>(data);
  g_application_quit(G_APPLICATION(st->app));
}

void on_preferences(GSimpleAction *, GVariant *, gpointer data) {
  preferences_show(static_cast<AppState *>(data));
}

void on_startup(GApplication *app, gpointer data) {
  auto *st = static_cast<AppState *>(data);
  const GActionEntry actions[] = {
      {"about", on_about, nullptr, nullptr, nullptr, {0, 0, 0}},
      {"preferences", on_preferences, nullptr, nullptr, nullptr, {0, 0, 0}},
      {"quit", on_quit, nullptr, nullptr, nullptr, {0, 0, 0}},
  };
  g_action_map_add_action_entries(G_ACTION_MAP(app), actions, G_N_ELEMENTS(actions), data);

  const char *quit_accels[] = {"<Control>q", nullptr};
  const char *close_accels[] = {"<Control>w", nullptr};
  const char *preferences_accels[] = {"<Control>comma", nullptr};
  gtk_application_set_accels_for_action(GTK_APPLICATION(app), "app.quit", quit_accels);
  gtk_application_set_accels_for_action(GTK_APPLICATION(app), "window.close", close_accels);
  gtk_application_set_accels_for_action(GTK_APPLICATION(app), "app.preferences",
                                        preferences_accels);

  // The daemon state is needed by the top bar icon even without a window.
  daemon_client_start(st);
  background_init(st);
}

void on_shutdown(GApplication *, gpointer data) {
  auto *st = static_cast<AppState *>(data);
  background_shutdown(st);
  daemon_client_stop(st);
}

/* --background: start in the top bar without a window (used at login). */
gint on_handle_local_options(GApplication *app, GVariantDict *options, gpointer data) {
  auto *st = static_cast<AppState *>(data);
  if (!g_variant_dict_contains(options, "background"))
    return -1;
  GError *error = nullptr;
  if (!g_application_register(app, nullptr, &error)) {
    g_printerr("%s\n", error->message);
    g_error_free(error);
    return 1;
  }
  if (g_application_get_is_remote(app))
    return 0; // already running: leave it as it is
  st->start_hidden = true;
  return -1;
}

void on_activate(GApplication *app, gpointer data) {
  auto *st = static_cast<AppState *>(data);
  st->app = ADW_APPLICATION(app);
  if (st->start_hidden) {
    st->start_hidden = false;
    // With background mode off there is nothing to show: the app exits.
    return;
  }
  if (!st->window)
    main_window_new(st);
  gtk_window_present(st->window);
}

} // namespace

int main(int argc, char **argv) {
  setlocale(LC_ALL, "");
  bindtextdomain(GETTEXT_PACKAGE, LOCALEDIR);
  bind_textdomain_codeset(GETTEXT_PACKAGE, "UTF-8");
  textdomain(GETTEXT_PACKAGE);

  AppState st;
  AdwApplication *app = adw_application_new(APP_ID, G_APPLICATION_DEFAULT_FLAGS);
  st.app = app;
  const GOptionEntry options[] = {
      {"background", 0, 0, G_OPTION_ARG_NONE, nullptr,
       N_("Start in the top bar without opening a window"), nullptr},
      {nullptr, 0, 0, G_OPTION_ARG_NONE, nullptr, nullptr, nullptr},
  };
  g_application_add_main_option_entries(G_APPLICATION(app), options);
  g_signal_connect(app, "handle-local-options", G_CALLBACK(on_handle_local_options), &st);
  g_signal_connect(app, "startup", G_CALLBACK(on_startup), &st);
  g_signal_connect(app, "shutdown", G_CALLBACK(on_shutdown), &st);
  g_signal_connect(app, "activate", G_CALLBACK(on_activate), &st);
  int status = g_application_run(G_APPLICATION(app), argc, argv);
  g_object_unref(app);
  return status;
}
