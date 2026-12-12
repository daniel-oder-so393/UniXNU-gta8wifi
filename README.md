# UniXNU for the Samsung Galaxy Tab A8 (SM-X200, gta8wifi)

Unisoc T618 (UMS512), Mali-G52, 1200x1920 panel.

**Status: not booting yet.** In the first test (2026-12-12) Samsung's bootloader loaded the image and jumped to it,
but nothing appeared on the screen. Later tests (same day) stopped at the first stage colours: the boot shim had an unresolved
address and crashed before the UEFI. With that fixed, the UEFI ran on the tablet: all drivers
loaded, then the boot manager crashed (an uninitialised pointer in RamManagerDxe freed the system table; fixed, not re-tested on the tablet yet). The UEFI stage is adapted and built in CI; the kernel stage,
storage, touch, GPU and Wi-Fi still hold the base board's values.

## Where this comes from

This is a port of [woshimaniubi8/unixnu-eebbk-a2_x2-ums512](https://github.com/woshimaniubi8/unixnu-eebbk-a2_x2-ums512)
(EEBBK A2/X2, the same chip), at commit `893664e`. All its commits and authors are kept, but the history was
rewritten to drop seven files that cannot be redistributed here and to blank that tablet's MAC addresses, so
commit hashes differ from upstream:

- `seed-m220/payload.img` (contains an Apple kernel)
- `drivers/SprdPlatform/firmware/wcnmodem-1h190-sc2355.bin` and `wifi-conf-1h190.bin` (vendor firmware and
  another tablet's Wi-Fi calibration)
- `drivers/SprdPlatform/SprdWcnCalibrationData.h` and `SprdWcnBluetoothData.h` (generated from vendor
  calibration)
- `patches/xnu/bbk-a2-splashboard-prewarm.patch` (contains a modified Apple `launchd.plist`)
- `drivers/A2GopDisplay/OriginalSurfacePlaneABI.json` (contains Apple machine code)

`macos.yml`, the display driver and the Wi-Fi/Bluetooth part of `SprdPlatform` need those files, so the kernel workflow does not build here
until the Tab A8 gets its own. It also uses [UniXNU](https://github.com/UniXNU/UniXNU), Microsoft's Mu EDK2 and
Project Silicium. License: see [LICENSE](LICENSE).

## What differs from the base

- Memory map and reserved ranges from Samsung's X200XXS6DYG6 firmware: the modem, secure world and display
  areas are larger. DRAM above 4 GiB is not used until the tablet's RAM size has been read.
- The panel log reads the display controller to find the framebuffer address and pixel size.
- Ramdisks outside the mapped window are ignored.

## Build and debug

`build.yml` builds `boot.img` (UEFI only, no Apple or Samsung files) on every push to `main`.

Boot logs go to the panel, UART1 and ramoops. There is no USB log yet; it comes with the kernel.

Samsung's bootloader expects its own device tree table and ramdisk, so for a test on the tablet put the built
kernel field into your own stock recovery image (never publish the result):

```
python tools/make-recovery-test.py stock/recovery.img dist/boot.img recovery-test.img
```

```
python scripts/tests/test-memory-map.py
cargo run --manifest-path tools/x200/Cargo.toml -- boot-log --uefi
```

`x200` calls `op10tool` and `oneios-tool`, which do not build on Windows; use macOS, Linux or WSL for those
commands. `boot-log --uefi` and `log --follow` need neither.
