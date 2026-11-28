// SPDX-License-Identifier: GPL-3.0-or-later
/*
 * Legate 520 — asynchronous client for the y520d daemon and for
 * power-profiles-daemon.
 */
#include "daemon-client.h"

#include <glib/gi18n.h>

#include "app-state.h"

namespace {

constexpr const char *kBusName = "io.github.francesco_sartori.Legate520";
constexpr const char *kBusPath = "/io/github/francesco_sartori/Legate520";
constexpr const char *kBusIface = "io.github.francesco_sartori.Legate520";

constexpr const char *kPpdName = "net.hadess.PowerProfiles";
constexpr const char *kPpdPath = "/net/hadess/PowerProfiles";

constexpr int kReadTimeoutMs = 5000;
// Writes wait for polkit: the user may take a while to type the password.
constexpr int kWriteTimeoutMs = 120000;

/* `unsupported`: the daemon runs but refuses this machine (it only touches
 * the EC of the Y520-15IKBN). */
void set_daemon_available(AppState *st, bool available, bool unsupported = false) {
  st->daemon_available = available;
  if (st->banner) {
    adw_banner_set_title(st->banner,
                         unsupported
                             ? _("This laptop is not supported. Settings are read-only.")
                             : _("System service is not running. Settings are read-only."));
    adw_banner_set_revealed(st->banner, !available);
  }
  cooling_page_sync(st);
  battery_page_sync(st);
  keyboard_page_sync(st);
}

void on_daemon_signal(GDBusProxy *, const char *, const char *signal, GVariant *params,
                      gpointer data) {
  auto *st = static_cast<AppState *>(data);
  if (g_strcmp0(signal, "ExtremeCoolingChanged") == 0 &&
      g_variant_is_of_type(params, G_VARIANT_TYPE("(b)"))) {
    gboolean on = FALSE;
    g_variant_get(params, "(b)", &on);
    cooling_apply_state(st, on ? 1 : 0);
  }
}

void on_proxy_ready(GObject *, GAsyncResult *res, gpointer data) {
  GError *error = nullptr;
  GDBusProxy *proxy = g_dbus_proxy_new_finish(res, &error);
  if (!proxy) {
    if (!g_error_matches(error, G_IO_ERROR, G_IO_ERROR_CANCELLED)) {
      g_warning("Could not create the daemon proxy: %s", error->message);
      set_daemon_available(static_cast<AppState *>(data), false);
    }
    g_error_free(error);
    return;
  }
  auto *st = static_cast<AppState *>(data);
  g_clear_object(&st->daemon);
  st->daemon = proxy;
  g_signal_connect(proxy, "g-signal", G_CALLBACK(on_daemon_signal), st);

  // Probe: the daemon may own its name but be unable to reach the EC
  // (for example when ioperm failed). Treat that as unavailable.
  daemon_call(st, "GetExtremeCooling", nullptr, false,
              [st](GVariant *result, const GError *err) {
                if (err) {
                  g_warning("Daemon is running but not usable: %s", err->message);
                  set_daemon_available(
                      st, false,
                      g_error_matches(err, G_DBUS_ERROR, G_DBUS_ERROR_NOT_SUPPORTED));
                  return;
                }
                gboolean on = FALSE;
                g_variant_get(result, "(b)", &on);
                set_daemon_available(st, true);
                cooling_apply_state(st, on ? 1 : 0);
              });
}

void on_name_appeared(GDBusConnection *conn, const char *name, const char *, gpointer data) {
  auto *st = static_cast<AppState *>(data);
  g_dbus_proxy_new(conn, G_DBUS_PROXY_FLAGS_DO_NOT_LOAD_PROPERTIES, nullptr, name, kBusPath,
                   kBusIface, st->cancellable, on_proxy_ready, st);
}

void on_name_vanished(GDBusConnection *, const char *, gpointer data) {
  auto *st = static_cast<AppState *>(data);
  g_clear_object(&st->daemon);
  set_daemon_available(st, false);
}

void on_ppd_changed(GDBusProxy *, GVariant *, const char *const *, gpointer data) {
  battery_page_sync(static_cast<AppState *>(data));
}

void on_ppd_owner_changed(GObject *, GParamSpec *, gpointer data) {
  battery_page_sync(static_cast<AppState *>(data));
}

void on_ppd_ready(GObject *, GAsyncResult *res, gpointer data) {
  GError *error = nullptr;
  GDBusProxy *proxy = g_dbus_proxy_new_for_bus_finish(res, &error);
  if (!proxy) {
    if (!g_error_matches(error, G_IO_ERROR, G_IO_ERROR_CANCELLED))
      g_message("power-profiles-daemon is not available: %s", error->message);
    g_error_free(error);
    return;
  }
  auto *st = static_cast<AppState *>(data);
  st->ppd = proxy;
  g_signal_connect(proxy, "g-properties-changed", G_CALLBACK(on_ppd_changed), st);
  g_signal_connect(proxy, "notify::g-name-owner", G_CALLBACK(on_ppd_owner_changed), st);
  battery_page_sync(st);
}

struct PendingCall {
  DaemonReply reply;
};

void on_call_done(GObject *source, GAsyncResult *res, gpointer data) {
  auto *call = static_cast<PendingCall *>(data);
  GError *error = nullptr;
  GVariant *result = g_dbus_proxy_call_finish(G_DBUS_PROXY(source), res, &error);
  // After cancellation the window is gone: do not touch any widget.
  if (!g_error_matches(error, G_IO_ERROR, G_IO_ERROR_CANCELLED))
    call->reply(result, error);
  if (result)
    g_variant_unref(result);
  if (error)
    g_error_free(error);
  delete call;
}

} // namespace

