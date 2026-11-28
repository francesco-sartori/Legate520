// SPDX-License-Identifier: GPL-3.0-or-later
/*
 * Legate 520 — main window: header bar with view switcher, banner for the
 * read-only fallback, toasts for errors, and the four pages.
 */
#include <glib/gi18n.h>

#include "app-state.h"
#include "daemon-client.h"

namespace {

constexpr guint kTickSeconds = 2;

bool window_visible(const AppState *st) {
  return st->window && gtk_widget_get_visible(GTK_WIDGET(st->window));
}

gboolean on_tick(gpointer data) {
  auto *st = static_cast<AppState *>(data);
  // Hidden in background mode: nothing to refresh until it is shown again.
  if (!window_visible(st))
    return G_SOURCE_CONTINUE;
  cooling_page_tick(st);
  battery_page_tick(st);
  keyboard_page_tick(st);
  system_page_tick(st);
  return G_SOURCE_CONTINUE;
}

void on_window_destroy(GtkWidget *, gpointer data) {
  auto *st = static_cast<AppState *>(data);
  if (st->tick_id) {
    g_source_remove(st->tick_id);
    st->tick_id = 0;
  }
  // The daemon client and the top bar icon outlive the window: forget every
  // widget so late replies only update state.
  st->window = nullptr;
  st->toasts = nullptr;
  st->banner = nullptr;
  st->cooling.widget = nullptr;
  st->cooling_row = nullptr;
  st->temperature_rows.clear();
  st->cores_expander = nullptr;
  st->conservation.widget = nullptr;
  st->charge_row = nullptr;
  st->state_row = nullptr;
  st->power_mode_row = nullptr;
  st->backlight_group = nullptr;
  st->backlight.widget = nullptr;
  st->cpu_rows.clear();
  st->cpu_expander = nullptr;
  background_window_changed(st);
}

void on_window_visible(GObject *, GParamSpec *, gpointer data) {
  auto *st = static_cast<AppState *>(data);
  if (window_visible(st))
    on_tick(st); // refresh at once instead of waiting for the next tick
  background_window_changed(st);
}

/* While the window is hidden, messages go to the desktop notifications. */
void notify(AppState *st, const char *title, const char *body) {
  GNotification *n = g_notification_new(title);
  if (body)
    g_notification_set_body(n, body);
  g_application_send_notification(G_APPLICATION(st->app), "error", n);
  g_object_unref(n);
}

struct ErrorDetails {
  AppState *st;
  char *heading;
  char *body;
};

void error_details_free(gpointer data, GClosure *) {
  auto *d = static_cast<ErrorDetails *>(data);
  g_free(d->heading);
  g_free(d->body);
  delete d;
}

void on_details_clicked(AdwToast *, gpointer data) {
  auto *d = static_cast<ErrorDetails *>(data);
  if (!d->st->window)
    return;
  AdwDialog *dialog = adw_alert_dialog_new(d->heading, d->body);
  adw_alert_dialog_add_response(ADW_ALERT_DIALOG(dialog), "close", _("_Close"));
  adw_dialog_present(dialog, GTK_WIDGET(d->st->window));
}

/* Takes ownership of the page reference returned by *_page_new(). */
void add_page(AdwViewStack *stack, GtkWidget *page, const char *name, const char *title,
              const char *icon) {
  adw_view_stack_add_titled_with_icon(stack, page, name, title, icon);
  g_object_unref(page);
}

} // namespace

GtkWidget *page_from_resource(const char *resource, GtkBuilder **builder_out) {
  GtkBuilder *builder = gtk_builder_new_from_resource(resource);
  auto *page = GTK_WIDGET(g_object_ref(gtk_builder_get_object(builder, "page")));
  *builder_out = builder;
  return page;
}

GtkLevelBar *meter_new(const char *style_class) {
  auto *bar = GTK_LEVEL_BAR(gtk_level_bar_new_for_interval(0.0, 1.0));
  gtk_level_bar_set_mode(bar, GTK_LEVEL_BAR_MODE_CONTINUOUS);
  // Drop the default low/high/full offsets: Adwaita paints "low" in the
  // warning color, which is wrong for usage and temperature meters.
  gtk_level_bar_remove_offset_value(bar, GTK_LEVEL_BAR_OFFSET_LOW);
  gtk_level_bar_remove_offset_value(bar, GTK_LEVEL_BAR_OFFSET_HIGH);
  gtk_level_bar_remove_offset_value(bar, GTK_LEVEL_BAR_OFFSET_FULL);
  gtk_widget_add_css_class(GTK_WIDGET(bar), style_class);
  gtk_widget_set_size_request(GTK_WIDGET(bar), 120, -1);
  gtk_widget_set_valign(GTK_WIDGET(bar), GTK_ALIGN_CENTER);
  return bar;
}

GtkLabel *meter_label_new(int width_chars) {
  auto *label = GTK_LABEL(gtk_label_new("—"));
  gtk_label_set_width_chars(label, width_chars);
  gtk_label_set_xalign(label, 1.0);
  gtk_widget_add_css_class(GTK_WIDGET(label), "numeric");
  return label;
}

AdwActionRow *meter_row_new(const char *title, GtkLevelBar *bar, GtkLabel *label) {
  auto *row = ADW_ACTION_ROW(adw_action_row_new());
  adw_preferences_row_set_title(ADW_PREFERENCES_ROW(row), title);
  adw_action_row_add_suffix(row, GTK_WIDGET(bar));
  adw_action_row_add_suffix(row, GTK_WIDGET(label));
  return row;
}

