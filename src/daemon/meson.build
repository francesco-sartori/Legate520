# Module B-daemon: y520d (system D-Bus service io.github.francesco_sartori.Legate520, gio).
# No dependency on src/ec: the minimal EC logic is duplicated in y520d.cpp.
# SPDX-License-Identifier: GPL-3.0-or-later

y520d = executable('y520d',
  files('y520d.cpp'),
  dependencies : [gio, gio_unix],
  install : true,
)
