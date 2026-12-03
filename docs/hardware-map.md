# Hardware map — Gemini PDA (MT6797)

Sources: stock tree `gemian/gemini-linux-kernel-3.18` (`8cfe659`), mainline
v6.18.58 (`kernel/BASE`), and the 6.6 port's board DTS
(gemini-nixos `devices/planet-geminipda/kernel/delta/arch/arm64/boot/dts/
mediatek/mt6797-gemini-pda.dts`). Facts not yet seen on the device are
marked *(src)*.

## SoC: MT6797 (Helio X25/X27), mainline support is thin (2026-12-03)

Unlike the Cosmo (MT6771 ≈ MT8183) and Astro (MT6873 ≈ MT8192), the
MT6797 has no Chromebook sibling. Mainline has the SoC itself, but only a
small part of it:

- `mt6797.dtsi`: 26 addressed nodes, against 220 in the stock
  `mt6797.dtsi`. 25 of the 26 sit at the same address as in stock
  (`dt-addr-compare.py`, from astro-linux618); the one mainline-only node is
  `sysirq` at 0x10200620.
  Mainline covers: CPUs (4+4 A53, 2 A72), timer, GIC, topckgen, infracfg,
  pinctrl, scpsys, watchdog, apmixedsys, UART0–3, I2C, mmsys/imgsys/
  vdec/venc syscons.
- Drivers in mainline: clocks (`clk-mt6797*.c`), pinctrl
  (`pinctrl-mt6797.c`, 262 pins), scpsys power domains, audio AFE
  (`sound/soc/mediatek/mt6797/`, MT6351 machine driver).
- Not in mainline for MT6797: PMIC wrapper compatible, MT6351 PMIC
  regulators/keys/RTC, MMC compatible, USB, display, GPU node, thermal,
  cpufreq, SPM sleep, connectivity (Wi-Fi/BT). The 6.6 port added each of
  these; see `docs/old-port-inventory.md`.

## Board *(src, from the 6.6 port DTS unless noted)*

| Part | What | 6.6 port compatible |
|---|---|---|
| PMIC | MediaTek MT6351 (regulators, keys, RTC, audio codec) | `mediatek,mt6351*` |
| A72 cluster rail | Dialog DA9214 (I2C) | `dlg,da9214` |
| Other buck | Richtek RT5735 | `richtek,rt5735` |
| Charger | TI BQ25896 | `ti,bq25896` |
| USB-C | 2× onsemi FUSB301A; MUSB + MTU3 | `onsemi,fusb301a` |
| Panel | Solomon SSD2092 TDDI, DSI, set up by LK | `solomon,ssd2092` |
| LCD bias | TI TPS65132, GPIO60 ENP / GPIO251 ENN | `ti,tps65132` |
| Touch | SSD2092 touch (NT36772 also listed) | `solomon,ssd2092-touch` |
| Keyboard | GPIO matrix + AW9523B expander | `gpio-matrix-keypad`, `awinic,aw9523b` |
| GPU | Mali Midgard at 0x13040000, SPI 264 | **Mali-T880 MP4 r1p0** (read on stock 2026-12-03; stock DT says t860) |
| Storage | eMMC (msdc0, HS400 on stock), microSD | `mediatek,mt6797-mmc` |
| Wi-Fi/BT | CONNSYS (MT6797 combo) | `mediatek,mt6797-consys` |
| Console | UART0 at 921600 | `serial0:921600n8` |
| RAM | 4 GiB at 0x40000000 | |

GPU note: panfrost supports Midgard T860 and T880; the 6.6 port had no
GPU driver. This is the largest expected gain over the 6.6 port.
