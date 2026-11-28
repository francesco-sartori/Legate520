// SPDX-License-Identifier: GPL-3.0-or-later
// y520d — Legate 520 system daemon for the Lenovo Legion Y520.
// D-Bus: io.github.francesco_sartori.Legate520 (also the legacy
// org.lenovo.Y520 name, kept so older clients keep working).
// No dependency on src/ec or src/gui: the minimal EC logic is duplicated here.

#include <gio/gio.h>
#include <glib.h>

#include <sys/io.h>
#include <unistd.h>

#include <glob.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include <string>

// ---------------------------------------------------------------- EC local ---
// Constants ported 1:1 from ec4Linux.py (ExtremeCoolingy520, GPL-3.0).
namespace ec {
constexpr uint16_t EC_SC = 0x66;
constexpr uint16_t EC_DATA = 0x62;
constexpr uint8_t RD_EC = 0x80;
constexpr uint8_t WR_EC = 0x81;
constexpr uint8_t REG = 0xBD;
constexpr uint8_t VAL_ON = 0x40;
constexpr uint8_t VAL_OFF = 0x00;

static bool dry_mode() {
    const char* v = g_getenv("Y520_DRY");
    return v && (v[0] == '1') && (v[1] == '\0');
}

// Virtual state for tests/CI (Y520_DRY=1): no ioperm/inb/outb.
static uint8_t s_dry_reg = VAL_OFF;
static bool s_io_ok = false;

static bool is_dry() { return dry_mode(); }

static bool io_init() {
    if (is_dry())
        return true;
    if (s_io_ok)
        return true;
    if (ioperm(EC_DATA, 1, 1) != 0)
        return false;
    if (ioperm(EC_SC, 1, 1) != 0)
        return false;
    s_io_ok = true;
    return true;
}

static bool ec_wait(uint16_t port, uint8_t flag, uint8_t val) {
    for (int i = 0; i < 100; ++i) {
        uint8_t d = inb(port);
        if (((d >> flag) & 0x1) == val)
            return true;
        usleep(1000);
    }
    return false;
}

static bool ec_read(uint8_t reg, uint8_t& out) {
    if (is_dry()) {
        out = (reg == REG) ? s_dry_reg : 0;
        return true;
    }
    if (!io_init())
        return false;
    if (!ec_wait(EC_SC, 1, 0))
        return false;
    outb(RD_EC, EC_SC);
    if (!ec_wait(EC_SC, 1, 0))
        return false;
    outb(reg, EC_DATA);
    if (!ec_wait(EC_SC, 0, 1))
        return false;
    out = inb(EC_DATA);
    return true;
}

static bool ec_write(uint8_t reg, uint8_t val) {
    if (is_dry()) {
        if (reg == REG)
            s_dry_reg = val;
        return true;
    }
    if (!io_init())
        return false;
    if (!ec_wait(EC_SC, 1, 0))
        return false;
    outb(WR_EC, EC_SC);
    if (!ec_wait(EC_SC, 1, 0))
        return false;
    outb(reg, EC_DATA);
    if (!ec_wait(EC_SC, 1, 0))
        return false;
    outb(val, EC_DATA);
    if (!ec_wait(EC_SC, 1, 0))
        return false;
    return true;
}

static bool activate() { return ec_write(REG, VAL_ON); }
static bool deactivate() { return ec_write(REG, VAL_OFF); }

static bool is_active(bool& out) {
    uint8_t v = 0;
    if (!ec_read(REG, v))
        return false;
    out = (v == VAL_ON);
    return true;
}
} // namespace ec

// --------------------------------------------------------------- sysfs -------
static const char* CONSERVATION_GLOB =
    "/sys/bus/platform/drivers/ideapad_acpi/VPC*/conservation_mode";
static const char* KBD_BRIGHTNESS =
    "/sys/class/leds/platform::kbd_backlight/brightness";
static const char* KBD_MAX =
    "/sys/class/leds/platform::kbd_backlight/max_brightness";

// Dry mode (Y520_DRY=1) simulates these in memory too: a dry daemon must
// never write real hardware files, even when it runs as root.
static long s_dry_conservation = 0;
static long s_dry_kbd = 0;
constexpr long DRY_KBD_MAX = 2;

static std::string find_conservation_path() {
    glob_t g{};
    std::string ret;
    if (glob(CONSERVATION_GLOB, GLOB_NOSORT, nullptr, &g) == 0 && g.gl_pathc > 0)
        ret = g.gl_pathv[0];
    globfree(&g);
    return ret;
}

