# Troubleshooting

## The app says "System service is not running"

```sh
systemctl status y520d --no-pager
sudo systemctl enable --now y520d
busctl --system list | grep -i legate520   # io.github.francesco_sartori.Legate520 must be listed
```

The banner disappears by itself as soon as the service starts; there is no
need to restart the app.

If you installed with the `/usr/local` prefix, reinstall with `--prefix=/usr`
(D-Bus, polkit and systemd do not read `/usr/local`).

## "Not authorized to change this setting"

The password dialog was canceled or the password was refused. Try the change
again; after one successful authentication, polkit remembers it for the
session (`auth_admin_keep`).

## A change fails with "Details"

Click **Details** in the notification to see the daemon's message, and check
the daemon log (below).

## It asks for the password twice / two dialogs

This was a bug that has been fixed (the refresh reverted the switch and
triggered the change again). Update to the latest version.

## `Unit y520d.service does not exist`

The unit was installed into the multiarch directory
(`…/x86_64-linux-gnu/systemd`). Current versions install into
`/usr/lib/systemd/system`. Reinstall, then:

```sh
sudo systemctl daemon-reload
```

## The app can't set the keyboard to High

Expected on this machine: the kernel only exposes on/off (see
[[Keyboard]]). Turning the backlight on from the app gives Low; use Fn+Space
for High.

## Daemon logs

```sh
journalctl -u y520d --no-pager -n 20
```
