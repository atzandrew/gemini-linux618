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


## 2026-12-03 eve c1d: Wi-Fi and Bluetooth up (modules only, c1 kernel)

- First CONSYS power-on (step B, unattended with the owner's OK for
  reboots/installs, no flashing): VCN rails, TOPRGU reset, MTCMOS, chip id
  0x0279 after 8 polls, ROMv3 patches, Wi-Fi FW 0x4.4.462d. VOSEL read
  before power-on = stock (0x0b18 0x0600, 0x0acc 0x0800, 0x0ada 0x0001);
  PMIC 0x0a0c with Wi-Fi on = 0xda6a = stock. Power-off: rails off, 0x0a0c
  back to 0x1a60.
- Two oopses on the way (oops=panic -> watchdog reset, self-boot each time):
  NULL wakeup source without CONFIG_PM_SLEEP (osal fix). Module installs
  need `sync` before a risky step (one install was lost to a reset).
- Factory records: nvram p19 0x40000 (BT, 64 B) and 0x40042 (Wi-Fi, 512 B);
  nvdata's WIFI copy has a zero MAC. CFG_SUPPORT_PCC off (stock 512 B).
- Bluetooth: three firmware over-reports abort the hci0 open (btmon);
  hci_stp le_evmask / le_features / MWS quirk. hci0 BR/EDR + LE, factory
  BD address, LE discovery finds devices.
- gemini-debian gemini618-wifi / gemini618-bt units, ordered before
  gemini618-boot-ok (a crash in bring-up lands in rescue, no loop).
  Fresh boot through the units: PASS (wlan0 + hci0, factory addresses).
- Not yet: joining a network (no credentials on the bench), BT pairing,
  GPS, FM. `rmmod wmt_drv` hangs (D state).
- Modules tested were built on the flashing host (cross gcc 16.2.0) against
  the same tree; rebuild on the build host before release.

## 2026-12-03 eve c1e: GPS power on/off, FM tuner

- stp_gps (4.4 tree) + wmt_drv with CONFIG_MTK_COMBO_GPS, swapped as
  modules on c1: boot with Wi-Fi + BT units unaffected; open/close of
  /dev/stpgps = WMT GPS func-on / func-off OK. No data without a
  navigation engine (stock mnld is proprietary). GPIO69 LNA pinctrl
  states (stock DT) not added yet.
- FM: stock 3.18 fmradio (MT6631) as mtk_fm_drv; unit's fm_cust.cfg +
  patch + coeff via request_firmware; chip id 0x6631, tune 87.5-107.9 MHz
  with RSSI, clean power-down (tools/fmtest.c). Audio not routed (no AFE
  I2S DAI).

## 2026-12-03 eve i1a: built, not booted

- M4U + SMI + MM clocks as built-ins, DT nodes, no consumers;
  build-boot-img.sh refuses "iommus" and scpsys. Cross build on the
  flashing host: clean.
- 2026-12-04 native build (c62e3f2): clean, no warnings outside the vendor
  CONSYS tree. Release 6.18.58-gemini-i1a; i1a-boot.img sha256
  e0923d591eb99bd09049d7e0d8c4a364b637dc7041d20554a70dca7b56866e39.
  Modules installed on the unit next to c1 (c1 stays the way back).

Pre-flash check (rule 5, new kernel config: MTK_IOMMU, MTK_SMI,
MTK_MMSYS, COMMON_CLK_MT6797_{MMSYS,IMGSYS,VDECSYS,VENCSYS}=y):
- New built-ins that bind at boot: mtk_iommu (iommu@10205000), mtk-smi
  (smi-common, larbs 0/1/3/5/6; 2 and 4 disabled), mtk-mmsys plus the MM
  clock driver it spawns, and the IMG/VDEC/VENC clock providers. None
  writes hardware at probe: M4U hw_init runs on the first attach, larb
  and common resume only for a consumer, mmsys has no MT6797 register
  data, clock registration does not touch the gates. The 4 GB-mode flag
  is read through the infracfg regmap (read only).
- No consumer: the DTB has no "iommus" property (the image build refuses
  one) and the scpsys node stays unbound (MTK_SCPSYS=n, also refused).
  LK's framebuffer keeps physical scanout; simpledrm unchanged.
- Clocks: new providers mean clk_disable_unused could gate MM, IMG, VDEC
  and VENC gates; clk_ignore_unused (and pd_ignore_unused) stay on the
  cmdline. Do not read clk_summary on this kernel: IMG/VDEC/VENC gate
  registers sit in domains that may be powered down.
- Untouched: PMIC, watchdog, reset path, PMIC keys, panel, DSI, bias
  GPIOs, DISP registers; no sleep. Escapes unchanged (key reset,
  watchdog on oops/panic).
- Checks after boot: m4u and smi probe lines in dmesg, `dmesg | grep -i
  4gb`, /sys/class/iommu lists the M4U, screen still shows LK's
  framebuffer console, wlan0 + hci0 come up from the i1a modules.

## 2026-12-04 i1a first boot; clock table fix (i1a2)

- i1a booted (6.18.58-gemini-i1a, Hydra-built modules): boot-ok, wlan0 and
  hci0 up with the factory addresses, LK console unchanged.
- larb1 and larb6 failed: "of_clk_hw_onecell_get: invalid index 4",
  -ENOENT for their VDEC/IMG gate; the M4U stayed in deferred probe
  ("mm dts parse fail"), so nothing was written.
