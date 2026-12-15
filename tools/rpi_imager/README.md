# Raspberry Pi Imager (local AppImage)

Not stored in git. Download **≥ 2.0** from https://www.raspberrypi.com/software/ (Linux x86_64 AppImage).

```sh
# e.g. copy from Desktop after download
cp ~/Desktop/imager_2.0.12_amd64.AppImage tools/rpi_imager/
chmod +x tools/rpi_imager/imager_*.AppImage
./build.sh imager
```

`./build.sh imager` also finds `~/Desktop/imager_*.AppImage` if nothing is under this directory.

Do **not** use Ubuntu apt `rpi-imager` 1.7 for current Pi OS user/SSH setup.

After imaging: SSH key, static IPs, smoke, and watcher — **[Bench LAN](../../docs/guides/bench_lan.md)** (not duplicated here).