void show_toast(AppState *st, const char *title) {
  if (!window_visible(st))
    notify(st, title, nullptr);
  else if (st->toasts)
    adw_toast_overlay_add_toast(st->toasts, adw_toast_new(title));
}

void report_error(AppState *st, const char *what_failed, const GError *error) {
  if (!error || g_error_matches(error, G_IO_ERROR, G_IO_ERROR_CANCELLED))
    return;
  if (daemon_error_is_access_denied(error)) {
    show_toast(st, _("Not authorized to change this setting"));
    return;
  }
  if (g_error_matches(error, G_IO_ERROR, G_IO_ERROR_NOT_CONNECTED)) {
    show_toast(st, _("System service is not running"));
    return;
  }
  // The daemon allows one Extreme Cooling change every few seconds.
  if (g_error_matches(error, G_DBUS_ERROR, G_DBUS_ERROR_LIMITS_EXCEEDED)) {
    show_toast(st, _("Changed too recently, try again in a few seconds"));
    return;
  }
  // Show the daemon's message without the "GDBus.Error:org.freedesktop…" prefix.
  GError *copy = g_error_copy(error);
  g_dbus_error_strip_remote_error(copy);
  char *message = g_strdup(copy->message);
  g_error_free(copy);
  g_warning("%s: %s", what_failed, error->message);

  if (!window_visible(st) || !st->toasts) {
    notify(st, what_failed, message);
    g_free(message);
    return;
  }
  AdwToast *toast = adw_toast_new(what_failed);
  adw_toast_set_button_label(toast, _("_Details"));
  adw_toast_set_use_markup(toast, FALSE);
  auto *details = new ErrorDetails{st, g_strdup(what_failed), message};
  g_signal_connect_data(toast, "button-clicked", G_CALLBACK(on_details_clicked), details,
                        error_details_free, GConnectFlags(0));
  adw_toast_overlay_add_toast(st->toasts, toast);
}

void delayed_switch_set(DelayedSwitch *sw, bool on) {
  if (!sw->widget)
    return;
  sw->guard = true;
  gtk_switch_set_active(sw->widget, on);
  gtk_switch_set_state(sw->widget, on);
  sw->guard = false;
}

/* The patterned background has a light and a dark tile and is turned off in
 * high contrast. CSS media queries would do this, but they need GTK 4.16 and
 * libadwaita 1.6, and style-dark.css/style-hc.css are deprecated there, so
 * the style manager's state is mirrored as CSS classes on the window. */
static void update_pattern_classes(AdwStyleManager *manager, GParamSpec *, gpointer data) {
  auto *widget = GTK_WIDGET(data);
  if (adw_style_manager_get_dark(manager))
    gtk_widget_add_css_class(widget, "dark-style");
  else
    gtk_widget_remove_css_class(widget, "dark-style");
  if (adw_style_manager_get_high_contrast(manager))
    gtk_widget_add_css_class(widget, "high-contrast");
  else
    gtk_widget_remove_css_class(widget, "high-contrast");
}

GtkWindow *main_window_new(AppState *st) {
  GtkBuilder *builder = gtk_builder_new_from_resource("/io/github/francesco_sartori/Legate520/ui/window.ui");
  auto *window = GTK_WINDOW(gtk_builder_get_object(builder, "window"));
  gtk_window_set_application(window, GTK_APPLICATION(st->app));
  st->window = window;
  st->toasts = ADW_TOAST_OVERLAY(gtk_builder_get_object(builder, "toast_overlay"));
  st->banner = ADW_BANNER(gtk_builder_get_object(builder, "banner"));
  auto *stack = ADW_VIEW_STACK(gtk_builder_get_object(builder, "stack"));

  add_page(stack, cooling_page_new(st), "cooling", _("Cooling"), "y520-fan-symbolic");
  add_page(stack, battery_page_new(st), "battery", _("Battery"), "battery-level-80-symbolic");
  add_page(stack, keyboard_page_new(st), "keyboard", _("Keyboard"), "input-keyboard-symbolic");
  add_page(stack, system_page_new(st), "system", _("System"), "computer-symbolic");
  g_object_unref(builder);

  g_signal_connect(window, "destroy", G_CALLBACK(on_window_destroy), st);

  AdwStyleManager *style = adw_style_manager_get_default();
  g_signal_connect_object(style, "notify::dark", G_CALLBACK(update_pattern_classes), window,
                          G_CONNECT_DEFAULT);
  g_signal_connect_object(style, "notify::high-contrast", G_CALLBACK(update_pattern_classes),
                          window, G_CONNECT_DEFAULT);
  update_pattern_classes(style, nullptr, window);

  g_signal_connect(window, "notify::visible", G_CALLBACK(on_window_visible), st);

  // The daemon client runs since startup: show what it knows so far.
  window_sync_banner(st);
  cooling_page_sync(st);
  battery_page_sync(st);
  keyboard_page_sync(st);
  st->tick_id = g_timeout_add_seconds(kTickSeconds, on_tick, st);
  background_window_changed(st);
  return window;
}

void window_sync_banner(AppState *st) {
  if (!st->banner)
    return;
  adw_banner_set_title(st->banner,
                       st->daemon_unsupported
                           ? _("This laptop is not supported. Settings are read-only.")
                           : _("System service is not running. Settings are read-only."));
  adw_banner_set_revealed(st->banner, st->daemon_checked && !st->daemon_available);
}
