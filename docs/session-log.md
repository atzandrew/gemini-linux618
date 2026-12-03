# Session log

## 2026-12-03 — day 0: survey

- Decision: fresh 6.18 port instead of forward-porting the 6.6 tree
  (reasons in `AGENTS.md`).
- Repo scaffolded from the astro-linux618 layout; base pinned to v6.18.58.
- Stock source `gemian/gemini-linux-kernel-3.18` partial-cloned to
  `~/Build/ref/gemini-linux-kernel-3.18` (`8cfe659`); board =
  `aeon6797_6m_n`.
- Mainline vs stock `mt6797.dtsi`: 25 of mainline's 26 addressed nodes
  match stock addresses; stock has 220 (`docs/hardware-map.md`).
- 6.6 delta inventoried (`docs/old-port-inventory.md`).
- Nothing read from or written to the device.

## 2026-12-03 — stock 3.18 capture

- Flashed Planet's stock Debian TP3 (boot + userdata from the 2019
  debian.zip, checksums OK); the 6.6 setup on the device was not kept.
- `bin/stock-capture.sh` run once (read-only, 24 s). Results in
  `docs/p0-findings.md`: GPU is Mali-T880 MP4 r1p0 with a 7-step OPP
  table, framebuffer geometry, power-key reset armed (0x02b6 = 0x1201),
  eMMC HS400, full MT6351 register dump.

## 2026-12-03 — build scripts

- `bin/mkbootimg.py`: header v0 packer, DTB appended to Image.gz (LK scans
  the end of the kernel payload). Rebuilds stock `debian_boot.img` and the
  6.6 port's `boot-cpuidle1-20261012.img` byte for byte from their parts.
- `bin/build-kernel.sh` from astro-linux618 (DTB
  `mediatek/mt6797-planet-gemini.dtb`, fragment `gemini.config`).
- `bin/build-boot-img.sh`: refuses a DTB/config with an enabled pwrap,
  MT6351 or PMIC-keys node, an A72 CPU node, panel/bias/DSI nodes or
  drivers, or `CONFIG_SUSPEND=y`. Cmdline keeps stock's `bootopt=`.
- Not built yet: DTS, config fragment and initramfs come next.