- Cause (mainline): MT6797 mm/img/vdec/venc gate IDs run 1..N with N
  gates, and the simple probe sizes clk_data by the gate count, so
  hws[N] is out of bounds (refused on lookup; read and written by
  mtk_clk_register_gates(), which has no bound check). Delta
  drivers/clk/mediatek/clk-mtk.c sizes the table by the highest gate ID.
- Pre-flash check (i1a2, kernel change only, no config change): the fix
  changes only the size of the clock lookup table. With it, larbs 1 and 6
  probe and the M4U completes its probe: still no consumer, so no
  hw_init and no larb/common resume. New at boot: the M4U interrupt
  (SPI 156) is requested; if LK left a fault pending the handler reads
  and clears M4U status in the infra domain (always powered). PMIC,
  watchdog, reset, keys, panel, DSI, bias GPIOs untouched.
- i1a2 booted (dd07c50, build #9): PASS. No "invalid index"; the M4U binds
  larbs 0, 1, 3, 5 and 6 and is listed in /sys/class/iommu; no M4U IRQ
  requested yet (that happens at hw_init, on the first attach); no fault
  lines. boot-ok, wlan0 (factory permaddr; NetworkManager scans with a
  random address) and hci0 unchanged; LK console unchanged.
- Still logged, older and separate: topckgen "Trying to register
  duplicate clock ID: 84" (a duplicate in the mainline MT6797 top table).

## 2026-12-04 i1b: scpsys on (built; first boot with the owner watching)

- CONFIG_MTK_SCPSYS=y (legacy mtk-scpsys, MT6797 data; empty-slot fix
  a4a97f2). power-domains on smi_common/larb0/larb5 (MM), larb1 (VDEC),
  larb3 (VENC), larb6 (ISP); the simple-framebuffer holds MM plus
  MM_SMI_COMMON and MM_SMI_LARB0. build-boot-img.sh: scpsys needs
  pd_ignore_unused on the cmdline and MM on the framebuffer.
- Live SPM read on i1a2 before the build (read only): POWERON_CONFIG_EN
  0x10006000 = 0x1; PWR_STATUS 0x180 = 0x2a00005e, 2ND 0x184 =
  0x2a00004e; DIS (MM) 0x30c = 0x0e0d (RST_B, ON, ON_2ND set; ISO,
  CLK_DIS, SRAM_PDN bit 8 clear); VDEC 0x300 0x1f12, VENC 0x304 0xff12,
  ISP 0x308 0x3f12, MJC 0x310 0x1f12, AUDIO 0x314 0x3330ff12, MFG_ASYNC
  0x334 0x12 (all off); infracfg PROTECTEN 0x220 = 0x104b8, PROTECTSTA1
  0x228 = 0xe0415cb8 (MM bits 1-2 clear).

Pre-flash check (rule 5: new kernel config, display power domain):
- MM (LK's scanout): scpsys_power_on() rewrites DIS_PWR_CON with the bits
  it already holds (ON, ON_2ND set; CLK_DIS and ISO cleared, already 0;
  RST_B set, already 1; SRAM_PDN bit 8 cleared, already 0) and clears
  bus protect bits 1-2, already clear. Its "mm" clock (mm_sel) is
  already running. No value changes on a live MM domain.
- Real power-ups: VDEC, VENC, ISP, MJC, AUDIO, MFG_ASYNC (standard
  sequence, bounded polls; a failure logs and leaves the domain off).
  pd_ignore_unused keeps them on; idle current may rise.
- MM is held by simpledrm (framebuffer power-domains) and pinned by
  pd_ignore_unused. Larbs and smi_common never runtime-resume (no
  consumer), so no SMI write; the M4U stays without hw_init.
- Untouched: PMIC, watchdog, reset, keys, panel, DSI, bias GPIOs, DISP
  registers; no sleep. Escapes unchanged.
- Watch: screen keeps LK's console through boot (any flicker, colour
  change or black = stop). Then: scpsys probe without WARN, genpd
  summary, larb/M4U binding, wlan0/hci0.
- i1b booted (94413de, build #10): PASS, screen watched by the owner
  through boot and an fbcon text banner afterwards (clean, no flicker).
  scpsys probe: no WARN, no failed power-on. genpd: mm on (framebuffer,
  smi_common, larb0, larb5 attached; larbs suspended); vdec, venc, isp,
  mjc, audio, mfg_async off-0 after boot. PWR_STATUS 0x2a00005e / 2ND
  0x2a00004e and DIS_PWR_CON 0x0e0d read back exactly as before i1b, so
  the domains end where LK left them. M4U binds all five larbs. boot-ok,
  wlan0, hci0 unchanged.

## 2026-12-04 I2 prep: LK's live display and SMI state (read only, i1b)

Read with devmem only from blocks whose MMSYS gates are open
(MMSYS_CG_CON0 0x14000100 = 0x00110000: only OVL1 and RDMA1 gated).
- OVL0 (0x1400b000): EN 1, ROI 1080x2160, SRC_CON 0x9 = layers 0 and 3.
  - L0: addr 0x7dfb0000, 1080x2160, pitch 0x1100 (= simple-framebuffer).
  - L3: addr 0x7e8b8000, 1080x2160, pitch 0x10e0 (4320), CON 0x21ff as
    L0; buffer ends at 0x7f19e100. A second LK buffer, read by the same
    OVL0 port.
- OVL0_2L / OVL1_2L: enabled, no layers. RDMA0: on, MEM_CON 0 and
  MEM_START_ADDR 0 (direct link from OVL0, no memory reads). Memory
  reads of LK's scanout = OVL0 L0 + L3 only.
- LK's reservation mblock-3-framebuffer: 0x7dfb0000 + 0x1f90000 (no-map),
  covers both buffers.
- larb0/larb5 MMU_EN (0xfc0) = 0, SEC 0: all ports physical. larb0 0x24 =
  0x370246 (= stock), 0x14 = 0 (stock 0x7f0), 0x100-0x118 = 0, port
  limits 0x1f. smi_common bus_sel 0x220 = 0 (stock 0x1554), 0x300 =
  0x4ff. LK leaves the stock SMI bus init undone.
- M4U untouched by LK (PT_BASE 0, 0x110 0). infracfg 0xf00 = 0x11403200:
  bit 13 set, 4 GB mode on; 0x70c = 0.
- For I2: the identity map has to cover L0 and L3, i.e. at least
  0x7dfb0000-0x7f19e100; mapping LK's whole reservation
  (0x7dfb0000 + 0x1f90000) is the simple form.

## 2026-12-04 i2a: LK's scanout through the M4U (built; owner watching)

- Consumer: new `ovl@1400b000` (compatible planet,gemini-ovl-m4u) with
  iommus = DISP_OVL0 (larb0 port 0), power-domains MM and memory-region
  lk_scanout; /lk-scanout@7dfb0000 maps LK's mblock-3-framebuffer
  (0x7dfb0000 + 0x1f90000, both LK pages) 1:1, outside /reserved-memory.
  gemini-ovl-m4u only runtime-resumes itself; it writes no OVL register.
- SMI: larb0 and common get LK's values (2026-12-04 read) on resume, not
  stock's tables (mtk_smi.mt6797_stock_bus=1 for those). The switch
  itself is the only change on the live display path. DOMN 0x44444444
  stays stock (M4U domain; stock writes it before switching DISP ports).
- Source checks (notes I2 plan): 4 GB mode maps 0x7dfb0000 to the same
  DRAM (bit 32 in the PTE, remap region B); the core maps direct regions
  right after attach, before larb0 resumes, and MMU_EN is written last;
  CTRL gets only TF_PROT_TO_PROGRAM_ADDR, INT_HANG_EN stays 0.
- build-boot-img.sh: one iommus consumer only, in the OVL0 node, with
  gemini-ovl-m4u and an iommu-addresses map.

Pre-flash check (rule 5: new kernel config GEMINI_OVL_M4U, display path):
- Boot writes in order: M4U hw_init (CTRL, IVRP, IRQ enables, MT6797 extras,
  PT_BASE); larb0 resume: LK's own bus values (no change), DOMN 4s, SEC_EN
  port 0 cleared (already 0), MMU_EN = 0x1 last. smi_common: LK's values
  (no change), BUS_SEL 0 (no change).
- Expected: LK's picture/console unchanged; OVL0 L0 and L3 now read
  through the identity map. A wrong map shows as garbage/black (fault ->
  protect buffer, no bus hang) and an M4U fault log.
- Untouched: OVL/RDMA/DSI/mutex registers, panel, bias GPIOs, PMIC,
  watchdog, reset, keys; no sleep. Escapes unchanged. Way back:
  i1b-boot.img.
- Checks: gemini-ovl-m4u probe line, no "IOMMU driver was not able to
  establish FW requested direct mapping", no M4U fault, larb0 0xfc0 =
  0x1, M4U PT_BASE != 0, iommu_group on ovl@1400b000, picture by eye.
- i2a booted (516b1e5, build #11): PASS, picture normal by eye (owner).
  gemini-ovl-m4u bound at 0.78 s; 1400b000.ovl in iommu group 0, reserved
  region 0x7dfb0000-0x7ff3ffff direct. Read back: larb0 MMU_EN 0xfc0 =
  0x1, SEC 0, DOMN 0x44444444, 0x14/0x100 = 0 (LK); common L1LEN 0x3,
  BUS_SEL 0, 0x234 0xf7e29ca7 (LK); M4U PT_BASE 0x41404000, CTRL 0x20,
  IVRP 0x81213a80 (4GB bit), INT 0x6f / 0x3fff; OVL0 L0/L3 addresses as
  LK left them. M4U IRQ (SPI 156): 0 interrupts. boot-ok, wlan0, hci0
  unchanged.
- The core's "IOMMU driver was not able to establish FW requested direct
  mapping" warning is the expected first try before attach (no page table
  yet); the retry after attach maps it (core iommu.c:3050-3062), as on the
  Cosmo.

## 2026-12-04 h1: eMMC HS200 at 192 MHz (built)

- mtk-sd.c delta = 6.18.58 mtk-sd.c + the 6.6 port's "mediatek,mt6797-mmc"
  quirks (gemini-nixos 196af1d, docs/emmc-hs200.md: vendor 3.18 receipts
  for every value): pads (DRV 1, SMT, TDSEL 0xcccc, RDSEL 0; LK already
  had all but TDSEL), PATCH_BIT0 CKGEN 0, PATCH_BIT1 TA 0 / MA vendor,
  resp/CRC latch 3 above 100 MHz (2 at or below), EMMC50 CRC_STS_SEL 0
  outside HS400, separate CMD/DAT tuning, widest-window delay choice,
  one retune 500 ms after the init tuning, bus-error and tuning-window
  logs (`dmesg | grep mt6797`). 15 of 17 hunks applied; get_best_delay and
  the compat field by hand (6.18: 64-bit delay maps; the eMMC still tunes
  32 taps, so the windows match 6.6).
- DT msdc0: max-frequency 200 MHz (msdcpll_d2 192 MHz, mode 1),
  mediatek,latch-ck 1, mmc-hs200-1_8v. Was HS52 (48 MHz, 43 MB/s, e1).
- tools/emmc-check.sh from gemini-nixos (1 GiB write + read-back rounds,
  retune and error counts).

Pre-flash check (eMMC = root disk; DT + driver, no config change):
- Writes: MSDC0 controller registers and the MSDC0 pad registers in
  IOCFG_B (0x10002400: TDSEL 0xcccc; DRV/SMT/RDSEL rewritten with LK's
  values). No PMIC, regulator, watchdog, reset, key, panel or display
  change; vmmc/vqmmc stay the fixed rails.
- Risk: a marginal bus corrupts data quietly; the 6.6 failures (192 MHz
  without latch-ck; 96 MHz with the wrong latch) showed as CRC errors /
  root mount failure, and userdata stayed clean. Failing boot = rescue
  initramfs (USB shell) or no root; way back = flash i2a-boot.img.
- Pass: mmc0 HS200 192 MHz, emmc-check.sh 1024 3 = PASS (no mismatch, 0
  retunes, 0 bus errors in the run), over at least two boots.
- h1 booted (e84a7ae): mmc0 HS200 192 MHz; init tuning CMD 3ffffbff ->
  20, DAT fff80fff -> 25 (widest window); emmc-check.sh 1024 3: PASS,
  3x INTEGRITY OK, 0 retunes / 0 bus errors in the run; read 125 MB/s,
  write 97-107 MB/s (HS52 on i2a: 41 / 39 MB/s). Second boot pending.

## 2026-12-04 rb1: reboot that self-boots

- `sudo reboot` and Ctrl+Alt+Del (systemd reboot.target) leave the unit
  dead: no LK, power key dead, power + side hold (twice) needed. Mainline
  mtk_wdt_restart only clears IRQ_EN and hits SWRST; the 6.6 port hit the
  same and fixed it with LK's mtk_wdt_reset() sequence (gemini-nixos
  mt6797-power.c, on glass 2026-09-10).
- Delta mtk_wdt.c, "mediatek,mt6797-wdt" only: restart reloads the
  counter, sets mode = KEY | EXRST_EN | AUTO_START (LK "bypass power key")
  with EN/IRQ/DUAL cleared, waits 100 us, then SWRST. Built on h1.

Pre-flash check (rule 5: watchdog/reset path):
- Changes only the restart handler (runs after systemd has unmounted
  everything). Boot, watchdog feeding, timeout, panic path untouched:
  panic=0 still halts and the armed watchdog still resets.
- PMIC, keys, display, panel untouched. If the new reset also hangs, the
  state is the same as today (power + side hold). Way back: h1-boot.img.
- Test: `sudo reboot` -> self-boot to a new boot_id; then Ctrl+Alt+Fn+Del
  on the console; both also count as h1's second eMMC boot.
- rb1 (955be28) booted; `systemctl reboot` -> dead again, no self-boot.
  Cause: PSCI's restart handler (priority 129, psci.c:327) runs before
  mtk_wdt's (128), so the new sequence never ran; ATF SYSTEM_RESET is the
  dead path. rb2: mt6797 watchdog restart priority 200 (set before
  registration), as the 6.6 handler. Also on rb1's boot: init tuning DAT
  window fff01fff (tie 13/13, first kept -> delay 6), first read CMD18
  CRC -84, retune -> 20, clean after (the 6.6 port saw the same tie).
- rb2 (294c5dd): PASS. `systemctl reboot` over SSH self-boots (new
  boot_id, back in ~30 s, no key); Ctrl+Alt+Fn+Del on the console (systemd
  ctrl-alt-del.target = reboot) self-boots too (owner). h1 eMMC on these
  boots: init DAT window fff80fff -> 25, 0 bus errors.
- Wi-Fi association PASS (owner joined a WPA2 network with sudo nmcli):
  wlan0 DHCP, reconnects after reboot; HTTPS download over wlan0 ~3.2 MB/s.

## 2026-12-04 h2: eMMC HS400 (built)

- Card DF4064 EXT_CSD DEVICE_TYPE 0x57 (HS400 1.8 V); stock DTS enables
  mmc-hs400-1_8v from a 400 MHz source (aeon6797_6m_n.dts:731-746).
- Stock HS400 (autok.c autok_init_hs400 / online tuning): latch 5/5 (6.6
  quirks already), EMMC50_WDATA_MUX_EN = EMMC50_CFG0 CRC_STS_SEL 1 (6.6
  quirks already), WCRC_ASYNC_FIFO_SEL = PATCH_BIT2 CFGCRCSTS 0 (mainline
  prepare_hs400 already), DS DLY3 20 fixed + DLY1 tuned (DT
  hs400-ds-dly3 20 + mainline execute_hs400_tuning), CMD TX delay 9 in
  HS400 / 0 otherwise (new: EMMC50_PAD_CMD_TUNE 0x18c [10:6],
  mtk_sd.mt6797_hs400_cmd_txdly).
- Clock: msdc50_0 parent msdcpll (~384 MHz) instead of msdcpll_d2: HS400
  = src/2 = 192 MHz DDR; HS200 (tuning stage) = src/2 = 192 MHz (mode 0,
  was mode 1 on msdcpll_d2).

Pre-flash check (eMMC = root disk; DT + driver, no config change):
- Same write set as h1 plus EMMC50_PAD_CMD_TUNE TX delay and the msdc50_0
  mux parent; no PMIC/regulator/watchdog/reset/key/display change.
- Risk as h1 (quiet corruption if marginal); an HS400 select failure
  shows as card init / root mount errors. Way back: rb2-boot.img (HS200).
- Pass: mmc0 HS400, emmc-check.sh 1024 3 PASS with 0 retunes / 0 bus
  errors, over at least two boots (one via reboot).
- h2 (c796127): PASS on two boots (flash, then `systemctl reboot`):
  mmc0 HS400 192 MHz DDR (src 383999878). HS200 stage CMD window
  efffffff/c7ffffff -> 13-14; HS400 DS DLY1 window 00001fff (0-12) -> 6
  on every tuning; emmc-check.sh 1024 3 PASS both boots, 0 retunes / 0
  errors in the runs; read 167-171 MB/s, write 110-127 MB/s (HS200 125 /
  ~100, HS52 41 / 39). The "mt6797 bus error: data cmd=8" lines (10 per
  boot) are the DS DLY1 scan's own failing EXT_CSD reads (delays 13-31):
  the logger does not skip hs400_tuning yet (cosmetic, open).
  HS400 data reads use the DS strobe, so h1's HS200 data-window tie no
  longer applies at runtime.

## 2026-12-04 h3: eMMC log noise

- msdc0 DT: no-sdio, no-sd (soldered eMMC): the core no longer sends the
  SDIO/SD probe commands (CMD5/52/55/8) whose timeouts mainline prints
  as msdc_track_cmd_data warnings at every boot.
- mt6797 bus-error logger skips hs400_tuning (the DS DLY1 scan's failing
  EXT_CSD reads), as mainline's msdc_track_cmd_data already does.
- No change to timing, clocks or tuning. Check: no msdc_track_cmd_data
  and no "mt6797 bus error" lines after boot; HS400 as h2.
- h3 (7bc27df): PASS. Boot log: 0 "mt6797 bus error", 0
  msdc_track_cmd_data, 0 mmc/blk/ext4 errors (was 21); mmc0 HS400;
  emmc-check.sh 1024 3 PASS, 0 retunes in the run.

## 2026-12-04 g1: GPU first light (Mali-T880, panfrost), built

Stock receipts (gemini-linux-kernel-3.18): Mali node mt6797.dtsi:3049;
gpufreq base/power/mt6797/mt_gpufreq.c; this unit's efuse (stock 3.18
dmesg): function code 1 = 0x4 -> table type 12, opp_plus_tbl_e1_1 (:317)
900/1.1545, 780/1.1032, 610/1.0134, 520/0.975, 442.5/0.9365, 365/0.9108,
238/0.8467 MHz/V; stock boots the GPU at 520 MHz / 1.000 V. VGPU = Richtek
RT5735 on i2c7 0x1c (VGPU_SET_BY_EXTIC, :111; rt5735.[ch]). Per-power-on
writes: mali-r12p1 platform/mt6797/mtk_config_platform.c :281-404, :709-714.
The 6.6 port (gemini-nixos 7a4024b, d2f4783, ac9ffa8) ran the GPU on glass.

