# Module C-gui: legate520 (formerly y520-center) (GTK4 + libadwaita + gio).
# Talks to the daemon over D-Bus; reads sysfs directly for information.
# SPDX-License-Identifier: GPL-3.0-or-later

gui_conf = configuration_data()
gui_conf.set_quoted('APP_ID', app_id)
gui_conf.set_quoted('APP_VERSION', meson.project_version())
gui_conf.set_quoted('GETTEXT_PACKAGE', gettext_package)
gui_conf.set_quoted('LOCALEDIR', get_option('prefix') / get_option('localedir'))
gui_config_h = configure_file(output : 'config.h', configuration : gui_conf)

gui_resources = gnome.compile_resources('y520-center-resources',
  'y520-center.gresource.xml',
  c_name : 'y520_center',
)

# Cap the API at the minimum supported versions (Ubuntu 24.04: GLib 2.80,
# GTK 4.14, libadwaita 1.5) so newer symbols fail at compile time.
gui_version_args = [
  '-DGLIB_VERSION_MIN_REQUIRED=GLIB_VERSION_2_80',
  '-DGLIB_VERSION_MAX_ALLOWED=GLIB_VERSION_2_80',
  '-DGDK_VERSION_MIN_REQUIRED=GDK_VERSION_4_14',
  '-DGDK_VERSION_MAX_ALLOWED=GDK_VERSION_4_14',
  '-DADW_VERSION_MIN_REQUIRED=ADW_VERSION_1_5',
  '-DADW_VERSION_MAX_ALLOWED=ADW_VERSION_1_5',
]

legate520_gui = executable('legate520',
  files(
    'main.cpp',
    'window.cpp',
    'daemon-client.cpp',
    'sysfs.cpp',
    'page-cooling.cpp',
    'page-battery.cpp',
    'page-keyboard.cpp',
    'page-system.cpp',
    'tray.cpp',
    'background.cpp',
  ),
  gui_resources,
  gui_config_h,
  cpp_args : gui_version_args,
  dependencies : [gtk4, adwaita, gio, gio_unix],
  install : true,
)

# Compatibility alias: the GUI binary was called y520-center before 0.1.0.
install_symlink('y520-center',
  pointing_to : 'legate520',
  install_dir : get_option('bindir'),
)
