# CONSYS on the Gemini (MT6797): Wi-Fi, Bluetooth, GPS, FM

The MT6797 has one connectivity subsystem (CONSYS, chip id 0x0279, MT6631
RF) behind one WMT core: Wi-Fi, Bluetooth, GPS and FM share its power-on,
firmware patches and the BTIF/STP transport. This file records how stock
powers it, how this port does, and what is still open, so that sleep work
can start from a complete picture.

Stock source: `gemian/gemini-linux-kernel-3.18` (`8cfe659`),
`drivers/misc/mediatek/connectivity/` (below: `common/`, `wlan/gen3/`).

## Driver stack in this port

- Vendor 4.4-era tree from cosmo-linux618 (6.18 port, already knows chip
  0x0279), under `kernel/delta/drivers/misc/mediatek-connectivity/`.
- MT6797 platform file `common/common_main/platform/mt6797.c`, ported from
  stock 3.18 `common_main/mt6797/mtk_wcn_consys_hw.c` with receipts inline.
- Modules: `btif`, `wmt_drv`, `wmt_chrdev_wifi`, `wlan_drv_gen3`,
  `hci_stp` (BlueZ HCI over STP). No OF aliases: nothing loads at boot by
  itself; gemini-debian `gemini618-wifi` / `gemini618-bt` load them.
- Build differences against the Cosmo tree, all stock-sourced:
  - ROMv3 patches (`ROMv3_patch_1_{0,1}_hdr.bin`, the unit's
    `/vendor/firmware`).
  - wlan gen3 with `-DMT6797` and the PDMA HIF (`ahb_pdma.o`), as the
    stock 4.4 Makefile does for `CONFIG_ARCH_MT6797`.
  - `CFG_SUPPORT_PCC` off for MT6797: stock's NVRAM struct is 512 bytes
    (`wlan/gen3/include/CFG_Wifi_File.h:303`) and
    `CMD_ID_SET_NVRAM_SETTINGS` sends those 512 bytes
    (`wlan/gen3/common/wlan_lib.c:4242`); the Cosmo layout is 1024.
  - RTC 32k requests go to a no-op shim (no MT6351 RTC driver yet).
  - `osal_wake_lock_count()`: NULL-safe; without `CONFIG_PM_SLEEP`
    `wakeup_source_register()` returns NULL and the first Wi-Fi power-on
    oopsed in `stp_psm_enable()`.

## Power-on (measured 2026-12-03, c1)

`echo 1 > /dev/wmtWifi` -> WMT func-on -> `mtk_wcn_consys_hw_pwr_on()`:

- VCN18 on, VCN28 on with ON_CTRL (PMIC 0x0a0c bit 3), VCN33_WIFI on.
  VOSEL left as the boot chain set it, which matches stock:
  0x0b18 = 0x0600 (VCN18), 0x0acc = 0x0800 (VCN28), 0x0ada = 0x0001
  (VCN33). PMIC 0x0a0c with Wi-Fi on = 0xda6a, the same value as stock
  with Wi-Fi on (stock capture `cap-20261203/mt6351-regs.txt`).
- CONSYS reset asserted (TOPRGU SWSYSRST 0x10007018 = 0x11000), MTCMOS on,
  chip id read 0x0279 after 8 polls, reset released (0x10000).
- ROMv3 patches downloaded, Wi-Fi RAM code started (FW ver 0x4.4.462d).

Power-off (`echo 0 > /dev/wmtWifi`): all four VCN rails off, 0x0a0c back
to its pre-power-on value (0x1a60). Clean round trip.

## Per-unit data (read-only, from the unit's own partitions)

- Firmware: Android `system` (p27) `/vendor/firmware/`:
  `ROMv3_patch_1_0_hdr.bin`, `ROMv3_patch_1_1_hdr.bin`,
  `WIFI_RAM_CODE_6797`, `WMT_SOC.cfg`.