static bool read_int_file(const char* path, long& out) {
    FILE* f = fopen(path, "r");
    if (!f)
        return false;
    char buf[64]{};
    bool ok = fgets(buf, sizeof buf, f) != nullptr;
    fclose(f);
    if (!ok)
        return false;
    char* end = nullptr;
    long v = strtol(buf, &end, 10);
    if (end == buf)
        return false;
    out = v;
    return true;
}

static bool write_int_file(const char* path, long val) {
    FILE* f = fopen(path, "w");
    if (!f)
        return false;
    // sysfs reports a rejected value when the buffer is flushed, so the
    // result of fclose() matters as much as the one of fprintf().
    bool ok = fprintf(f, "%ld\n", val) > 0;
    ok = (fclose(f) == 0) && ok;
    return ok;
}

static std::string read_trim_file(const char* path) {
    FILE* f = fopen(path, "r");
    if (!f)
        return "";
    char buf[256]{};
    std::string s;
    if (fgets(buf, sizeof buf, f))
        s = buf;
    fclose(f);
    while (!s.empty() && (s.back() == '\n' || s.back() == '\r' || s.back() == ' '))
        s.pop_back();
    return s;
}

// ------------------------------------------------------------- hardware ----
// The EC protocol and register 0xBD are verified only on the Y520-15IKBN
// (DMI product name 80WK). On any other machine the daemon does not touch
// the EC at all: even a read sends a command to it.
static const char* SUPPORTED_VENDOR = "LENOVO";
static const char* SUPPORTED_PRODUCTS[] = {"80WK", nullptr};
static bool s_supported_hardware = false; // set once in main()

static bool detect_supported_hardware() {
    std::string vendor = read_trim_file("/sys/devices/virtual/dmi/id/sys_vendor");
    std::string product = read_trim_file("/sys/devices/virtual/dmi/id/product_name");
    if (vendor != SUPPORTED_VENDOR)
        return false;
    for (const char** p = SUPPORTED_PRODUCTS; *p; ++p)
        if (product == *p)
            return true;
    return false;
}

static bool ec_allowed() { return ec::is_dry() || s_supported_hardware; }

static void return_unsupported(GDBusMethodInvocation* inv) {
    g_dbus_method_invocation_return_error(
        inv, G_DBUS_ERROR, G_DBUS_ERROR_NOT_SUPPORTED,
        "Unsupported hardware: Extreme Cooling is only enabled on the "
        "Lenovo Y520-15IKBN (80WK)");
}

// ---------------------------------------------------------------- polkit ----
// Single action: one authentication (auth_admin_keep) covers cooling,
// battery and keyboard. The check is asynchronous: while one user has a
// password dialog open, the daemon keeps answering everybody else.
static const char* ACTION_MANAGE = "io.github.francesco_sartori.Legate520.manage";
// How long a password dialog may stay open before the request is denied.
constexpr int POLKIT_TIMEOUT_MS = 5 * 60 * 1000;

struct WriteRequest {
    GDBusMethodInvocation* inv; // owned reference
    std::string method;
    GVariant* params; // owned reference
    std::string sender;
};

static void free_request(WriteRequest* r) {
    g_object_unref(r->inv);
    g_variant_unref(r->params);
    delete r;
}

static void perform_write(WriteRequest* r); // D-Bus section

static void on_polkit_reply(GObject* source, GAsyncResult* res, gpointer data) {
    auto* r = static_cast<WriteRequest*>(data);
    GError* err = nullptr;
    GVariant* reply =
        g_dbus_connection_call_finish(G_DBUS_CONNECTION(source), res, &err);
    bool authorized = false;
    if (!reply) {
        g_log("y520d", G_LOG_LEVEL_WARNING,
              "polkit CheckAuthorization failed (%s): %s — %s", ACTION_MANAGE,
              err ? err->message : "?",
              ec::is_dry() ? "Y520_DRY=1, allowing for tests" : "denying");
        if (err)
            g_error_free(err);
        // Without polkit, allow only in dry mode, which never writes hardware.
        authorized = ec::is_dry();
    } else {
        gboolean ok = FALSE, challenge = FALSE;
        g_variant_get(reply, "((bb@a{ss}))", &ok, &challenge, nullptr);
        g_variant_unref(reply);
        authorized = ok == TRUE;
        if (!authorized)
            g_log("y520d", G_LOG_LEVEL_WARNING, "polkit denied %s for %s",
                  ACTION_MANAGE, r->sender.c_str());
    }
    if (authorized)
        perform_write(r);
    else
        g_dbus_method_invocation_return_error(r->inv, G_DBUS_ERROR,
                                              G_DBUS_ERROR_ACCESS_DENIED,
                                              "Not authorized by polkit");
    free_request(r);
}

