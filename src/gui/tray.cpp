// SPDX-License-Identifier: GPL-3.0-or-later
/*
 * Legate 520 — top bar icon.
 *
 * GNOME Shell has no tray of its own; Ubuntu enables the AppIndicator
 * extension, which shows StatusNotifierItems. The usual client library
 * (libayatana-appindicator) is built on GTK 3 and can't share a process with
 * GTK 4, so the two small D-Bus interfaces are implemented here with GIO:
 *
 *   /StatusNotifierItem  org.kde.StatusNotifierItem   icon, tooltip
 *   /MenuBar             com.canonical.dbusmenu        the menu
 *
 * The menu is fixed: Open Legate 520, Extreme Cooling (checkmark), Quit.
 */
#include "tray.h"

#include <glib/gi18n.h>
#include <unistd.h>

#include <string>
#include <utility>
#include <vector>

#include "app-state.h"
#include "config.h"

struct Tray {
  AppState *st = nullptr;
  GDBusConnection *conn = nullptr;
  char *bus_name = nullptr;
  guint item_reg = 0;
  guint menu_reg = 0;
  guint own_id = 0;
  guint watch_id = 0;
  bool name_owned = false;
  bool watcher_present = false;
  bool registered = false;
  guint revision = 1;
  GCancellable *cancellable = nullptr;
};

namespace {

constexpr const char *kItemPath = "/StatusNotifierItem";
constexpr const char *kItemIface = "org.kde.StatusNotifierItem";
constexpr const char *kMenuPath = "/MenuBar";
constexpr const char *kMenuIface = "com.canonical.dbusmenu";
constexpr const char *kWatcherName = "org.kde.StatusNotifierWatcher";
constexpr const char *kWatcherPath = "/StatusNotifierWatcher";

enum MenuId { kRoot = 0, kOpen = 1, kCooling = 2, kSeparator = 3, kQuit = 4 };
constexpr int kChildren[] = {kOpen, kCooling, kSeparator, kQuit};

const char kItemXml[] = R"XML(<node>
  <interface name="org.kde.StatusNotifierItem">
    <property name="Category" type="s" access="read"/>
    <property name="Id" type="s" access="read"/>
    <property name="Title" type="s" access="read"/>
    <property name="Status" type="s" access="read"/>
    <property name="WindowId" type="i" access="read"/>
    <property name="IconName" type="s" access="read"/>
    <property name="IconThemePath" type="s" access="read"/>
    <property name="IconPixmap" type="a(iiay)" access="read"/>
    <property name="OverlayIconName" type="s" access="read"/>
    <property name="OverlayIconPixmap" type="a(iiay)" access="read"/>
    <property name="AttentionIconName" type="s" access="read"/>
    <property name="AttentionIconPixmap" type="a(iiay)" access="read"/>
    <property name="AttentionMovieName" type="s" access="read"/>
    <property name="ToolTip" type="(sa(iiay)ss)" access="read"/>
    <property name="ItemIsMenu" type="b" access="read"/>
    <property name="Menu" type="o" access="read"/>
    <method name="ContextMenu"><arg name="x" type="i" direction="in"/><arg name="y" type="i" direction="in"/></method>
    <method name="Activate"><arg name="x" type="i" direction="in"/><arg name="y" type="i" direction="in"/></method>
    <method name="SecondaryActivate"><arg name="x" type="i" direction="in"/><arg name="y" type="i" direction="in"/></method>
    <method name="Scroll"><arg name="delta" type="i" direction="in"/><arg name="orientation" type="s" direction="in"/></method>
    <signal name="NewTitle"/>
    <signal name="NewIcon"/>
    <signal name="NewAttentionIcon"/>
    <signal name="NewOverlayIcon"/>
    <signal name="NewToolTip"/>
    <signal name="NewStatus"><arg name="status" type="s"/></signal>
  </interface>
</node>)XML";

