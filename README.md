# ddcutil-brightness

A lightweight Linux system-tray application that detects external monitors and
controls their brightness over DDC/CI using [ddcutil](https://www.ddcutil.com/).

Scrolling on the tray icon changes the brightness of all detected external
monitors; the menu exposes a per-monitor slider, a refresh action, and quit.

## Features

- Detects all DDC/CI-capable external monitors (`ddcutil detect`)
- Change brightness by scrolling up/down on the tray icon
- Per-monitor brightness sliders in the tray menu
- Icon reflects the current brightness level
- Single binary, minimal dependencies (GTK 3 + Ayatana AppIndicator)

## Dependencies

- `ddcutil` (on the `PATH`)
- GTK 3 development files
- libayatana-appindicator development files
- A desktop environment with StatusNotifier/AppIndicator support
  (KDE Plasma, XFCE, Cinnamon, MATE, or GNOME with the AppIndicator extension)

Debian/Ubuntu:

```bash
sudo apt install build-essential libgtk-3-dev libayatana-appindicator3-dev ddcutil
```

Fedora:

```bash
sudo dnf install gcc-c++ gtk3-devel libayatana-appindicator-gtk3-devel ddcutil
```

## Build and install

```bash
make
sudo make install
```

## i2c permissions

`ddcutil` needs access to `/dev/i2c-*` without root:

```bash
sudo groupadd --system i2c 2>/dev/null || true
sudo usermod -aG i2c $USER
sudo tee /etc/udev/rules.d/60-ddcutil-i2c.rules >/dev/null <<'EOF'
KERNEL=="i2c-[0-9]*", GROUP="i2c", MODE="0664"
EOF
sudo udevadm control --reload-rules && sudo udevadm trigger
```

Log out and back in, then verify with `ddcutil detect`.

## Autostart

```bash
mkdir -p ~/.config/autostart
cp ddc-brightness-tray.desktop ~/.config/autostart/
```

## Notes

- Scroll events are debounced (150 ms) so fast scrolling results in one
  `ddcutil setvcp` call per gesture instead of one per tick.
- Each detected monitor is addressed by its i2c bus, so brightness is set
  independently per display.
- If detection hangs on some laptops, try adding `--sleep-multiplier 0.1`
  to the ddcutil calls in `src/main.cpp`.
