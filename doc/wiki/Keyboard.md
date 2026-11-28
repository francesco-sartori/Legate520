# Keyboard

The Y520's white backlight: a switch turns it on or off and follows
Fn+Space. The keyboard itself has three levels (Off / Low / High); use
Fn+Space to choose Low or High.

## Technical details

- sysfs: `/sys/class/leds/platform::kbd_backlight/brightness`.
- This Y520 exposes `max_brightness=1` through sysfs: Off reads 0, **Low and
  High both read 1** (measured with Fn+Space; UPower and the ideapad debugfs
  `HALS` word show the same on/off bit). Writing 2 is clamped to 1, so
  software can only set Low; only Fn+Space sets High, in firmware.
- The firmware applies a write 15-30 ms later; the daemon re-reads for up to
  500 ms before it reports a failed write.
- So the app shows an on/off switch instead of a level menu, and refreshes it
  every 2 s to follow Fn+Space.

## CLI

```sh
y520-cli kbd status
sudo y520-cli kbd 0|1|2
```