const char kMenuXml[] = R"XML(<node>
  <interface name="com.canonical.dbusmenu">
    <property name="Version" type="u" access="read"/>
    <property name="TextDirection" type="s" access="read"/>
    <property name="Status" type="s" access="read"/>
    <property name="IconThemePath" type="as" access="read"/>
    <method name="GetLayout">
      <arg name="parentId" type="i" direction="in"/>
      <arg name="recursionDepth" type="i" direction="in"/>
      <arg name="propertyNames" type="as" direction="in"/>
      <arg name="revision" type="u" direction="out"/>
      <arg name="layout" type="(ia{sv}av)" direction="out"/>
    </method>
    <method name="GetGroupProperties">
      <arg name="ids" type="ai" direction="in"/>
      <arg name="propertyNames" type="as" direction="in"/>
      <arg name="properties" type="a(ia{sv})" direction="out"/>
    </method>
    <method name="GetProperty">
      <arg name="id" type="i" direction="in"/>
      <arg name="name" type="s" direction="in"/>
      <arg name="value" type="v" direction="out"/>
    </method>
    <method name="Event">
      <arg name="id" type="i" direction="in"/>
      <arg name="eventId" type="s" direction="in"/>
      <arg name="data" type="v" direction="in"/>
      <arg name="timestamp" type="u" direction="in"/>
    </method>
    <method name="EventGroup">
      <arg name="events" type="a(isvu)" direction="in"/>
      <arg name="idErrors" type="ai" direction="out"/>
    </method>
    <method name="AboutToShow">
      <arg name="id" type="i" direction="in"/>
      <arg name="needUpdate" type="b" direction="out"/>
    </method>
    <method name="AboutToShowGroup">
      <arg name="ids" type="ai" direction="in"/>
      <arg name="updatesNeeded" type="ai" direction="out"/>
      <arg name="idErrors" type="ai" direction="out"/>
    </method>
    <signal name="ItemsPropertiesUpdated">
      <arg name="updatedProps" type="a(ia{sv})"/>
      <arg name="removedProps" type="a(ias)"/>
    </signal>
    <signal name="LayoutUpdated">
      <arg name="revision" type="u"/>
      <arg name="parent" type="i"/>
    </signal>
    <signal name="ItemActivationRequested">
      <arg name="id" type="i"/>
      <arg name="timestamp" type="u"/>
    </signal>
  </interface>
</node>)XML";

GDBusNodeInfo *item_info() {
  static GDBusNodeInfo *info = g_dbus_node_info_new_for_xml(kItemXml, nullptr);
  return info;
}

GDBusNodeInfo *menu_info() {
  static GDBusNodeInfo *info = g_dbus_node_info_new_for_xml(kMenuXml, nullptr);
  return info;
}

bool valid_id(int id) { return id >= kRoot && id <= kQuit; }

bool cooling_on(const AppState *st) { return st->daemon_available && st->cooling_state == 1; }

const char *icon_name(const AppState *st) {
  return cooling_on(st) ? APP_ID "-cooling-symbolic" : APP_ID "-symbolic";
}

const char *status_text(const AppState *st) {
  if (!st->daemon_available)
    return _("Extreme Cooling unavailable");
  if (st->cooling.pending)
    return _("Applying…");
  return st->cooling_state == 1 ? _("Extreme Cooling is on") : _("Extreme Cooling is off");
}

GVariant *empty_pixmaps() { return g_variant_new_array(G_VARIANT_TYPE("(iiay)"), nullptr, 0); }

// ---- StatusNotifierItem --------------------------------------------------

