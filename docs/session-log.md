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

## 2026-12-03 — first DTS, config and kernel build (k0)

- `mt6797-planet-gemini.dts` on mainline `mt6797.dtsi`: A53 only (A72
  nodes deleted), UART0, simple-framebuffer at 0x7dfb0000 (1080x2160,
  stride 4352, a8r8g8b8), 4 GiB memory, the 6.6 port's reserved-memory
  set with the compatibles LK looks up (ATF, ATF ramdump, SCP share) and
  the disabled `mediatek,scp` node LK needs before handover.
- Corrected: LK leaves the watchdog **armed** (6.6 port, 2026-09-10e: the
  board reset ~20 s into boot when mtk_wdt failed to bind). Mainline
  mtk_wdt binds `watchdog@10007000` and keeps it fed.
- Cmdline `panic=0`: mainline restart leaves this board in a dead limbo;
  a halted kernel lets the watchdog expire instead (external reset,
  self-boots).
- Config: `gemini_defconfig` = Cosmo's trimmed base; `gemini.config`
  turns off pwrap/MT6351, mediatek DRM/DSI/IOMMU/TPS65132, SCPSYS,
  cpufreq, thermal, MMC, I2C, SPI, panfrost and system sleep.
- Built on Hydra: 6.18.58-gemini, no warnings. Image.gz 7,864,639 B
  (sha256 e9a3daa1…), DTB 9,289 B (sha256 84167ddc…). Not packed or
  flashed (initramfs comes next).

## 2026-12-03 — initramfs and k0 images; pre-flash check (AGENTS.md rule 5)

Images (packed on Hydra, staged on the flashing host in
`readytoflash/gemini618/`), all kernel 6.18.58-gemini from `2d03221`:

| Image | sha256 | Extra cmdline |
|---|---|---|
| k0-boot.img | 69187036bdef… | — |
| k0-wdtest.img | 5f826e68d5e0… | gemini.wdtest=1 |
| k0-panictest.img | f0e181831d34… | gemini.panictest=1 |

Layout checked: v0 header, kernel @0x40200000, DTB appended at the end
of the kernel payload (offset 7,864,639, 9,289 B), cmdline as
`bin/build-boot-img.sh`.

Pre-flash check (new kernel config, reset path, display):
- **PMIC**: no pwrap node in the DTB, `MTK_PMIC_WRAP`, `MFD_MT6397` and
  PMIC keys off → the kernel cannot write the MT6351, so the power-key
  reset bits stay as the boot chain set them.
- **Panel (rule 4)**: no DSI, panel or bias node or driver; no mediatek
  DRM; `CONFIG_SUSPEND` and hibernation off. Linux only writes text into
  LK's framebuffer memory through simpledrm. LK's panel setup is untouched.
- **A72**: no A72 CPU nodes, `maxcpus=8`.
- **Escape 1**: 10 s power + side-key hold (PMIC hardware reset, seen on
  the 6.6 port; this kernel cannot reach the PMIC). To be re-observed on
  k0.
- **Escape 2**: LK-armed watchdog, kept fed by mtk_wdt and then by init;
  a hang before init, a stuck init or a panic (`panic=0`) lets it expire,
  and a watchdog reset self-boots. To be observed with k0-wdtest and
  k0-panictest.
- **Way back**: the preloader download mode is in the boot ROM chain,
  before LK, so mtkclient reaches it whatever is in `boot`; stock
  `debian_boot.img` is staged.
- Screen expectations: LK logo, then fbcon text (white on black,
  landscape), no patterns.

Test order: (1) k0-boot.img: text and "alive" lines, read the atag line,
then the 10 s hold; (2) k0-wdtest.img: self-reset within ~1 min (it then
boots the same image and resets again until reflashed or held);
(3) k0-panictest.img: panic at ~20 s, watchdog reset after it.

## 2026-12-03 — k0 boot loop; k1 = CPU nodes as LK expects

- k0-boot.img: logo ~15 s, reset, repeat (watchdog-style loop; nothing of
  ours in pstore afterwards).
