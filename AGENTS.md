# AGENTS.md — gemini-linux618: mainline Linux 6.18 LTS on the Gemini PDA

Read this first, then `docs/p0-findings.md`, `docs/hardware-map.md`, `docs/old-port-inventory.md`
and `docs/session-log.md`.

Sister projects (same owner, same methods — reuse their code and lessons):
- `atzandrew/cosmo-linux618` — Cosmo Communicator (MT6771) on 6.18.
  **The template for this repo**: build scripts, boot-image checks, escape
  rules, simpledrm-first display, stock-first research.
- `atzandrew/astro-linux618` — Astro Slide 5G (MT6873) on 6.18, the most
  recent fresh start from the same template.
- `atzandrew/gemini-nixos` — the previous Gemini port (MT6797 on 6.6).
  **Reference only**: its docs hold the hardware facts (SPM sleep, panel
  power, charger, DVFS); its kernel delta is not the base of this repo.
  See `docs/old-port-inventory.md` for what is carried over and how.
- `atzandrew/gemini-debian` — Debian 13 + Plasma 6 rootfs builder.

## Why a fresh start (2026-12-03)

The 6.6 port grew as a 12 MB delta (545 files, ~229k lines of C), most of
it a vendor connectivity driver carried in bulk. Forward-porting that to
6.18 would carry the same foundation forward. This repo instead starts
from upstream 6.18 and adds each part on purpose, checked against stock,
as the Cosmo did. The 6.6 port's findings remain the reference.

## Status (2026-12-03)

Working on glass (each step in docs/session-log.md): LK boot with
simpledrm console (k1), both escapes seen (key reset, watchdog), USB
network shell (u1), eMMC at high speed (e1), Debian trixie root on
userdata (r1, gemini-debian DEVICE=gemini618), built-in keyboard (kb1),
PMIC wrapper + MT6351 CONSYS VCN regulators read-only (w1).
- `kernel/BASE` pins v6.18.58 (`2926d88bb7fc`), same as the Cosmo.
- Stock source: Planet/Gemian 3.18 BSP, `gemian/gemini-linux-kernel-3.18`
  (`8cfe659`), board = `aeon6797_6m_n_defconfig` + `aeon6797_6m_n.dts`
  + `mt6797.dtsi` + `aeon_gpio.dtsi`. Partial clone on the build host:
  `~/Build/ref/gemini-linux-kernel-3.18` (read with `git show HEAD:path`).

## Plan (order)

1. W2 CONSYS, all four functions (owner, 2026-12-03): Wi-Fi, Bluetooth,
   GPS and FM radio share one WMT core and power-on, so they are brought up
   together, each with its stock suspend/power-off path documented, before
   any sleep work. Base: cosmo-linux618's 6.18 vendor connectivity stack
   (already knows chip 0x0279) + an MT6797 platform file from stock 3.18
   (`common_main/mt6797/mtk_wcn_consys_hw.c`); MT6755 (same MT6351 PMIC)
   from the stock 4.4 tree as the structural template. Blobs and per-unit
   NVRAM are copied read-only from the unit's own Android `system`
   (`/vendor/firmware`) and `nvdata` partitions, as on the Cosmo.
2. I1 IOMMU, early and complete, before any display, video or camera
   work so none of it is redone: M4U (stock 0x10205000, SPI 156; mainline
   relatives mt6795-m4u / mt8173-m4u), SMI common + larbs, mmsys clocks,
   scpsys MM power domain (must not drop LK's display domain). CONSYS does
   not use the M4U (EMI direct), so the two blocks do not depend on each
   other.
3. Then: eMMC HS200/HS400, GPU (panfrost, Mali-T880), display, sleep
   (panel-off + bias_check first, rule 4), audio, BT.

## Rules (inherited from cosmo-linux618 and gemini-nixos)

1. **Base + file-tree delta, no patch files.** Upstream pinned in
   `kernel/BASE`; changed/added kernel files live whole under
   `kernel/delta/` at their kernel-relative path; config fragment in
   `kernel/config/gemini.config`.
2. **Stock first.** Every hardware value (register, voltage, GPIO, timing)
   comes from the stock 3.18 source or stock DTS, with a `file:line`
   receipt, or from a gemini-nixos doc that has one.
3. **Record before you forget.** Every fact with a date and a receipt;
   every session in `docs/session-log.md`; every flash logs kernel release
   and image sha256.
4. **Panel rule (CORE).** The panel is a Solomon SSD2092 TDDI, set up by
   LK. A badly initialised panel flickers and can burn the LCD matrix
   (seen 2026-09-04); a panel left biased in sleep burns it too (six
   times, 2026-10).
   - First boots use LK's framebuffer through simpledrm. No mediatek DSI
     or display pipeline, no panel init, no `tps65132`/bias regulator.
   - **Never suspend with the LCD bias on** (GPIO60 ENP / GPIO251 ENN
     high). No suspend at all until the gemini-nixos panel power-off
     (`panel_suspend`) and the `bias_check` guard have been ported.
   - Any panel write (DCS, init table, bias GPIOs) needs the owner
     present for the first test, one OK per write, and a stop at the first
     flicker or colour fault.
   - The framebuffer is not the panel state; judge the glass by eye.
5. **Never flash an image that can strand the device.** Every
   experimental image needs two escapes that have been **seen to fire**
   (power-key long-press reset and a watchdog reset). Changes touching
   PMIC keys, watchdog, reset path, display/panel or a new kernel config
   need an explicit yes to a written pre-flash check.
6. **Flashing.** Build here; flash from the flashing host with mtkclient
   into p22 `boot`; the owner runs the mtk command. The way back is the
   last known-good 6.6 boot image, or a fresh gemini-debian install.

## Open questions blocking first boot (P0)

Stock capture 2026-12-03 answered most of these (`docs/p0-findings.md`).

1. ~~Boot handover~~ LK patches `/memory`, `/reserved-memory`, cmdline
   (answered). Still open: whether LK accepts our DTB unchanged in format
   (6.6 port says yes: header v0, Image.gz + appended DTB).
2. ~~Framebuffer~~ 1080x2160, stride 4352, 32 bpp, base 0x7dfb0000 under
   our DT (atag read on u1, 2026-12-03).
3. ~~Power-key reset~~ seen to fire on k1 (2026-12-03): power + side-key
   hold resets the board. `TOP_RST_MISC` 0x02b6 = 0x1201 as left by the
   boot chain; no 6.18 driver may change it without a new check.
4. Watchdog: **LK leaves it armed** (gemini-nixos session-log
   2026-09-10e: with mtk_wdt unbound the board reset ~20 s into boot; an
   older note saying "disarmed" is wrong). Mainline mtk_wdt keeps it fed;
   init takes `/dev/watchdog` over.
   A watchdog reset (EXRST with auto-restart) self-boots the board
   (gemini-nixos `docs/power-states.md`, field-verified 2026-08-31).
   Plain TOPRGU/PSCI reboot powers it off instead.
5. Console: UART0 921600 exists in the cmdline; no pads known yet.
   Framebuffer + ramoops otherwise.

## Where things live

| Path | What |
|---|---|
| `kernel/BASE` | upstream pin |
| `kernel/delta/` | changed/added kernel files, kernel-relative |
| `kernel/config/gemini.config` | config fragment over arm64 defconfig |
| `bin/` | build and device scripts (to port from cosmo-linux618) |
| `docs/hardware-map.md` | SoC/board map and mainline status |
| `docs/old-port-inventory.md` | what the 6.6 port had and how it carries over |
| `docs/session-log.md` | dated log of every session |