// Checks the polkit action for `sender`, then runs perform_write().
static void authorize_then_write(GDBusConnection* conn, const char* sender,
                                 const char* method, GVariant* params,
                                 GDBusMethodInvocation* inv) {
    GVariantBuilder b;
    g_variant_builder_init(&b, G_VARIANT_TYPE("((sa{sv})sa{ss}us)"));
    g_variant_builder_open(&b, G_VARIANT_TYPE("(sa{sv})"));
    g_variant_builder_add(&b, "s", "system-bus-name");
    g_variant_builder_open(&b, G_VARIANT_TYPE("a{sv}"));
    g_variant_builder_add(&b, "{sv}", "name", g_variant_new_string(sender));
    g_variant_builder_close(&b);
    g_variant_builder_close(&b);
    g_variant_builder_add(&b, "s", ACTION_MANAGE);
    g_variant_builder_open(&b, G_VARIANT_TYPE("a{ss}"));
    g_variant_builder_close(&b);
    g_variant_builder_add(&b, "u", (guint32)1); // AllowUserInteraction
    g_variant_builder_add(&b, "s", "");

    auto* r = new WriteRequest{G_DBUS_METHOD_INVOCATION(g_object_ref(inv)), method,
                               g_variant_ref(params), sender ? sender : ""};
    g_dbus_connection_call(conn, "org.freedesktop.PolicyKit1",
                           "/org/freedesktop/PolicyKit1/Authority",
                           "org.freedesktop.PolicyKit1.Authority",
                           "CheckAuthorization", g_variant_builder_end(&b),
                           G_VARIANT_TYPE("((bba{ss}))"), G_DBUS_CALL_FLAGS_NONE,
                           POLKIT_TIMEOUT_MS, nullptr, on_polkit_reply, r);
}
// ---------------------------------------------------------------- D-Bus -----
// Current name, object path and interface.
static const char* BUS_NAME = "io.github.francesco_sartori.Legate520";
static const char* OBJECT_PATH = "/io/github/francesco_sartori/Legate520";
static const char* INTERFACE = "io.github.francesco_sartori.Legate520";
// Legacy name (Y520 Center 0.1.0): same API, exported for compatibility.
static const char* LEGACY_BUS_NAME = "org.lenovo.Y520";
static const char* LEGACY_OBJECT_PATH = "/org/lenovo/Y520";
static const char* LEGACY_INTERFACE = "org.lenovo.Y520";

// The interface name is filled in with g_strdup_printf().
static const char* INTROSPECTION_XML =
    "<node>"
    " <interface name='%s'>"
    "  <method name='SetExtremeCooling'>"
    "   <arg name='on' type='b' direction='in'/>"
    "  </method>"
    "  <method name='GetExtremeCooling'>"
    "   <arg name='active' type='b' direction='out'/>"
    "  </method>"
    "  <method name='ToggleExtremeCooling'>"
    "   <arg name='active' type='b' direction='out'/>"
    "  </method>"
    "  <method name='SetConservation'>"
    "   <arg name='on' type='b' direction='in'/>"
    "  </method>"
    "  <method name='GetConservation'>"
    "   <arg name='active' type='b' direction='out'/>"
    "  </method>"
    "  <method name='SetKbdBacklight'>"
    "   <arg name='level' type='u' direction='in'/>"
    "  </method>"
    "  <method name='GetKbdBacklight'>"
    "   <arg name='level' type='u' direction='out'/>"
    "  </method>"
    "  <method name='GetSystemInfo'>"
    "   <arg name='info' type='a{ss}' direction='out'/>"
    "  </method>"
    "  <signal name='ExtremeCoolingChanged'>"
    "   <arg name='active' type='b'/>"
    "  </signal>"
    " </interface>"
    "</node>";

static GDBusConnection* g_conn = nullptr;

