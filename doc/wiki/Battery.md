# Battery

Conservation mode stops charging at about 60% and extends the battery's
lifespan when the laptop stays plugged in.

- sysfs: `/sys/bus/platform/drivers/ideapad_acpi/VPC*/conservation_mode`
  (`1` = on, `0` = off).
- In the app: **Battery** tab → **Battery Conservation**.
- CLI:

```sh
y520-cli conservation status
sudo y520-cli conservation on|off
```