GVariant *item_get_property(GDBusConnection *, const char *, const char *, const char *,
                            const char *prop, GError **error, gpointer data) {
  auto *t = static_cast<Tray *>(data);
  const AppState *st = t->st;
  const std::string p = prop;
  if (p == "Category")
    return g_variant_new_string("Hardware");
  if (p == "Id")
    return g_variant_new_string(APP_ID);
  if (p == "Title")
    return g_variant_new_string("Legate 520");
  if (p == "Status")
    return g_variant_new_string("Active");
  if (p == "WindowId")
    return g_variant_new_int32(0);
  if (p == "IconName")
    return g_variant_new_string(icon_name(st));
  if (p == "IconPixmap" || p == "OverlayIconPixmap" || p == "AttentionIconPixmap")
    return empty_pixmaps();
  if (p == "IconThemePath" || p == "OverlayIconName" || p == "AttentionIconName" ||
      p == "AttentionMovieName")
    return g_variant_new_string("");
  if (p == "ToolTip")
    return g_variant_new("(s@a(iiay)ss)", icon_name(st), empty_pixmaps(), "Legate 520",
                         status_text(st));
  if (p == "ItemIsMenu")
    return g_variant_new_boolean(TRUE);
  if (p == "Menu")
    return g_variant_new_object_path(kMenuPath);
  g_set_error(error, G_DBUS_ERROR, G_DBUS_ERROR_UNKNOWN_PROPERTY, "Unknown property %s", prop);
  return nullptr;
}

void show_window(AppState *st) { g_application_activate(G_APPLICATION(st->app)); }

void item_method_call(GDBusConnection *, const char *, const char *, const char *,
                      const char *method, GVariant *, GDBusMethodInvocation *inv, gpointer data) {
  auto *t = static_cast<Tray *>(data);
  g_dbus_method_invocation_return_value(inv, nullptr);
  // ItemIsMenu is set, so hosts normally open the menu; a host that calls
  // Activate anyway (or a middle click) opens the window.
  if (g_strcmp0(method, "Activate") == 0 || g_strcmp0(method, "SecondaryActivate") == 0)
    show_window(t->st);
}

const GDBusInterfaceVTable kItemVtable = {item_method_call, item_get_property, nullptr, {}};

// ---- com.canonical.dbusmenu ---------------------------------------------

GVariant *menu_props(const AppState *st, int id) {
  GVariantBuilder b;
  g_variant_builder_init(&b, G_VARIANT_TYPE("a{sv}"));
  switch (id) {
  case kRoot:
    g_variant_builder_add(&b, "{sv}", "children-display", g_variant_new_string("submenu"));
    break;
  case kOpen:
    g_variant_builder_add(&b, "{sv}", "label", g_variant_new_string(_("Open Legate 520")));
    break;
  case kCooling:
    g_variant_builder_add(&b, "{sv}", "label", g_variant_new_string(_("Extreme Cooling")));
    g_variant_builder_add(&b, "{sv}", "toggle-type", g_variant_new_string("checkmark"));
    g_variant_builder_add(&b, "{sv}", "toggle-state", g_variant_new_int32(cooling_on(st) ? 1 : 0));
    g_variant_builder_add(&b, "{sv}", "enabled",
                          g_variant_new_boolean(st->daemon_available && !st->cooling.pending));
    break;
  case kSeparator:
    g_variant_builder_add(&b, "{sv}", "type", g_variant_new_string("separator"));
    break;
  case kQuit:
    g_variant_builder_add(&b, "{sv}", "label", g_variant_new_string(_("Quit")));
    break;
  default:
    break;
  }
  return g_variant_builder_end(&b);
}

GVariant *menu_layout(const AppState *st, int id, int depth) {
  GVariantBuilder children;
  g_variant_builder_init(&children, G_VARIANT_TYPE("av"));
  if (id == kRoot && depth != 0)
    for (int child : kChildren)
      g_variant_builder_add(&children, "v", menu_layout(st, child, depth - 1));
  return g_variant_new("(i@a{sv}av)", id, menu_props(st, id), &children);
}

void menu_event(Tray *t, int id, const char *event) {
  if (g_strcmp0(event, "clicked") != 0)
    return;
  AppState *st = t->st;
  switch (id) {
  case kOpen:
    show_window(st);
    break;
  case kCooling:
    if (st->daemon_available && !st->cooling.pending)
      cooling_request(st, st->cooling_state != 1);
    break;
  case kQuit:
    g_application_quit(G_APPLICATION(st->app));
    break;
  default:
    break;
  }
}