static void emit_cooling_changed(bool active) {
    if (!g_conn)
        return;
    const char* targets[][2] = {{OBJECT_PATH, INTERFACE},
                                {LEGACY_OBJECT_PATH, LEGACY_INTERFACE}};
    for (const auto& t : targets) {
        GError* err = nullptr;
        g_dbus_connection_emit_signal(g_conn, nullptr, t[0], t[1],
                                      "ExtremeCoolingChanged",
                                      g_variant_new("(b)", (gboolean)active), &err);
        if (err) {
            g_log("y520d", G_LOG_LEVEL_WARNING, "could not emit signal on %s: %s",
                  t[0], err->message);
            g_error_free(err);
        }
    }
}

// ------------------------------------------------------- Extreme Cooling ----
// Minimum time between two real changes of Extreme Cooling. Rapid toggling
// wears the fans; requests for the state already set are always accepted.
constexpr gint64 COOLING_MIN_INTERVAL_US = 10 * G_USEC_PER_SEC;
static gint64 s_last_cooling_change = 0; // monotonic µs, 0 = never

// Sets Extreme Cooling to `target` (or the opposite of the current state when
// `toggle`). On success stores the verified state in `result` and returns
// true; otherwise answers `inv` with an error and returns false.
static bool change_cooling(GDBusMethodInvocation* inv, bool toggle, bool target,
                           const char* sender, bool& result) {
    if (!ec_allowed()) {
        return_unsupported(inv);
        return false;
    }
    bool current = false;
    if (!ec::is_active(current)) {
        g_dbus_method_invocation_return_error(inv, G_DBUS_ERROR, G_DBUS_ERROR_FAILED,
                                              "Could not read EC register 0xBD");
        return false;
    }
    bool want = toggle ? !current : target;
    if (want == current) { // already there: nothing to write
        result = current;
        return true;
    }
    gint64 now = g_get_monotonic_time();
    if (s_last_cooling_change != 0 &&
        now - s_last_cooling_change < COOLING_MIN_INTERVAL_US) {
        gint64 wait_s = (COOLING_MIN_INTERVAL_US - (now - s_last_cooling_change) +
                         G_USEC_PER_SEC - 1) / G_USEC_PER_SEC;
        g_dbus_method_invocation_return_error(
            inv, G_DBUS_ERROR, G_DBUS_ERROR_LIMITS_EXCEEDED,
            "Extreme Cooling was changed less than %d s ago; try again in %d s",
            (int)(COOLING_MIN_INTERVAL_US / G_USEC_PER_SEC), (int)wait_s);
        return false;
    }
    // Counted from the attempt, so failed writes cannot be hammered either.
    s_last_cooling_change = now;
    if (!(want ? ec::activate() : ec::deactivate())) {
        g_dbus_method_invocation_return_error(inv, G_DBUS_ERROR, G_DBUS_ERROR_FAILED,
                                              "Writing EC register 0xBD failed");
        return false;
    }
    bool verify = false; // verify by reading back after the write
    if (!ec::is_active(verify) || verify != want) {
        g_dbus_method_invocation_return_error(inv, G_DBUS_ERROR, G_DBUS_ERROR_FAILED,
                                              "Read-back verification failed");
        return false;
    }
    g_log("y520d", G_LOG_LEVEL_INFO, "ExtremeCooling -> %s (by %s)",
          verify ? "on" : "off", sender);
    emit_cooling_changed(verify);
    result = verify;
    return true;
}

// ------------------------------------------------------- battery, keyboard --
static bool conservation_get(long& out) {
    if (ec::is_dry()) {
        out = s_dry_conservation;
        return true;
    }
    std::string p = find_conservation_path();
    return !p.empty() && read_int_file(p.c_str(), out);
}

static bool kbd_get(long& level, long& max) {
    if (ec::is_dry()) {
        level = s_dry_kbd;
        max = DRY_KBD_MAX;
        return true;
    }
    return read_int_file(KBD_BRIGHTNESS, level) && read_int_file(KBD_MAX, max);
}

static bool kbd_level(long& level) {
    long max = 0;
    return kbd_get(level, max);
}

// The firmware applies sysfs writes asynchronously: on the 80WK the keyboard
// backlight reads back its old value for 15-30 ms after a successful write
// (measured 2026-11-28). Re-read for a while before declaring the write
// failed, without blocking the main loop.
constexpr guint VERIFY_INTERVAL_MS = 20;
constexpr int VERIFY_ATTEMPTS = 25; // ~500 ms

