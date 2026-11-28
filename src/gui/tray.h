// SPDX-License-Identifier: GPL-3.0-or-later
/*
 * Legate 520 — top bar icon (StatusNotifierItem + com.canonical.dbusmenu).
 */
#pragma once

struct AppState;

/* Exports the icon and its menu on the session bus and registers them with
 * the StatusNotifierWatcher (on Ubuntu: the AppIndicator extension) whenever
 * one is running. */
void tray_start(AppState *st);
void tray_stop(AppState *st);

/* Refreshes the icon, tooltip and menu after a cooling/daemon change. */
void tray_update(AppState *st);

/* True while the icon is registered with a running watcher. */
bool tray_is_shown(const AppState *st);

/* True if a StatusNotifierWatcher runs on the session bus, whether or not the
 * icon is started. */
bool tray_host_present(AppState *st);