void menu_method_call(GDBusConnection *, const char *, const char *, const char *,
                      const char *method, GVariant *params, GDBusMethodInvocation *inv,
                      gpointer data) {
  auto *t = static_cast<Tray *>(data);
  const AppState *st = t->st;
  const std::string m = method;

  if (m == "GetLayout") {
    gint32 parent = 0, depth = -1;
    g_variant_get(params, "(ii^a&s)", &parent, &depth, nullptr);
    if (!valid_id(parent)) {
      g_dbus_method_invocation_return_error(inv, G_DBUS_ERROR, G_DBUS_ERROR_INVALID_ARGS,
                                            "Unknown menu item %d", parent);
      return;
    }
    g_dbus_method_invocation_return_value(
        inv, g_variant_new("(u@(ia{sv}av))", t->revision, menu_layout(st, parent, depth)));
  } else if (m == "GetGroupProperties") {
    GVariantIter *ids = nullptr;
    g_variant_get(params, "(ai^a&s)", &ids, nullptr);
    GVariantBuilder b;
    g_variant_builder_init(&b, G_VARIANT_TYPE("a(ia{sv})"));
    gint32 id;
    while (g_variant_iter_next(ids, "i", &id))
      if (valid_id(id))
        g_variant_builder_add(&b, "(i@a{sv})", id, menu_props(st, id));
    g_variant_iter_free(ids);
    g_dbus_method_invocation_return_value(inv, g_variant_new("(a(ia{sv}))", &b));
  } else if (m == "GetProperty") {
    gint32 id = 0;
    const char *name = nullptr;
    g_variant_get(params, "(i&s)", &id, &name);
    GVariant *props = valid_id(id) ? g_variant_ref_sink(menu_props(st, id)) : nullptr;
    GVariant *value = props ? g_variant_lookup_value(props, name, nullptr) : nullptr;
    if (props)
      g_variant_unref(props);
    if (!value) {
      g_dbus_method_invocation_return_error(inv, G_DBUS_ERROR, G_DBUS_ERROR_INVALID_ARGS,
                                            "No property %s on item %d", name, id);
      return;
    }
    g_dbus_method_invocation_return_value(inv, g_variant_new("(v)", value));
    g_variant_unref(value);
  } else if (m == "Event") {
    gint32 id = 0;
    const char *event = nullptr;
    g_variant_get(params, "(i&svu)", &id, &event, nullptr, nullptr);
    std::string ev = event; // `params` is freed with the invocation
    g_dbus_method_invocation_return_value(inv, nullptr);
    menu_event(t, id, ev.c_str());
  } else if (m == "EventGroup") {
    GVariantIter *events = nullptr;
    g_variant_get(params, "(a(isvu))", &events);
    std::vector<std::pair<int, std::string>> todo;
    gint32 id;
    const char *event;
    GVariant *ev_data;
    guint32 ts;
    while (g_variant_iter_next(events, "(i&svu)", &id, &event, &ev_data, &ts)) {
      todo.emplace_back(id, event);
      g_variant_unref(ev_data);
    }
    g_variant_iter_free(events);
    g_dbus_method_invocation_return_value(inv, g_variant_new("(@ai)",
                                                             g_variant_new_array(G_VARIANT_TYPE_INT32, nullptr, 0)));
    for (const auto &e : todo)
      menu_event(t, e.first, e.second.c_str());
  } else if (m == "AboutToShow") {
    g_dbus_method_invocation_return_value(inv, g_variant_new("(b)", FALSE));
  } else if (m == "AboutToShowGroup") {
    GVariant *none = g_variant_new_array(G_VARIANT_TYPE_INT32, nullptr, 0);
    GVariant *none2 = g_variant_new_array(G_VARIANT_TYPE_INT32, nullptr, 0);
    g_dbus_method_invocation_return_value(inv, g_variant_new("(@ai@ai)", none, none2));
  } else {
    g_dbus_method_invocation_return_error(inv, G_DBUS_ERROR, G_DBUS_ERROR_UNKNOWN_METHOD,
                                          "Unknown method %s", method);
  }
}

