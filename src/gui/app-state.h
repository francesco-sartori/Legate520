// SPDX-License-Identifier: GPL-3.0-or-later
/*
 * Legate 520 — shared GUI state.
 *
 * One AppState lives for the whole process. Pages keep pointers to their
 * widgets here; the window owns the widgets. The GUI never touches the EC:
 * every write goes through the y520d system daemon (D-Bus io.github.francesco_sartori.Legate520),
 * and information is read from sysfs, which is world-readable.
 */
#pragma once

#include <adwaita.h>
#include <gtk/gtk.h>

#include <vector>

#include "sysfs.h"

/* A GtkSwitch whose state only changes once the daemon confirms the write
 * (GTK "delayed state": the knob moves at once, the track color follows on
 * success, and the switch snaps back on failure). */
struct DelayedSwitch {
  GtkSwitch *widget = nullptr;
  bool guard = false;   // true while the code itself changes the switch
  bool pending = false; // true while a D-Bus write is in flight
};

struct Tray;

struct AppState {
  AdwApplication *app = nullptr;
  GtkWindow *window = nullptr; // may be hidden (background mode) or absent
  AdwToastOverlay *toasts = nullptr;
  AdwBanner *banner = nullptr;

  // Background mode (background.cpp, tray.cpp).
  GSettings *settings = nullptr; // null when the schema is not installed
  Tray *tray = nullptr;
  bool held = false;         // application hold while running in background
  bool start_hidden = false; // started with --background
  guint orphan_timer = 0;

  // Daemon connection (system bus). Lives as long as the app, not the window.
  guint daemon_watch_id = 0;
  GDBusProxy *daemon = nullptr;
  bool daemon_available = false;
  bool daemon_checked = false;     // availability is known
  bool daemon_unsupported = false; // runs, but refuses this machine
  GCancellable *cancellable = nullptr;

  // power-profiles-daemon (read-only).
  GDBusProxy *ppd = nullptr;

  guint tick_id = 0;

  // Cooling page.
  DelayedSwitch cooling;
  AdwActionRow *cooling_row = nullptr;
  int cooling_state = -1; // -1 unknown, 0 off, 1 on
  struct TemperatureRow {
    sysfs::TempSensor sensor;
    GtkLevelBar *bar = nullptr;
    GtkLabel *value = nullptr;
  };
  std::vector<TemperatureRow> temperature_rows;
  AdwExpanderRow *cores_expander = nullptr;

  // Battery page.
  DelayedSwitch conservation;
  AdwActionRow *charge_row = nullptr;
  AdwActionRow *state_row = nullptr;
  AdwActionRow *power_mode_row = nullptr;

  // Keyboard page.
  AdwPreferencesGroup *backlight_group = nullptr;
  DelayedSwitch backlight; // on/off; Low/High only via Fn+Space

  // System page.
  struct CpuRow {
    GtkLevelBar *bar = nullptr;
    GtkLabel *value = nullptr;
  };
  std::vector<CpuRow> cpu_rows;
  AdwExpanderRow *cpu_expander = nullptr;
  sysfs::CpuSample cpu_prev;
};

/* Pages (page-*.cpp): each builds its AdwPreferencesPage from a resource,
 * stores widget pointers in AppState and returns the page. */
GtkWidget *cooling_page_new(AppState *st);
GtkWidget *battery_page_new(AppState *st);
GtkWidget *keyboard_page_new(AppState *st);
GtkWidget *system_page_new(AppState *st);

/* Periodic refresh (every 2 s) of live values. */
void cooling_page_tick(AppState *st);
void battery_page_tick(AppState *st);
void keyboard_page_tick(AppState *st);
void system_page_tick(AppState *st);

/* Called when the daemon appears or disappears, or reports a change. */
void cooling_page_sync(AppState *st);
void battery_page_sync(AppState *st);
void keyboard_page_sync(AppState *st);
void cooling_apply_state(AppState *st, int state);
/* Asks the daemon to turn Extreme Cooling on/off (switch and top bar menu). */
void cooling_request(AppState *st, bool want);

/* background.cpp */
void background_init(AppState *st);     // at startup
void background_shutdown(AppState *st); // at shutdown
bool background_enabled(const AppState *st);
void background_tray_changed(AppState *st);  // icon registered/unregistered
void background_window_changed(AppState *st); // window created, shown or hidden
void preferences_show(AppState *st);

/* window.cpp */
GtkWindow *main_window_new(AppState *st);
/* Shows or hides the banner from the daemon state (also for a new window). */
void window_sync_banner(AppState *st);
void show_toast(AppState *st, const char *title);
/* Reports a failed write: ignores cancellation, shows a toast and, for
 * unexpected errors, a "Details" button with the technical message. */
void report_error(AppState *st, const char *what_failed, const GError *error);

/* Delayed-switch helpers (window.cpp). */
void delayed_switch_set(DelayedSwitch *sw, bool on);

/* Widget helpers (window.cpp). */
/* Loads a page .ui; returns a new reference to its "page" object. The caller
 * unrefs *builder_out when done looking up widgets. */
GtkWidget *page_from_resource(const char *resource, GtkBuilder **builder_out);
/* A 0–1 level bar without the default warning-colored offsets. */
GtkLevelBar *meter_new(const char *style_class);
/* A right-aligned label with tabular digits for meter values. */
GtkLabel *meter_label_new(int width_chars);
/* A row with a title, a meter and its value label. */
AdwActionRow *meter_row_new(const char *title, GtkLevelBar *bar, GtkLabel *label);