- fan53555: RT5735 support (6.6 delta on the 6.18 file): VSEL0 0x11 live,
  600 mV + 6.25 mV, 7 bits, EN bit 7.
- mtk-scpsys: "mfg" domain (MFG + CORE0-3, stock MTCMOS sequences, child
  of mfg_async), off at probe. Its power-on also does stock's per-power-on
  work, which the 6.6 port ran from a boot script: GPU SRAM LDO
  (infracfg 0xfbc 0x1ff; voltage config 0xfd8/0xfe4/0xfc0-0xfc8 once),
  MFG bus protection bit 21 released, MFGCFG BG3D gate, timing 0x1c |= 0xa,
  PMU 0x3e0-0x3f0. Power-off reverses (protection set, gate closed, cores
  then MFG off, LDO 0).
- DT: scpsys gets the MFGCFG window; i2c7 on with vgpu (min = max 975 mV);
  GPU node with one OPP, 500.5 MHz (MFGPLL as the boot chain leaves it) at
  975 mV (stock's 520 MHz voltage). MFG clock switching + full table = G2.
- Config: REGULATOR_FAN53555=y, DRM_PANFROST=m.

Pre-flash check (new config + a voltage rail; rule 5):
- Voltage: RT5735 VGPU enabled at probe at 975 mV, inside stock's range
  (0.8467-1.1545 V), below stock's 1.000 V boot value. Only that rail.
- New register writes, only when panfrost binds the GPU: SPM 0x338-0x34c
  (MFG MTCMOS), infracfg 0xfbc-0xfe4 (GPU SRAM LDO) and 0x220 bit 21,
  MFGCFG 0x4/0x8/0x1c/0x3e0-0x3f0. All are stock's values.
- No PMIC (MT6351), watchdog, reset, key, display or panel change.
- First boot with panfrost blacklisted (device /etc/modprobe.d, removed
  after): check the rail, then modprobe panfrost by hand.
- Way back: h3-boot.img. Pass: vgpu 975 mV enabled; panfrost probes
  (GPU_ID 0x0880...), no GPU fault; an EGL/GLES render on the render node.
- g1 (eed1659): PASS.
  - vgpu: "Bringing 700000uV into 975000-975000uV", enabled; RT5735 found
    on i2c7 0x1c.
  - mfg domain off at probe; panfrost (modprobe by hand, first boot):
    "mali-t880 id 0x880 major 0x1 minor 0x0 status 0x8",
    shader_present 0xf, l2_present 0x1, clock 500.5 MHz.
  - Mesa 25.0.7 (Debian): renderer "Mali-T880 (Panfrost)".
  - tools/gltri.c (EGL surfaceless + FBO, 300 frames, readback): 0 GL
    errors, 32640 red / 32896 blue / 0 other pixels; 10/10 PASS across
    runtime power cycles (genpd mfg off between runs; 0 panfrost
    faults/timeouts, 0 power-domain errors).
  - Blacklist removed, reboot: panfrost loads at boot (5.6 s), render PASS.

## 2026-12-04 g2: GPU frequency scaling (stock table to 610 MHz), built

- clk-mt6797 (delta): mfg_sel as stock's set/clr/update mux (0x50/0x54/
  0x58, gate 31, CLK_CFG_UPDATE 0x04 bit 7; stock clk-mt6797.c:885),
  SET_RATE_PARENT + NO_REPARENT, parked on clk26m while MFGPLL changes
  (mux notifier; stock gpu_dvfs_switch_to_parkingpll). 6.6 port 2e9ca11.