GVariant *menu_get_property(GDBusConnection *, const char *, const char *, const char *,
                            const char *prop, GError **error, gpointer) {
  const std::string p = prop;
  if (p == "Version")
    return g_variant_new_uint32(3);
  if (p == "TextDirection")
    return g_variant_new_string(gtk_widget_get_default_direction() == GTK_TEXT_DIR_RTL ? "rtl"
                                                                                       : "ltr");
  if (p == "Status")
    return g_variant_new_string("normal");
  if (p == "IconThemePath")
    return g_variant_new_strv(nullptr, 0);
  g_set_error(error, G_DBUS_ERROR, G_DBUS_ERROR_UNKNOWN_PROPERTY, "Unknown property %s", prop);
  return nullptr;
}

const GDBusInterfaceVTable kMenuVtable = {menu_method_call, menu_get_property, nullptr, {}};

// ---- Registration with the watcher -----------------------------------------

void set_registered(Tray *t, bool registered) {
  if (t->registered == registered)
    return;
  t->registered = registered;
  background_tray_changed(t->st);
}

void on_registered(GObject *source, GAsyncResult *res, gpointer data) {
  GError *error = nullptr;
  GVariant *reply = g_dbus_connection_call_finish(G_DBUS_CONNECTION(source), res, &error);
  if (!reply) {
    if (!g_error_matches(error, G_IO_ERROR, G_IO_ERROR_CANCELLED)) {
      g_warning("Could not register the top bar icon: %s", error->message);
      set_registered(static_cast<Tray *>(data), false);
    }
    g_error_free(error);
    return;
  }
  g_variant_unref(reply);
  set_registered(static_cast<Tray *>(data), true);
}

void try_register(Tray *t) {
  if (!t->name_owned || !t->watcher_present)
    return;
  g_dbus_connection_call(t->conn, kWatcherName, kWatcherPath, kWatcherName,
                         "RegisterStatusNotifierItem", g_variant_new("(s)", t->bus_name),
                         nullptr, G_DBUS_CALL_FLAGS_NONE, 5000, t->cancellable, on_registered, t);
}

void on_name_acquired(GDBusConnection *, const char *, gpointer data) {
  auto *t = static_cast<Tray *>(data);
  t->name_owned = true;
  try_register(t);
}

void on_name_lost(GDBusConnection *, const char *name, gpointer data) {
  auto *t = static_cast<Tray *>(data);
  if (t->name_owned)
    g_warning("Lost the top bar icon bus name %s", name);
  t->name_owned = false;
  set_registered(t, false);
}

void on_watcher_appeared(GDBusConnection *, const char *, const char *, gpointer data) {
  auto *t = static_cast<Tray *>(data);
  t->watcher_present = true;
  try_register(t);
}

void on_watcher_vanished(GDBusConnection *, const char *, gpointer data) {
  auto *t = static_cast<Tray *>(data);
  t->watcher_present = false;
  set_registered(t, false);
}

GDBusConnection *session_connection(AppState *st) {
  GDBusConnection *conn = g_application_get_dbus_connection(G_APPLICATION(st->app));
  if (conn)
    return G_DBUS_CONNECTION(g_object_ref(conn));
  return g_bus_get_sync(G_BUS_TYPE_SESSION, nullptr, nullptr);
}

void emit(Tray *t, const char *path, const char *iface, const char *signal, GVariant *params) {
  g_dbus_connection_emit_signal(t->conn, nullptr, path, iface, signal, params, nullptr);
}

} // namespace