- Factory records: `nvram` (p19), the binary region:
  - 0x40000: Bluetooth record, 64 bytes: BD address (display order), then
    the radio / sleep / TX-power fields of the MediaTek BT NVRAM record.
  - 0x40040: marker `aa 1f`; 0x40042: Wi-Fi record, 512 bytes, stock
    layout (version `06 01`, MAC at bytes 4..9, TX calibration).
  - Android's working copies in `nvdata` (p6) `/APCFG/APRDEB/` are not used:
    on the test unit the `WIFI` copy had a zero MAC (the `BT_Addr` copy
    matched the factory record).
- The 6.6 port's shipped `WIFI_factory.bin` has the same TX calibration
  but a different MAC than this unit's record.

## Stock power management (what sleep work has to reproduce)

- Screen off/on, not system suspend, drives CONSYS power on stock:
  `common/common_main/linux/wmt_dev.c:204-235` (fb notifier):
  FB_BLANK_POWERDOWN -> `wmt_lpbk_handler(0)` = WMT func-off of the
  internal "LPBK" function (`wmt_dev.c:248-290`); UNBLANK -> func-on.
  LPBK only holds the chip up while the screen is on; with Wi-Fi, BT, GPS
  and FM off as well, the last func-off powers CONSYS down (rails off as
  measured above).
- Wi-Fi with the screen off: `wlan/gen3/os/linux/gl_init.c:1749-1800`
  early suspend -> `wlanSetSuspendMode(TRUE)` / `p2pSetSuspendMode(TRUE)`
  (firmware-side packet filtering, DTIM); the chip stays powered.
- STP PSM: the WMT core puts the CONSYS MCU to sleep between transfers
  (`stp_psm_enable`); with the screen blank stock enables quick sleep
  (`wmt_lib.c:982`, `g_quick_sleep_ctrl` + early-suspend state).
- No CONSYS suspend/resume callbacks beyond these (only `hif_sdio`, which
  is for external combo chips and unused on MT6797).

## Bluetooth (c1d, 2026-12-03)

- `hci_stp` registers hci0; WMT BT func-on works.
- The firmware refuses LE Set Event Mask (0x2001) with status 0x20 when the
  mask holds events past the 4.0 core set; the kernel sends 0x5df (btmon),
  the open aborts and mgmt never lists hci0. The 6.6 port saw the same
  (gemini-nixos `docs/bluetooth-bringup.md`). Fix: `hci_stp le_evmask`
  (default 0x1f) ANDs that one command.
- The other quirks listed there (Write LE Host Supported refused, CONSYS
  MCU dozing with BT idle) were seen with the 6.6 port's own WMT layer,
  which disabled PSM; to be re-checked on this stack, which runs stock PSM.
- Not sent yet: the radio/sleep/TX-power fields of the factory BT record
  (stock sends them as vendor commands from its Android BT library). The
  record follows MediaTek's BT NVRAM layout: address (6), voice (2), codec
  (4), radio (6), sleep (7), features (2), TX-power offset (3). The 6.6
  port sent radio (0xfc79), sleep (0xfc7a) and TX-power offset (0xfc93)
  with MT6630 defaults (radio 06 80 00 06 03 06); the unit's factory radio
  field differs (07 80 00 06 05 07), its sleep field equals those defaults.
  The 6.6 list is MediaTek's MT6630 combo script (`bt_init_script_6630`,
  radiomod.c), not a CONSYS/MT6797 receipt. Next: find what stock's BT
  userspace sends to the MT6797 (btsnoop from stock Android, or its
  libbluetooth_mtk), then send the same from the factory record.

## Open

1. Bluetooth: LE event mask fix on glass; pairing test; vendor radio
   init from the factory record (stock source for the command set).
2. GPS: stock `stp_gps` char device (4.4 tree) + userspace; stock
   userspace (mnld) is proprietary Android: check what Gemian used.
3. FM: MT6631 FM driver from the 4.4 tree, patch/coeff files from the
   unit; audio path is internal I2S with no mainline DAI.
4. `rmmod wmt_drv` hangs (D state). Stock never unloads it; low priority.
5. RTC 32k request (`rtc_gpio_enable_32k`): what stock's call does on the
   MT6351, and whether CONSYS needs it.
6. Screen-off power-down (LPBK) needs a blank notifier on 6.18 (simpledrm
   now, the DRM panel later): part of the sleep work.