struct PendingVerify {
    GDBusMethodInvocation* inv; // owned reference
    bool (*get)(long&);
    long want;
    std::string log_message;
    int attempts_left;
};

// Returns true when the value matched (and answers the call).
static bool verify_once(PendingVerify* v) {
    long current = -1;
    if (v->get(current) && current == v->want) {
        g_log("y520d", G_LOG_LEVEL_INFO, "%s", v->log_message.c_str());
        g_dbus_method_invocation_return_value(v->inv, nullptr);
        return true;
    }
    if (--v->attempts_left > 0)
        return false;
    g_log("y520d", G_LOG_LEVEL_WARNING, "read-back failed: wanted %ld, read %ld",
          v->want, current);
    g_dbus_method_invocation_return_error(v->inv, G_DBUS_ERROR, G_DBUS_ERROR_FAILED,
                                          "Read-back verification failed");
    return true;
}

static void free_verify(gpointer data) {
    auto* v = static_cast<PendingVerify*>(data);
    g_object_unref(v->inv);
    delete v;
}

static gboolean on_verify_timeout(gpointer data) {
    return verify_once(static_cast<PendingVerify*>(data)) ? G_SOURCE_REMOVE
                                                          : G_SOURCE_CONTINUE;
}

// Answers `inv` once `get` reads `want`, or with an error after ~500 ms.
static void verify_then_reply(GDBusMethodInvocation* inv, bool (*get)(long&), long want,
                              std::string log_message) {
    auto* v = new PendingVerify{G_DBUS_METHOD_INVOCATION(g_object_ref(inv)), get, want,
                                std::move(log_message), VERIFY_ATTEMPTS};
    if (verify_once(v)) {
        free_verify(v);
        return;
    }
    g_timeout_add_full(G_PRIORITY_DEFAULT, VERIFY_INTERVAL_MS, on_verify_timeout, v,
                       free_verify);
}

static void set_conservation(GDBusMethodInvocation* inv, bool on, const char* sender) {
    long want = on ? 1 : 0;
    if (ec::is_dry()) {
        s_dry_conservation = want;
    } else {
        std::string p = find_conservation_path();
        if (p.empty()) {
            g_dbus_method_invocation_return_error(inv, G_DBUS_ERROR, G_DBUS_ERROR_FAILED,
                                                  "conservation_mode not found");
            return;
        }
        if (!write_int_file(p.c_str(), want)) {
            g_dbus_method_invocation_return_error(inv, G_DBUS_ERROR, G_DBUS_ERROR_FAILED,
                                                  "Could not write conservation_mode");
            return;
        }
    }
    char* msg = g_strdup_printf("Conservation -> %s (by %s)", on ? "on" : "off", sender);
    verify_then_reply(inv, conservation_get, want, msg);
    g_free(msg);
}

static void set_kbd_backlight(GDBusMethodInvocation* inv, guint32 level,
                              const char* sender) {
    long current = 0, maxv = 0;
    if (!kbd_get(current, maxv) || maxv < 0) {
        g_dbus_method_invocation_return_error(inv, G_DBUS_ERROR, G_DBUS_ERROR_FAILED,
                                              "kbd_backlight not found");
        return;
    }
    long want = (long)level > maxv ? maxv : (long)level;
    if (ec::is_dry()) {
        s_dry_kbd = want;
    } else if (!write_int_file(KBD_BRIGHTNESS, want)) {
        g_dbus_method_invocation_return_error(inv, G_DBUS_ERROR, G_DBUS_ERROR_FAILED,
                                              "Could not write kbd_backlight");
        return;
    }
    char* msg = g_strdup_printf("KbdBacklight -> %ld (by %s)", want, sender);
    verify_then_reply(inv, kbd_level, want, msg);
    g_free(msg);
}

// Runs an authorized write. Each branch answers r->inv exactly once.
static void perform_write(WriteRequest* r) {
    const char* sender = r->sender.c_str();
    if (r->method == "SetExtremeCooling") {
        gboolean on = FALSE;
        g_variant_get(r->params, "(b)", &on);
        bool result = false;
        if (change_cooling(r->inv, false, on, sender, result))
            g_dbus_method_invocation_return_value(r->inv, nullptr);
    } else if (r->method == "ToggleExtremeCooling") {
        bool result = false;
        if (change_cooling(r->inv, true, false, sender, result))
            g_dbus_method_invocation_return_value(
                r->inv, g_variant_new("(b)", (gboolean)result));
    } else if (r->method == "SetConservation") {
        gboolean on = FALSE;
        g_variant_get(r->params, "(b)", &on);
        set_conservation(r->inv, on, sender);
    } else if (r->method == "SetKbdBacklight") {
        guint32 level = 0;
        g_variant_get(r->params, "(u)", &level);
        set_kbd_backlight(r->inv, level, sender);
    } else {
        g_dbus_method_invocation_return_error(r->inv, G_DBUS_ERROR,
                                              G_DBUS_ERROR_UNKNOWN_METHOD,
                                              "Unknown method: %s", r->method.c_str());
    }
}

