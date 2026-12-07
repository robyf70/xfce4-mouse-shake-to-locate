# xfce4-mouse-shake-to-locate

Shake the mouse to make the pointer big for a moment, like macOS. For Xfce (or any X11 desktop with a compositor).

```sh
sudo dnf install gtk3-devel libXfixes-devel   # Debian/Ubuntu: libgtk-3-dev libxfixes-dev
make && make test
make install      # ~/.local/bin + autostart at login
```

Options (put them in the `Exec=` line of `~/.config/autostart/shake-to-locate.desktop`):

- `--sensitivity N` (0.1-10, default 1): higher triggers with a smaller shake; raise it on large/4K screens.
- `--size N` (1.5-20, default 7): pointer magnification while shaking.

## License

MIT, see [LICENSE](LICENSE).