- Hybrid k0h (same kernel + initramfs, the 6.6 port's DTB with mmsys and
  USB nodes disabled; built by hand on the flashing host, sha256
  51eae52b…): **no loop**. pstore after a stock boot: 6.18.58-gemini on 8
  A53s, mtk-wdt "Watchdog enabled (timeout=31 sec)", init owns it; LK's
  `mblock-3-framebuffer` reservation at 0x7dfb0000..0x7ff3ffff (matches
  our simple-framebuffer base). The atag,videolfb properties were not
  printed (absent under /chosen with that DTB). => kernel and config fine,
  our DTB is what LK or the early kernel rejects.
- LK (`lk` partition, read only) `target_fdt_cpus()` reads `reg` and
  `clock-frequency` from every CPU node and counts cores per cluster
  ("cpu %d clock-frequency not found"). Our k0 DTB had no
  clock-frequency and no A72 nodes; the 6.6 DTB has both.
- k1: CPU clock-frequency as the 6.6 port, cpu8/9 kept for LK,
  `maxcpus=8` keeps them offline (build-boot-img.sh refuses A72 nodes
  without it). k1-boot.img sha256 aaee4fad…

## 2026-12-03 — k1 boots; both escapes observed

- k1-boot.img: LK hands over; fbcon text on LK's framebuffer (simpledrm),
  init alive and feeding the watchdog. Harmless: pinctrl "failed to add
  EINT, but pinctrl still can work" (mainline mt6797 pinctrl node has no
  EINT block), "regulator: not disabling unused regulators".
- **Escape 1 PASS**: power + side-key hold resets the board from the
  running 6.18 kernel.
- **Escape 2 PASS**: k1-wdtest.img (sha256 19928a9a…), watchdog armed and
  not fed: the board reset by itself ~30 s after init stopped feeding it
  (timeout 31 s) and booted again.
- **Panic path PASS**: k1-panictest.img (sha256 b903faa6…), sysrq panic
  at ~20 s, `panic=0` halt, watchdog reset ~1 min after boot, self-boot.

## 2026-12-03 — u1: USB device network on the left port

- DTS: T-PHY u2port0 (0x11290800) + SSUSB/MTU3 (MAC 0x11271000, IPPC
  0x11280700, SPI 127 level-low, clocks SSUSB_SYS/REF/BUS, top mux to
  univpll3_d2), `dr_mode = "peripheral"`, high-speed: as the 6.6 port.
- `phy-mtk-tphy.c` delta: `mediatek,force-b-session-valid` forces
  U2PHYDTM1 VBUSVALID/SESSEND/BVALID/AVALID/IDDIG with device-role values
  at power-on (6.6 port values; no VBUS sensing into this PHY).
- cmdline: `g_ether.dev_addr=42:00:15:19:82:01
  g_ether.host_addr=42:00:15:19:82:00` (6.6 port MACs).
- init: usb0 10.15.20.1, udhcpd hands the host 10.15.20.2, telnetd and a
  shell on port 2323 (from astro-linux618).
- Pre-flash: new USB PHY/SSUSB register writes and clocks only; peripheral
  role, so no OTG boost on the charger. A bus stall from a missing clock
  would hang the kernel: watchdog reset (escape 2 observed). No PMIC,
  panel or sleep change. u1-boot.img sha256 550ea51b…

## 2026-12-03 — u1 PASS: shell over USB

- u1-boot.img boots; host (left USB-C port) sees CDC ECM, gets 10.15.20.2,
  ping and the shell port work (`bin/gemini-sh`). UDC `configured`.
- mtu3: "supply vusb33 not found, using dummy regulator" (no PMIC driver
  yet; LK leaves VUSB33 on), high-speed, g_ether MACs as set.
- LK atag,videolfb starts `00 00 fb 7d` = fb base **0x7dfb0000**
  (little-endian), LCM `aeon_ssd2092_fhd_dsi`: the simple-framebuffer
  base is confirmed under our DT. simpledrm on minor 0, fb0.
- LK puts `maxcpus=5` in the cmdline ahead of ours; our later `maxcpus=8`
  wins (cpus online 0-7).

## 2026-12-03 — e1: eMMC baseline (high speed, read-only use)

