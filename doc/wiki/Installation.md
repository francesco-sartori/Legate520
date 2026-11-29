# Installation

## Option A — .deb (recommended)

Download the `.deb` from the [Releases](https://github.com/francesco-sartori/Legate520/releases):

```sh
sudo apt install ./legate520_<version>_amd64.deb
sudo systemctl enable --now y520d
```

The package enables and starts the daemon (and restarts it on upgrade) by itself.
If the old `y520-center` package is installed, `apt` removes it and
`legate520` takes over (use `apt install ./…`, not `dpkg -i`, so this
happens automatically).

## Option B — from source (Ubuntu 26.04)

```sh
sudo apt install -y meson ninja-build g++ pkg-config \
  libgtk-4-dev libadwaita-1-dev libglib2.0-dev gettext lm-sensors
git clone https://github.com/francesco-sartori/Legate520.git
cd Legate520
meson setup build --prefix=/usr
ninja -C build
sudo meson install -C build
sudo systemctl daemon-reload
sudo systemctl enable --now y520d
```

> `--prefix=/usr` is required: D-Bus, polkit and systemd do not read paths
> under `/usr/local`, so the daemon would not register.

## Check

```sh
systemctl status y520d --no-pager
sudo y520-cli check      # ioperm OK + 0xBD read on a real 80WK
legate520
```