- MFGPLL post-divider fixed at /2 as stock on this unit (efuse speed
  bounding 0 -> cid 0 -> POST_DIV2 for every OPP, mt_gpufreq.c:1550),
  via a div_table; mainline would use /4 and /8 below 500 MHz. Live boot
  value: CON1 0x02134000 = /4, VCO 2002 MHz -> 500.5 MHz (LK).
- OPPs: stock opp_plus_tbl_e1_1 238/365/442.5/520/610 MHz at 850.0/
  912.5/937.5/975.0/1018.75 mV (stock values rounded up to 6.25 mV).
  780/900 MHz (1.103/1.155 V) wait for GPU thermal: this port has no
  thermal zones yet. vgpu range 850.0-1018.75 mV.

Pre-flash check (voltage range change; clock driver change):
- VGPU: 850.0-1018.75 mV, inside stock's range, top below stock's 1.000 V
  boot value + one step (stock runs 1.013 V at 610 MHz).
- Clock: only mfg_sel and MFGPLL change; no other mux/PLL touched.
- No PMIC (MT6351), watchdog, reset, key, display or panel change.
- Way back: g1-boot.img. Pass: each OPP pinned (devfreq min/max) renders
  gltri PASS with the measured clock and vgpu voltage matching the OPP;
  simple_ondemand moves up under load and down at idle; 0 GPU faults.