- DTS: MSDC0 node from the 6.6 port (compatible mt6797 + mt2701 fallback,
  SPI 79 level-low, hclk msdc50_0_hclk_sel, msdc50_0 mux routed to
  msdcpll_d2, 8-bit, pins mux-only, `state_uhs` = default), fixed VEMC
  3.0 V / VIO18 1.8 V rails (on from LK), `max-frequency` 52 MHz, no
  HS200/HS400 yet. 6.18.58 mtk-sd still polls CKSTB with no timeout
  (mtk-sd.c:1073): the clock routing is what avoids the 6.6 hang.
- config: MMC_MTK=y. init prints card name/type, ios clock/timing and
  the partition count; nothing mounts or writes storage.
- Pre-flash: MSDC0 register and clock writes, card init (CMD0..CMD6
  bus width / high speed) and GPT reads only. A hang would be a watchdog
  reset. No PMIC, panel or sleep change. e1-boot.img sha256 72b6b61f…

## 2026-12-03 — e1 PASS: eMMC at high speed

- `mmc0: new high speed MMC card`, DF4064 58.2 GiB (10/2017), 8-bit,
  1.8 V signalling, 52 MHz asked / 48 MHz actual, boot0/boot1/rpmb seen,
  GPT with 30 partitions (p22 boot, p27 system, p29 userdata, ...).
- Read 256 MiB from p29 (read only, caches dropped): 43.1 MB/s, same as
  the 6.6 port's HS52 figure (42 MB/s). The only mtk-msdc errors are the
  core's SDIO/SD probe commands (cmd 52/8/5/55) before it settles on MMC,
  as on 6.6.

## 2026-12-03 — r1: root switch to Debian on userdata

- initramfs: after the USB shell is up, every mmcblk0 partition is set
  read-only, then only the disk and userdata (p29) are set writable and
  checked; userdata is mounted rw and must carry a gemini618 build-info
  (stock Debian on userdata is never started). TRY/OK/RSC tripwire in
  /var/lib/gemini-boot/state as on the Astro; gemini.noroot stays in the
  rescue shell. Watchdog handed to systemd (RuntimeWatchdogSec=30s).
- Root image: gemini-debian DEVICE=gemini618.

## 2026-12-03 — r1 PASS: Debian trixie on userdata

- r1-boot.img (sha256 ac60dc0c…) + gemini-debian 044cc9d rootfs on p29.
  Root switch taken, tripwire OK, `systemctl is-system-running` =
  running, no failed units, startup 1.9 s kernel + 14.9 s userspace.
- 8 CPUs, 3.6 GiB, / grown to 55 G (gemini-growfs), only mmcblk0p29
  writable. SSH over USB (10.15.20.1).
- Errors in the journal: "watchdog did not stop" (the intended handover
  to systemd) and a pstore zlib message (old records).
- Clock starts at a stale time (no RTC driver yet; no network for
  timesyncd over the SSH-only USB link).

## 2026-12-03 — kb1: built-in keyboard (AW9523B on i2c5, polled)

- Driver: cosmo-linux618 aw9523-keypad (vendor aw9523_key.c scan) plus a
  polling fallback when the node has no interrupt: idle = one port-0 read
  every poll-interval ms (20), a low row starts the normal scan. Stock INT
  is GPIO87/EINT10, but mainline pinctrl-mt6797 has no EINT controller.
- Keymap: stock Gemini aw9523_key.c key_map[] = the Cosmo table ((4,3) is
  KEY_LEFTMETA as stock; the 6.6 port had KEY_RIGHTALT there).
- i2c-mt65xx: "mediatek,mt6797-i2c" -> mt8173_compat (6.6 port: the
  mt6577 fallback times out on write-then-read).
- Pre-flash: writes = i2c5 controller, GPIO58 (AW9523 SHDN, stock
  aw9523_hwen), AW9523 registers. No PMIC, panel or sleep change; watchdog
  and key-reset escapes unchanged. kb1-boot.img sha256 93e936eb…

## 2026-12-03 — w1: PMIC wrapper + MT6351 VCN regulators (read only)

First step to Wi-Fi (the CONSYS VCN rails come from the MT6351).
- pwrap: mainline mtk-pmic-wrap (mt6797 + mt6351 slave already in 6.18),
  reset made optional (no MT6797 reset provider; only pwrap_init() uses
  it, and LK has set INIT_DONE2 so that is skipped). DT node as stock
  (SPI 178 level-high) with the 6.6 port's clocks.