static bool is_write_method(const char* m) {
    return g_strcmp0(m, "SetExtremeCooling") == 0 ||
           g_strcmp0(m, "ToggleExtremeCooling") == 0 ||
           g_strcmp0(m, "SetConservation") == 0 ||
           g_strcmp0(m, "SetKbdBacklight") == 0;
}

static void on_method(GDBusConnection* conn, const char* sender,
                      const char* /*obj*/, const char* /*iface*/,
                      const char* method, GVariant* params,
                      GDBusMethodInvocation* inv, void* /*ud*/) {
    // Writes: GDBus has already checked the argument types against the
    // introspection data; polkit decides, then perform_write() runs.
    if (is_write_method(method)) {
        authorize_then_write(conn, sender, method, params, inv);
        return;
    }
    if (g_strcmp0(method, "GetExtremeCooling") == 0) {
        if (!ec_allowed()) {
            return_unsupported(inv);
            return;
        }
        bool active = false;
        if (!ec::is_active(active)) {
            g_dbus_method_invocation_return_error(inv, G_DBUS_ERROR,
                                                  G_DBUS_ERROR_FAILED,
                                                  "Could not read EC register 0xBD");
            return;
        }
        g_dbus_method_invocation_return_value(inv,
                                              g_variant_new("(b)", (gboolean)active));
        return;
    }
    if (g_strcmp0(method, "GetConservation") == 0) {
        long v = 0;
        if (!conservation_get(v)) {
            g_dbus_method_invocation_return_error(inv, G_DBUS_ERROR,
                                                  G_DBUS_ERROR_FAILED,
                                                  "Could not read conservation_mode");
            return;
        }
        g_dbus_method_invocation_return_value(
            inv, g_variant_new("(b)", (gboolean)(v != 0)));
        return;
    }
    if (g_strcmp0(method, "GetKbdBacklight") == 0) {
        long v = 0, maxv = 0;
        if (!kbd_get(v, maxv) || v < 0) {
            g_dbus_method_invocation_return_error(inv, G_DBUS_ERROR,
                                                  G_DBUS_ERROR_FAILED,
                                                  "Could not read kbd_backlight");
            return;
        }
        g_dbus_method_invocation_return_value(inv, g_variant_new("(u)", (guint32)v));
        return;
    }
    if (g_strcmp0(method, "GetSystemInfo") == 0) {
        GVariantBuilder b;
        g_variant_builder_init(&b, G_VARIANT_TYPE("a{ss}"));
        auto add = [&](const char* k, const std::string& v) {
            g_variant_builder_add(&b, "{ss}", k, v.c_str());
        };
        add("sys_vendor",
            read_trim_file("/sys/devices/virtual/dmi/id/sys_vendor"));
        add("product_name",
            read_trim_file("/sys/devices/virtual/dmi/id/product_name"));
        add("product_version",
            read_trim_file("/sys/devices/virtual/dmi/id/product_version"));
        add("bios_version",
            read_trim_file("/sys/devices/virtual/dmi/id/bios_version"));
        add("bios_date",
            read_trim_file("/sys/devices/virtual/dmi/id/bios_date"));
        {
            long v = -1;
            add("conservation_mode", conservation_get(v) ? std::to_string(v) : "unknown");
        }
        {
            long v = 0, m = 0;
            kbd_get(v, m);
            add("kbd_backlight", std::to_string(v));
            add("kbd_max", std::to_string(m));
        }
        GVariant* dict = g_variant_builder_end(&b);
        g_dbus_method_invocation_return_value(
            inv, g_variant_new_tuple(&dict, 1));
        return;
    }
    g_dbus_method_invocation_return_error(inv, G_DBUS_ERROR,
                                          G_DBUS_ERROR_UNKNOWN_METHOD,
                                          "Unknown method: %s", method);
}
static const GDBusInterfaceVTable kVtable = {on_method, nullptr, nullptr, {}};