- g2 (f363e6b): PASS.
  - Boot: devfreq 238/365/442.5/520/610 MHz, simple_ondemand; first set
    moved MFGPLL from LK's /4 to /2 (CON1 0x810A0000 = 520 MHz from
    1040 MHz VCO); mfg_sel parent mfgpll_ck.
  - Each OPP pinned (min = max): clk 237.999817 / 364.999756 / 442.499878
    / 520.000000 / 609.999451 MHz, CON1 post-div /2 every time, vgpu
    850.0 / 912.5 / 937.5 / 975.0 / 1018.75 mV, gltri PASS (0 GL errors,
    exact pixels) at every OPP.
  - simple_ondemand: 238 MHz idle, 610 MHz under gltri bursts, back to
    238 MHz after; 76 transitions, 0 panfrost faults/timeouts, 0 power
    domain errors.

## 2026-12-04 d1: display driver geminipda-drm (6.6 port carried), built

- kernel/delta/drivers/gpu/drm/tiny/geminipda-drm.c from gemini-nixos
  (6490f26, on glass on 6.6) with 6.18 API changes only: hrtimer_setup(),
  drm_fb_blit() conversion state, inline plane atomic_check, fixed
  XRGB8888 format list, DRM fbdev emulation (drm_client_setup) as the
  text console (no geminipda-fb, so no lastclose handback), aperture
  handover from simpledrm, void remove(). Kconfig/Makefile delta,
  CONFIG_DRM_GEMINIPDA=m.
