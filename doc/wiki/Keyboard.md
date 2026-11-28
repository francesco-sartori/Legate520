# Keyboard

The Y520's white backlight, with the three firmware levels (the same as
Fn+Space): Off / Low / High.

## Technical details

- sysfs: `/sys/class/leds/platform::kbd_backlight/brightness`.
- This Y520 exposes `max_brightness=1` through sysfs, so the kernel clamps
  level 2 to 1 when writing: **Low and High look the same when set from
  software**. Only Fn+Space sets the real High level, in firmware.
- The app offers all three levels, like the physical keyboard, and explains
  this in the description of the **Keyboard** tab.

## CLI

```sh
y520-cli kbd status
sudo y520-cli kbd 0|1|2
```
