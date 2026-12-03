# What the 6.6 port had, and how it carries over

Source: gemini-nixos `devices/planet-geminipda/kernel/delta/` (2026-12-03).
545 files, ~229k lines of C. Nothing is copied wholesale. Each part is
either redone against mainline 6.18, ported as a small reviewed driver, or
kept as reference only.

| Area | 6.6 delta | Plan for 6.18 |
|---|---|---|
| Wi-Fi/BT | `drivers/misc/mediatek-connectivity/` (131 .c files, the bulk) | Do not carry. Follow the Cosmo's CONSYS approach (small driver + `hci_stp`), stock values from 3.18 |
| Display | `drivers/gpu/drm/tiny/geminipda-drm.c`, `video/fbdev/geminipda-fb.c`, mediatek DRM edits, SSD2092 panel | simpledrm first; then port geminipda-drm incl. **panel-pm** (`panel_suspend`) under the panel rule |
| Sleep | `mt6797-suspend` with `bias_check`, SPM | Port with `bias_check` before any suspend; facts in gemini-nixos `docs/spm-sleep.md` |
| PMIC | `mtk-pmic-wrap.c`, `mt6351-regulator.c`, `mt6351-keys.c`, `rtc-mt6351.c`, `sound/soc/codecs/mt6351.c` | Port, voltages checked against stock |
| CPU | `mt6797-cpuldo-regulator.c`, `mt6797-cl2-power.c`, `mediatek-cpufreq.c`, PSCI edits | Port; DA9214/VPROC facts in gemini-nixos `docs/cpu-dvfs.md` |
| Charger | `bq25890_charger.c` edits | Port the stock values (gemini-nixos `f475d5f`) |
| USB | `musb/mediatek.c`, `phy-mtk-tphy.c`, `typec/fusb301a.c` | Port |
| Input | `matrix_keypad.c`, `gpio-aw9523b.c`, `ssd2092.c` touch, `novatek-nt36xxx.c` | Port |
| Storage | `mtk-sd.c` | Check mainline first (HS200 notes: gemini-nixos `docs/emmc-hs200.md`) |
| Misc | `mtk_wdt.c`, `8250_mtk.c`, `i2c-mt65xx.c`, `mtk-scpsys.c`, `mtk-smi.c`, `power/reset/mt6797-power.c`, `nvmem/mtk-lk-devinfo.c`, `thermal` | Compare with Cosmo's versions; port only what mainline lacks |
| GPU | none | New: panfrost |