- DT: RDMA0 window + IRQ (stock dispsys 0x1400f000 / SPI 217,
  mt6797.dtsi:3103/3131), "planet,geminipda-drm" node with power-domain
  MM, mediatek,rdma and mediatek,ovl (= the I2a ovl0 node). No
  mediatek,dsi / lcd-bias / enp / enn: panel-pm is inert.

Pre-flash check (display path; rule 4/5):
- No panel write of any kind: no DSI, DCS, init table, bias I2C or
  bias GPIO. panel-pm returns at "no mediatek,dsi in DT".
- Display-engine writes, all from the 6.6 driver on glass: RDMA0
  INT_ENABLE (own frame-done bit) / INT_STATUS (clear); OVL0 SRC_CON bit 3
  (LK's transparent layer 3 off, only if it points into LK vram and
  sampled rows are transparent) and bit 0 (layer 0 off while the CRTC is
  off, on again before it is shown). OVL0 layer addresses untouched
  (still LK's buffer through the I2a 1:1 map).
- Scanout content: commits copy into LK's buffer (simpledrm did the same).
- First boot with geminipda_drm blacklisted (device /etc/modprobe.d,
  removed after); modprobe by hand with the owner watching the glass.
- Way back: g2-boot.img. Pass: driver takes over from simpledrm, console
  (fbcon) still on glass and rotated, hardware vblank ~59 Hz, layer 3 off
  without a visible change, kmscube on glass (warned first), 0 faults.
- d1 (41f817b): PASS (owner watching the glass).
  - modprobe by hand: simpledrm handed over (aperture), fb0 =
    geminipda-drm, console unchanged on glass (owner: "screen is fine").
    ovl0 L0 addr 0x7dfb0000 (LK buffer, through the I2a 1:1 map), L3
    (transparent, pitch 4320, 0x7e8b8000) off: SRC_CON 0x9 -> 0x1; rdma0
    global_con 0x101, 1080x2160; hardware vblank 59.17 Hz (16898 us),
    as on 6.6; panel-pm "no mediatek,dsi in DT, unavailable".
  - kmscube on card2 (Mesa 25.0.7, renderer Mali-T880 Panfrost, stock
    Debian Mesa): 10 s run 582 commits / 570 full-frame copies, copy avg
    9.7 ms, max 12.1 ms; owner: "solid and looks good". (kmscube quits on
    readable stdin: over ssh it needs a blocking stdin, e.g.
    `sleep 12 | kmscube`; the first runs drew one frame and exited.)
  - Blacklist removed, reboot: geminipda-drm takes over at 6.1 s, after
    panfrost (5.8 s); 0 driver warnings.

## 2026-12-04 t1: touch (SSD2092 TDDI touch side, i2c4 @0x53), built

- kernel/delta/drivers/input/touchscreen/ssd2092.c unchanged from
  gemini-nixos (vendor ssd20xx protocol, polled 10 ms, on glass on 6.6);
  Kconfig/Makefile delta; CONFIG_TOUCHSCREEN_SSD2092=m.
- DT: &i2c4 on (i2c4_pins_a, 400 kHz), touchscreen@53 with CTP_RST GPIO68,
  CTP_INT GPIO85, 1080x2160, inverted x and y (6.6 orientation).

Pre-flash check (TDDI: touch is the panel chip; rule 4/5):
- No DSI, DCS, init table or bias write. Touch side only, over i2c4:
  CTP_RST pulse (high 10 ms, low 20 ms, high), DS handshake (vendor
  ds_init_code eflash-config writes 0xE003=7 / 0xE000=0x48, clear INT,
  CPU unstall), touch mode 0, then polled point reads. Same sequence the
  6.6 driver ran at every boot on this unit with the display unaffected.
- First boot with ssd2092 blacklisted (device /etc/modprobe.d, removed
  after); modprobe by hand with the owner watching the glass. Stop at
  any flicker or colour fault (rmmod; way back d1-boot.img).
- Pass: probe "SSD2092 ready", input device, taps land under the finger
  in Plasma (orientation), display unchanged.
- t1 (67e03e5): PASS (owner on glass). modprobe by hand: DS boot status
  0x8000, ID words 2405 0002 2016 0504 1742, TMC 1080x2160 10 points,
  input "Solomon SSD2092 Touchscreen"; display unchanged; owner: "Touch
  works great" in Plasma (6.6 orientation, inverted x+y, correct under
  KWin Rotated90). Blacklist removed.
