# Legate 520 — top-level build file.
# SPDX-License-Identifier: GPL-3.0-or-later

project('y520-center', 'cpp',
  version : '0.2.0',
  license : 'GPL-3.0-or-later',
  meson_version : '>= 0.62',
  default_options : ['cpp_std=c++17', 'warning_level=2'],
)

app_id = 'io.github.francesco_sartori.Legate520'
gettext_package = meson.project_name()

i18n  = import('i18n')
gnome = import('gnome')

# Native GNOME dependencies. Minimum versions match Ubuntu 24.04 LTS (CI).
gtk4     = dependency('gtk4', version : '>= 4.14', required : true)
adwaita  = dependency('libadwaita-1', version : '>= 1.5', required : true)
gio      = dependency('gio-2.0', required : true)
gio_unix = dependency('gio-unix-2.0', required : true)

# System install directories (with a fallback when there is no .pc file).
# Note: on Ubuntu libdir is multiarch (…/x86_64-linux-gnu) and systemd/udev
# do NOT read from there; the fallback uses prefix/lib/… (/usr/lib/…).
systemd_dep = dependency('systemd', required : false)
if systemd_dep.found()
  systemunitdir = systemd_dep.get_variable(pkgconfig : 'systemdsystemunitdir')
else
  systemunitdir = get_option('prefix') / 'lib' / 'systemd' / 'system'
endif

udev_dep = dependency('udev', required : false)
if udev_dep.found()
  udevdir = udev_dep.get_variable(pkgconfig : 'udevdir')
else
  udevdir = get_option('prefix') / 'lib' / 'udev'
endif
udevrulesdir = udevdir / 'rules.d'

# Modules: A-ec-core (ec + cli + tests), B-daemon, C-gui, translations.
subdir('src/ec')
subdir('src/cli')
subdir('src/daemon')
subdir('src/gui')
subdir('po')
subdir('tests')

# --- data: polkit / D-Bus / systemd / udev / desktop / metainfo ---

install_data('data/io.github.francesco_sartori.Legate520.policy',
  install_dir : get_option('datadir') / 'polkit-1' / 'actions',
)

install_data('data/io.github.francesco_sartori.Legate520.conf',
  install_dir : get_option('datadir') / 'dbus-1' / 'system.d',
)

install_data('data/y520d.service',
  install_dir : systemunitdir,
)

install_data('data/10-y520-kbd.rules',
  install_dir : udevrulesdir,
)

desktop_file = i18n.merge_file(
  input : 'data/' + app_id + '.desktop.in',
  output : app_id + '.desktop',
  type : 'desktop',
  po_dir : 'po',
  install : true,
  install_dir : get_option('datadir') / 'applications',
)

metainfo_file = i18n.merge_file(
  input : 'data/' + app_id + '.metainfo.xml.in',
  output : app_id + '.metainfo.xml',
  po_dir : 'po',
  install : true,
  install_dir : get_option('datadir') / 'metainfo',
)

# Session D-Bus activation for the GUI: the desktop file has
# DBusActivatable=true, so GNOME starts the app through this file.
gui_service_conf = configuration_data()
gui_service_conf.set('bindir', get_option('prefix') / get_option('bindir'))
configure_file(
  input : 'data/' + app_id + '.service.in',
  output : app_id + '.service',
  configuration : gui_service_conf,
  install_dir : get_option('datadir') / 'dbus-1' / 'services',
)

# Top bar icons (normal / Extreme Cooling on), see tools/generate-artwork.py.
install_data('data/icons/' + app_id + '-symbolic.svg',
  'data/icons/' + app_id + '-cooling-symbolic.svg',
  install_dir : get_option('datadir') / 'icons' / 'hicolor' / 'symbolic' / 'apps',
)

# Settings (background mode). Also compiled into the build directory, so the
# uninstalled app finds them with GSETTINGS_SCHEMA_DIR=build.
install_data('data/' + app_id + '.gschema.xml',
  install_dir : get_option('datadir') / 'glib-2.0' / 'schemas',
)
custom_target('gschemas.compiled',
  input : 'data/' + app_id + '.gschema.xml',
  output : 'gschemas.compiled',
  command : [find_program('glib-compile-schemas'), '--strict',
             '--targetdir=@OUTDIR@', '@CURRENT_SOURCE_DIR@/data'],
  build_by_default : true,
)
gnome.post_install(glib_compile_schemas : true, gtk_update_icon_cache : true)

install_data('data/icons/' + app_id + '.svg',
  install_dir : get_option('datadir') / 'icons' / 'hicolor' / 'scalable' / 'apps',
)

# Validate the desktop entry and metainfo when the tools are available.
desktop_file_validate = find_program('desktop-file-validate', required : false)
if desktop_file_validate.found()
  test('validate desktop file', desktop_file_validate, args : [desktop_file])
endif

appstreamcli = find_program('appstreamcli', required : false)
if appstreamcli.found()
  test('validate metainfo', appstreamcli,
    args : ['validate', '--no-net', '--explain', metainfo_file])
endif
