# Module A-ec-core: dry-run test without hardware or root (Y520_DRY=1).
# SPDX-License-Identifier: GPL-3.0-or-later

test_ec_dry = executable('test_ec_dry',
  y520_ec_sources + files('test_ec_dry.cpp'),
  include_directories : y520_ec_inc,
  install : false,
)

# The test itself calls setenv("Y520_DRY","1"), but the environment is also
# set here so `meson test` stays dry even if the test changes.
test('ec dry (Y520_DRY=1)', test_ec_dry, env : ['Y520_DRY=1'])