- Seen during the test: a lock-screen "Switch User" opened a second SDDM
  greeter on VT1 whose KWin could not open /dev/dri/card2 while the
  Plasma session held it ("No suitable DRM devices"); the greeter quit
  and left VT1's console showing. chvt 2 returned to the session. Open.

## 2026-12-04 sd1 (built, not flashed): slab debugging off

- LK adds `slub_debug=OFZPU slub_max_order=0` to the cmdline; on t1 every
  cache has sanity_checks/red_zone/poison/store_user = 1. perf on a
  300x `/bin/true` exec loop (7.6 ms per exec, mostly sys): ~10 % in
  stack-trace saving (find_stack, arch_stack_walk, stack_depot_save) and
  17.7 % in _raw_spin_unlock_irqrestore.
- sd1-boot.img = t1 kernel + DTB, EXTRA_CMDLINE=slub_debug=- (sha256
  75924fd2…). Test: login timeline vs t1 (KSplash 51.2 s, plasmashell
  62.7 s). Not flashed: the battery ran flat on USB first (no charger
  driver on 6.18), so ch1 goes first.
- Per-cluster loop on t1: cpu0 3.9 s, cpu4 2.7 s (ratio 1.43 = 897 vs
  1274 MHz, as expected).

## 2026-12-04 ch1: charger TI BQ25896 (i2c0 @0x6b), built

- kernel/delta/drivers/power/supply/bq25890_charger.c = 6.18 driver plus
  the gemini-nixos 6.6 delta (IRQ optional, voltage-derived
  bq25890-battery-N supply, OTG watchdog re-disable), keeping 6.18's
  REGCACHE_MAPLE and i2c id table. battery_supply defaults ON here (no
  MT6351 gauge driver on 6.18 yet).