- mt6351-regulator: the 6.6 port's minimal driver (VCN18, VCN28,
  VCN33_BT, VCN33_WIFI enable bits only, fixed voltages), with its probe
  write (VCN28 ON_CTRL) removed: that belongs to the CONSYS power-on.
  DT rails carry no voltage, always-on or boot-on properties.
- build-boot-img.sh guard now allows the pwrap + MT6351 regulator child
  and refuses PMIC keys/RTC/codec nodes, other MT6351 function nodes,
  set voltages/always-on/boot-on under the pwrap, and the PMIC keys,
  MT6397 MFD and RTC drivers.
- Pre-flash: writes = pwrap wrapper registers in probe (WACS2/INT/WDT
  enables, as on the 6.6 port), no PMIC register writes; regulator
  registration reads the four enable bits. regulator_ignore_unused stays.
  Acceptance includes the power + side-key reset (rule 5).
  w1-boot.img sha256 dcb85d4f…

## 2026-12-03 — w1 PASS

- mt6351-regulator registered under 1000d000.pwrap; vcn18 / vcn28 /
  vcn33_bt / vcn33_wifi read back as disabled (no consumer yet). Debian
  running, tripwire OK.
- Power + side-key 10 s hold reset the board and it booted back into
  Debian (rule 5 escape still fires with the pwrap driver in).

## 2026-12-03 c1: CONSYS stack builds (Wi-Fi + BT modules)

- Vendor connectivity stack copied from cosmo-linux618 (4.4-era tree, 6.18
  port) into `kernel/delta/drivers/misc/mediatek-connectivity/`, with an
  MT6797 platform file (`common/common_main/platform/mt6797.c`) ported from
  stock 3.18 `common_main/mt6797/mtk_wcn_consys_hw.c` (receipts inline).
- Changes against the Cosmo tree: platform object mt6797.o; ROMv3 patch
  names (unit's /vendor/firmware); wlan gen3 built with -DMT6797 and the
  PDMA HIF (ahb_pdma.o), as stock 4.4 Makefile does for CONFIG_ARCH_MT6797;
  RTC 32k calls go to the no-op shim (no MT6351 RTC driver; open question).
- DT: consys@18070000 (SPI 284/285), btif@1100c000 (SPI 130, DMA 116/117),
  wifi@180f0000 (SPI 283, AP_DMA Wi-Fi channel 0x11000080,
  hardware-values 0x279 / 0xa2800 / 0xa2800 from stock gen3 config.h:509-511),
  consys-reserve-memory 2 MB. All IRQs/regs checked against stock mt6797.dtsi.
- Config: MTK_WCN_CONSYS/GEN3/BT_HCI=m, MFD_SYSCON=y, BT profiles, UHID.
- Modules have no OF aliases: nothing loads at boot. The rootfs also holds
  /etc/modprobe.d/gemini618-consys-hold.conf (blacklist) for the first test.
- Image: c1-boot.img, release 6.18.58-gemini-c1,
  sha256 b35f9d6ad996bc19e84ed44e40fb805dd1b256827fb4cd2b56a550650dca2162.

Pre-flash check (rule 5, new kernel config):
- Boot itself: no new built-in driver binds a new node; the 2 MB CONSYS
  carve-out is the only change at boot. PMIC keys, watchdog, reset path,
  panel and display untouched. Escapes unchanged (key reset, watchdog).
- First module load (separate step, by hand, owner present): VCN18/VCN28/
  VCN33_BT/VCN33_WIFI enable (regulator core), VCN28 ON_CTRL 0x0A0C bit3;
  VOSEL compared only (written only with consys_vosel_fix=1); TOPRGU
  SWSYSRST 0x10007018 bit12 with key 0x88; SPM 0x10006000 + CONN MTCMOS
  0x1000632c; bus protect 0x10001220; sleep mask 0x10001350 bit8; EMI remap
  0x10001340; CONN AFE 0x180b6000. All polls bounded. No panel bias GPIO,
  no suspend.
