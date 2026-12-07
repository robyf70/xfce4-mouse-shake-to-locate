# xfce4-mouse-shake-to-locate

Shake the mouse to make the pointer big for a moment, like macOS. For Xfce (or any X11 desktop with a compositor).

```sh
sudo dnf install gtk3-devel libXfixes-devel   # Debian/Ubuntu: libgtk-3-dev libxfixes-dev
make && make test
make install      # ~/.local/bin + autostart at login
```

Sensitivity: the `#define`s at the top of `shake-to-locate.c`.
