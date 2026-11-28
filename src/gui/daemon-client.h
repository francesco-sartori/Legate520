// SPDX-License-Identifier: GPL-3.0-or-later
/*
 * Legate 520 — asynchronous client for the y520d daemon and for
 * power-profiles-daemon. Nothing here blocks the main loop: the window stays
 * responsive while polkit asks for the password.
 */
#pragma once

#include <gio/gio.h>

#include <functional>

struct AppState;

/* Result callback: exactly one of result/error is non-null. The result is
 * owned by the caller of the callback (do not unref it). */
using DaemonReply = std::function<void(GVariant *result, const GError *error)>;

/* Starts watching io.github.francesco_sartori.Legate520 on the system bus. The pages are synced
 * whenever the daemon appears or disappears. */
void daemon_client_start(AppState *st);
void daemon_client_stop(AppState *st);

/* Calls a daemon method. Reads use a short timeout; writes may wait for the
 * polkit password dialog. Without a daemon the reply is an error. */
void daemon_call(AppState *st, const char *method, GVariant *params, bool is_write,
                 DaemonReply reply);

/* True for the error polkit returns when authentication is canceled or
 * refused. */
bool daemon_error_is_access_denied(const GError *error);
