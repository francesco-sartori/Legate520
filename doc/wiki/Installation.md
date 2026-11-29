# Installation

## Option A — Launchpad PPA (recommended on Ubuntu)

```sh
sudo add-apt-repository ppa:francesco-sartori/legate520
sudo apt install legate520
```

The daemon is enabled and started by the package. Updates arrive with the
other system updates. Packages are built for Ubuntu 24.04 LTS, 26.04 LTS
and 26.10, and work on Ubuntu-based distributions of the same base (Linux
Mint, Pop!_OS, Zorin OS…). If the old `y520-center` package is installed,
`legate520` replaces it.

## Option B — .deb from GitHub Releases

For Debian-based systems that can't use the PPA (it doesn't update by
itself). Download the `.deb` from the [Releases](https://github.com/francesco-sartori/Legate520/releases):

```sh
sudo apt install ./legate520_<version>_amd64.deb
sudo systemctl enable --now y520d
```

The package enables and starts the daemon (and restarts it on upgrade) by itself.
If the old `y520-center` package is installed, `apt` removes it and
`legate520` takes over (use `apt install ./…`, not `dpkg -i`, so this
happens automatically).

## Option C — from source (Ubuntu 26.04)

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