void tray_start(AppState *st) {
  if (st->tray)
    return;
  auto *t = new Tray;
  t->st = st;
  t->conn = session_connection(st);
  if (!t->conn) {
    g_warning("No session bus: the top bar icon is not available");
    delete t;
    return;
  }
  st->tray = t;
  t->cancellable = g_cancellable_new();
  t->bus_name = g_strdup_printf("org.kde.StatusNotifierItem-%d-1", static_cast<int>(getpid()));

  GError *error = nullptr;
  t->item_reg = g_dbus_connection_register_object(t->conn, kItemPath, item_info()->interfaces[0],
                                                  &kItemVtable, t, nullptr, &error);
  if (!t->item_reg) {
    g_warning("Could not export the top bar icon: %s", error->message);
    g_clear_error(&error);
  }
  t->menu_reg = g_dbus_connection_register_object(t->conn, kMenuPath, menu_info()->interfaces[0],
                                                  &kMenuVtable, t, nullptr, &error);
  if (!t->menu_reg) {
    g_warning("Could not export the top bar menu: %s", error->message);
    g_clear_error(&error);
  }
  t->own_id = g_bus_own_name_on_connection(t->conn, t->bus_name, G_BUS_NAME_OWNER_FLAGS_NONE,
                                           on_name_acquired, on_name_lost, t, nullptr);
  t->watch_id = g_bus_watch_name_on_connection(t->conn, kWatcherName,
                                               G_BUS_NAME_WATCHER_FLAGS_NONE, on_watcher_appeared,
                                               on_watcher_vanished, t, nullptr);
}

void tray_stop(AppState *st) {
  Tray *t = st->tray;
  if (!t)
    return;
  st->tray = nullptr;
  g_cancellable_cancel(t->cancellable);
  if (t->watch_id)
    g_bus_unwatch_name(t->watch_id);
  if (t->own_id)
    g_bus_unown_name(t->own_id); // the watcher drops the item when the name goes
  if (t->item_reg)
    g_dbus_connection_unregister_object(t->conn, t->item_reg);
  if (t->menu_reg)
    g_dbus_connection_unregister_object(t->conn, t->menu_reg);
  g_object_unref(t->cancellable);
  g_object_unref(t->conn);
  g_free(t->bus_name);
  delete t;
  background_tray_changed(st);
}

void tray_update(AppState *st) {
  Tray *t = st->tray;
  if (!t || !t->item_reg)
    return;
  emit(t, kItemPath, kItemIface, "NewIcon", nullptr);
  emit(t, kItemPath, kItemIface, "NewToolTip", nullptr);
  // Hosts that cache properties listen to PropertiesChanged instead.
  GVariantBuilder changed;
  g_variant_builder_init(&changed, G_VARIANT_TYPE("a{sv}"));
  g_variant_builder_add(&changed, "{sv}", "IconName", g_variant_new_string(icon_name(st)));
  emit(t, kItemPath, "org.freedesktop.DBus.Properties", "PropertiesChanged",
       g_variant_new("(sa{sv}as)", kItemIface, &changed, nullptr));

  if (t->menu_reg) {
    GVariantBuilder items;
    g_variant_builder_init(&items, G_VARIANT_TYPE("a(ia{sv})"));
    g_variant_builder_add(&items, "(i@a{sv})", static_cast<gint32>(kCooling),
                          menu_props(st, kCooling));
    emit(t, kMenuPath, kMenuIface, "ItemsPropertiesUpdated",
         g_variant_new("(a(ia{sv})@a(ias))", &items,
                       g_variant_new_array(G_VARIANT_TYPE("(ias)"), nullptr, 0)));
  }
}

bool tray_is_shown(const AppState *st) { return st->tray && st->tray->registered; }

bool tray_host_present(AppState *st) {
  if (st->tray)
    return st->tray->watcher_present;
  GDBusConnection *conn = session_connection(st);
  if (!conn)
    return false;
  GVariant *reply = g_dbus_connection_call_sync(
      conn, "org.freedesktop.DBus", "/org/freedesktop/DBus", "org.freedesktop.DBus",
      "NameHasOwner", g_variant_new("(s)", kWatcherName), G_VARIANT_TYPE("(b)"),
      G_DBUS_CALL_FLAGS_NONE, 1000, nullptr, nullptr);
  g_object_unref(conn);
  gboolean present = FALSE;
  if (reply) {
    g_variant_get(reply, "(b)", &present);
    g_variant_unref(reply);
  }
  return present;
}
