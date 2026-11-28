# Building from source

```sh
sudo apt install -y meson ninja-build g++ pkg-config \
  libgtk-4-dev libadwaita-1-dev libglib2.0-dev gettext
meson setup build --prefix=/usr
ninja -C build
meson test -C build
```

`meson test` also validates the desktop file and the metainfo when
`desktop-file-validate` and `appstreamcli` are installed
(`desktop-file-utils` and `appstream` packages).

## Tests without hardware (CI)

```sh
Y520_DRY=1 ./build/tests/test_ec_dry
```

`Y520_DRY=1` simulates the EC in memory (no `ioperm`, no root) and relaxes
polkit in the daemon. The CLI accepts `Y520_CONSERVATION_PATH` and
`Y520_KBD_PATH` to redirect sysfs in tests.

## Translations

English is the source language. To add a language, list its code in
`po/LINGUAS`, then generate the template and start the translation:

```sh
ninja -C build y520-center-pot
msginit -i po/y520-center.pot -o po/<code>.po -l <code>
```

## Packaging a .deb

```sh
./packaging/mkdeb.sh [version]   # output in packaging/out/
```

Releases are built automatically when a `v*` tag is pushed
(`.github/workflows/release.yml`).
