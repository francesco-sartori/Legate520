# Extreme Cooling

A special fan mode of the Legion Y520 that runs the fans at full speed,
ported from the protocol of [ExtremeCooling4Linux](https://github.com/kkYrusobad/ExtremeCoolingy520):

- EC through IO ports `0x66/0x62`, commands `0x80/0x81`.
- Register `0xBD`: `0x40` = on, `0x00` = off.
- Requires root / `CAP_SYS_RAWIO` (`ioperm`); in the app only the `y520d`
  daemon touches it, never the GUI.
- The daemon touches the EC only when DMI reports `LENOVO` / `80WK`
  (Y520-15IKBN). On any other machine the cooling calls return
  `NotSupported` and the app says the laptop is not supported.
- The daemon allows at most one real change every 10 seconds; faster
  requests get `LimitsExceeded` ("Changed too recently" in the app).
  Asking for the state that is already set is always accepted and writes
  nothing.

## CLI

```sh
sudo y520-cli check    # supported machine? (LENOVO + chassis + valid 0xBD)
sudo y520-cli enable | disable | toggle | status
```

## Warning

No warranty. Use it only for short periods: at full speed the fans wear
out sooner. Do not use it on machines without Lenovo support for this mode.