- DT: &i2c0 on (i2c0_pins_a, 400 kHz), charger@6b with the 6.6 values
  (gemini-nixos f475d5f, measured on stock 3.18): ICHG 2.944 A, VREG
  4.400 V (stock 4.416), ITERM 128 mA, IPRECHG 128 mA, IR comp 80 mOhm /
  192 mV, Pump Express max 9.5 V, SYSVMIN 3.5 V, boost 4.998 V / 1.4 A.
  No OTG regulator node, no IRQ.
- CONFIG_CHARGER_BQ25890=m. Release 6.18.58-gemini-ch1 (KLOCAL=-ch1),
  ch1-boot.img sha256 695a6b3a….

Pre-flash check (new kernel config; charger = battery voltage/current):
- Writes only the BQ25896 over i2c0: REG_RST chip reset, I2C watchdog
  off, then ICHG/VREG/ITERM/IPRECHG/SYSVMIN/BOOSTV/BOOSTI/BOOSTF/EN_ILIM
  (0)/TREG (120 C)/BAT_COMP/VCLAMP, ADC continuous while online. Same
  driver path and values the 6.6 port ran at every boot on this unit.
- No PMIC, panel, display, watchdog, reset or key change; the build
  script's rule 4/5 refusals pass. maxcpus=8 kept.
- Install the ch1 module tree next to t1 (t1 stays the way back). First
  boot with bq25890_charger blacklisted; modprobe by hand, read the
  supplies, then remove the blacklist.
- Pass: probe without error; bq25890-charger-0 online and charging on a
  wall charger with REG values matching the DT; bq25890-battery-0
  capacity plausible; Plasma shows a battery; no new warnings.
- ch1 (15dd365) flashed 2026-12-04: modprobe by hand clean (no-IRQ path),
  values read back as the DT; blacklist removed. On Dragon's USB-A port
  and on a 5 V 3 A wall brick the chip reports VBUS_STAT = SDP (500 mA):
  stock disables BQ D+/D- detection and detects the type with the MT6351
  BC1.2 block (stock 3.18 pmic_chr_type_det.c, charging_hw_bq25890.c
  charging_sw_init, switch_charging.c:406-431; DCP input 3.2 A, ILIM pin
  on, VINDPM 4.5 V). Not ported (C1b). Idle desktop draws ~0.9 A at 4.9 V.
- Input limit steps on Dragon USB-A: 900 mA -> charge 0-50 mA; 1.2 A ->
  450 mA; 1.5 A -> 600-750 mA, link held (VBUS 4.7 V). Wall brick at 2.0 A:
  1.15 A into the cell (VINDPM active at 4.6 V).
- gemini-debian 211c263/9a76901: battery guard + 2.5 A rule from the 6.6
  image, UPower critical action Ignore. Guard restores 2.5 A after replug.
- BQ25896 battery ADC is blind on battery: unplugged at VBAT ~4.0 V,
  REG02 = 0x11, REG0E = 0x00 (2.304 V) for 40 s, every poll (6.6 saw it
  below ~3.56 V). The guard and the voltage-derived battery cannot see the
  battery off the charger; Plasma warns "low battery". Needs the MT6351
  AUXADC / fuel gauge (C2), as stock and the 6.6 port.

## 2026-12-04 c2: MT6351 fuel gauge (module), built

- kernel/delta/drivers/power/supply/mt6351-gauge.c unchanged from
  gemini-nixos (devices/planet-geminipda/kernel/modules/mt6351-gauge, on
  this unit since 2026-10-03); Kconfig/Makefile delta;
  CONFIG_GEMINI_MT6351_GAUGE=m. No DT node: finds the mt6797-pwrap device
  and uses its regmap (mtk-pmic-wrap.c devm_regmap_init).
- Register receipts, stock 3.18 mach/upmu_hw.h: FGADC_CON0 0x0CA4 (:721),
  CON1 0x0CA6 (:722), CON11 0x0CBA (:732), AUXADC_ADC0 0x0E00 (:793),
  ADC23 0x0E2E (:816), AUXADC_RQST0_SET 0x0E98 (:869), CHR_CON0 0x0F78
  (:981).
- Built with KLOCAL=-ch1: vmlinux code unchanged (only the IKCONFIG copy
  and build stamp differ), MODVERSIONS and module signing off, vermagic
  "6.18.58-gemini-ch1 SMP preempt mod_unload aarch64" = the flashed ch1.
  The module is loaded into the running ch1 kernel; no flash. The next
  boot image carries the config line.

Pre-flash check (no flash; first PMIC access by this module, rule 5):
- PMIC writes, the vendor driver's only ones: FGADC_CON0[15:8] read-latch
  handshake (FG_SW_READ_PRE, then FG_SW_CLEAR, then 0; never resets the
  counters) and AUXADC_RQST0_SET bit 0 (BATSNS conversion request).
  Everything else is reads: FGADC_CON1-6/11, AUXADC_ADC23, CHR_CON0.
- No rail, voltage, key, RTC, reset or watchdog register. No DT change; the
  build script's MT6351 refusals stay as they are.
- modprobe by hand with the owner told first; rmmod is the way back (the
  module holds no hardware state).
- Pass: mt6351-battery registered; voltage_now plausible on the charger and
  OFF it (the BQ25896 reads 2.304 V there); current_now sign flips on
  unplug; battery guard switches to gauge mode; Plasma shows one battery
  (bq25890_charger battery_supply=0).