// Exports the API at `path` with interface name `iface`.
static bool register_object(GDBusConnection* conn, const char* path,
                            const char* iface) {
    GError* err = nullptr;
    gchar* xml = g_strdup_printf(INTROSPECTION_XML, iface);
    GDBusNodeInfo* info = g_dbus_node_info_new_for_xml(xml, &err);
    g_free(xml);
    if (!info) {
        g_log("y520d", G_LOG_LEVEL_CRITICAL, "invalid introspection data: %s",
              err ? err->message : "?");
        if (err)
            g_error_free(err);
        return false;
    }
    guint id = g_dbus_connection_register_object(
        conn, path, info->interfaces[0], &kVtable, nullptr, nullptr, &err);
    g_dbus_node_info_unref(info);
    if (id == 0) {
        g_log("y520d", G_LOG_LEVEL_CRITICAL, "register_object %s failed: %s",
              path, err ? err->message : "?");
        if (err)
            g_error_free(err);
        return false;
    }
    g_log("y520d", G_LOG_LEVEL_INFO, "object %s registered", path);
    return true;
}

static void on_legacy_name_lost(GDBusConnection* /*conn*/, const char* name,
                                void* /*ud*/) {
    // Not fatal: only older clients use this name.
    g_log("y520d", G_LOG_LEVEL_WARNING,
          "could not own the legacy name %s; old clients will not find the daemon",
          name);
}

static void on_bus_acquired(GDBusConnection* conn, const char* /*name*/,
                            void* /*ud*/) {
    if (!register_object(conn, OBJECT_PATH, INTERFACE))
        return;
    register_object(conn, LEGACY_OBJECT_PATH, LEGACY_INTERFACE);
    g_conn = conn;
    g_bus_own_name_on_connection(conn, LEGACY_BUS_NAME,
                                 G_BUS_NAME_OWNER_FLAGS_NONE, nullptr,
                                 on_legacy_name_lost, nullptr, nullptr);
}

static void on_name_lost(GDBusConnection* conn, const char* name,
                         void* loop_ptr) {
    (void)conn;
    g_log("y520d", G_LOG_LEVEL_CRITICAL, "lost the name %s, exiting", name);
    g_main_loop_quit(static_cast<GMainLoop*>(loop_ptr));
}

int main() {
    g_log_set_handler("y520d", G_LOG_LEVEL_MASK,
                      [](const char* domain, GLogLevelFlags level,
                         const char* msg, void*) {
                          const char* tag = "INFO";
                          if (level & G_LOG_LEVEL_WARNING)
                              tag = "WARN";
                          else if (level & G_LOG_LEVEL_CRITICAL)
                              tag = "CRIT";
                          else if (level & G_LOG_LEVEL_DEBUG)
                              tag = "DEBUG";
                          g_printerr("[y520d][%s] %s\n", tag, msg ? msg : "");
                          (void)domain;
                      },
                      nullptr);

    s_supported_hardware = detect_supported_hardware();
    if (ec::is_dry()) {
        g_log("y520d", G_LOG_LEVEL_INFO,
              "Y520_DRY=1 mode (no real IO, battery and keyboard simulated)");
    } else if (!s_supported_hardware) {
        g_log("y520d", G_LOG_LEVEL_WARNING,
              "unsupported hardware (DMI %s %s): the EC will not be touched",
              read_trim_file("/sys/devices/virtual/dmi/id/sys_vendor").c_str(),
              read_trim_file("/sys/devices/virtual/dmi/id/product_name").c_str());
    } else if (!ec::io_init()) {
        g_log("y520d", G_LOG_LEVEL_WARNING,
              "ioperm(0x62/0x66) failed: root/CAP_SYS_RAWIO required");
    }

    GMainLoop* loop = g_main_loop_new(nullptr, FALSE);
    guint owner = g_bus_own_name(G_BUS_TYPE_SYSTEM, BUS_NAME,
                                 G_BUS_NAME_OWNER_FLAGS_NONE, on_bus_acquired,
                                 nullptr, on_name_lost, loop, nullptr);
    g_log("y520d", G_LOG_LEVEL_INFO, "daemon started, waiting for the system bus");
    g_main_loop_run(loop);
    g_bus_unown_name(owner);
    g_main_loop_unref(loop);
    return 0;
}