void daemon_client_start(AppState *st) {
  st->cancellable = g_cancellable_new();
  st->daemon_watch_id =
      g_bus_watch_name(G_BUS_TYPE_SYSTEM, kBusName, G_BUS_NAME_WATCHER_FLAGS_NONE,
                       on_name_appeared, on_name_vanished, st, nullptr);
  g_dbus_proxy_new_for_bus(G_BUS_TYPE_SYSTEM, G_DBUS_PROXY_FLAGS_NONE, nullptr, kPpdName,
                           kPpdPath, kPpdName, st->cancellable, on_ppd_ready, st);
}

void daemon_client_stop(AppState *st) {
  if (st->cancellable)
    g_cancellable_cancel(st->cancellable);
  if (st->daemon_watch_id) {
    g_bus_unwatch_name(st->daemon_watch_id);
    st->daemon_watch_id = 0;
  }
  if (st->daemon)
    g_signal_handlers_disconnect_by_data(st->daemon, st);
  if (st->ppd)
    g_signal_handlers_disconnect_by_data(st->ppd, st);
  g_clear_object(&st->daemon);
  g_clear_object(&st->ppd);
  g_clear_object(&st->cancellable);
}

void daemon_call(AppState *st, const char *method, GVariant *params, bool is_write,
                 DaemonReply reply) {
  if (!st->daemon) {
    if (params)
      g_variant_unref(g_variant_ref_sink(params));
    GError *error = g_error_new_literal(G_IO_ERROR, G_IO_ERROR_NOT_CONNECTED,
                                        _("System service is not running"));
    reply(nullptr, error);
    g_error_free(error);
    return;
  }
  g_dbus_proxy_call(st->daemon, method, params, G_DBUS_CALL_FLAGS_NONE,
                    is_write ? kWriteTimeoutMs : kReadTimeoutMs, st->cancellable, on_call_done,
                    new PendingCall{std::move(reply)});
}

bool daemon_error_is_access_denied(const GError *error) {
  return error && g_error_matches(error, G_DBUS_ERROR, G_DBUS_ERROR_ACCESS_DENIED);
}
