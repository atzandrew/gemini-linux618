# P0 findings — stock 3.18 capture (2026-12-03)

Captured with `bin/stock-capture.sh` on Planet's stock Debian TP3
(3.18.41+), read-only, about 24 s. Raw data stays off git (device
serials); values below are copied from it.

## Boot handover (LK → kernel)

- Cmdline from LK includes `bootopt=64S3,32N2,64N2`, `maxcpus=5`,
  `console=ttyMT0,921600n1`, `printk.disable_uart=1`, `boot_reason=0`.
- LK patches `/memory` (`reg = 0x40000000 + 0x1e605000` on stock, plus
  `orig_dram_info`, `mblock_info`) and fills `/reserved-memory` with
  `mblock-*` entries (framebuffer, CCCI, log-store, SCP).
- Reserved regions that a 6.18 DT must keep (stock live DT):
  `0x44400000` ram_console 64 KiB, `0x44410000` pstore 0xe0000,
  `0x444f0000` minirdump 64 KiB, `0x44600000` ATF 64 KiB,
  `0x44610000` ATF ramdump 0x30000, `0x44640000` cache dump 0x30000,
  `0x44800000` preloader 1 MiB, `0x46000000` LK 4 MiB,
  `0x7ff80000` log store 512 KiB. (The 6.6 port DT carries the same set.)

## Framebuffer (for simpledrm)

- fb0 `mtkfb`: 1080×2160 visible, **stride 4352 (1088 px)**, 32 bpp,
  virtual 1088×4320 (two pages).
- LK reserves `mblock-3-framebuffer` 0x7dfb0000 size 0x1f90000 on stock;
  the 6.6 port measured the same base (gemini-nixos `docs/display.md`).
  The stock `atag,videolfb-fb_base_l` reads 0x5e605000; which address LK
  actually scans out under our DT is to be read from the atag at first
  boot before simpledrm is pointed at it.
- LCM (from atag,videolfb): `aeon_ssd2092_fhd_dsi_solomon`; fps field
  0x1770 (60.00).

## GPU

- **Mali-T880 MP4 r1p0** (`gpuinfo`: `Mali-T88x MP4 r1p0 0x0880`); the
  stock DT compatible says t860, the hardware is T880. Panfrost supports
  T880.
- Stock OPP table (`/proc/gpufreq/gpufreq_opp_dump`, kHz / 10 µV):
  900000/103750, 780000/100000, 610000/94375, 520000/91250,
  442500/88750, 365000/86250, 238000/81875.
- 13 clocks on the stock node (mfg-main, mfg52m-vcg, mtcmos-mfg-async,
  mtcmos-mfg, mtcmos-mfg-core0..3, mux-mfg52m, mux-univpll2-d8,
  infra-dvfs-gpu, infra-gpupm, infra-ap-dma).

## Power-key reset (escape 1)

- MT6351 `TOP_RST_MISC` (0x02b6, `upmu_hw.h`) = **0x1201** on stock:
  bit 9 `RG_PWRKEY_RST_EN` = 1, bit 8 `RG_HOMEKEY_RST_EN` = 0,
  bit 10 `RG_PWRRST_TMR_DIS` = 0, bits 13:12 `RG_PWRKEY_RST_TD` = 1.
  Long-press reset is armed by the boot chain. Mainline
  `mtk-pmic-keys` has no MT6351 support, so a 6.18 kernel without our own
  keys driver leaves it as found; still to be **seen to fire** on the
  first 6.18 image.
- Full MT6351 dump 0x0000–0x0ffe (2048 registers) kept with the capture
  for the regulator audit.

## Watchdog (escape 2)

- `/proc/wdk` on stock: mode 0, interval 20 s, timeout 30 s; the stock
  kernel runs a kick thread. Whether LK leaves the RGU armed at handover
  is still open.

## Storage

- eMMC runs **HS400** at 200 MHz, 1.8 V signalling, 8-bit on stock.
