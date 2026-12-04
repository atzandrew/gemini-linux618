#!/usr/bin/env bash
# Pack out/boot.img (for p22 `boot`): out/Image.gz with
# out/mt6797-planet-gemini.dtb appended (bin/build-kernel.sh) + a busybox
# initramfs from initramfs/ + the cmdline below, as an Android boot header
# v0 image in the stock geometry (bin/mkbootimg.py; it reproduces stock
# debian_boot.img and the 6.6 port's boot images byte for byte).
#
#   bin/build-boot-img.sh
#   EXTRA_CMDLINE=gemini.wdtest=1 OUTNAME=boot-wdtest.img bin/build-boot-img.sh
#
# BUSYBOX=/path/to/static/busybox overrides the host's /usr/bin/busybox
# (must be a static aarch64 binary).
set -euo pipefail

ROOT="$(cd "$(dirname "$0")/.." && pwd)"
OUT="$ROOT/out"
BUSYBOX="${BUSYBOX:-/usr/bin/busybox}"
DTB="$OUT/mt6797-planet-gemini.dtb"
DTC="$ROOT/build/obj/scripts/dtc/dtc"
KCONF="$ROOT/build/obj/.config"
# p22 `boot` is 16 MiB (gemini-nixos docs/boot-process.md §7). The image is
# padded to the full partition so nothing stale is left behind it.
BOOT_PART_SIZE=$((16 * 1024 * 1024))

# Header cmdline. LK adds its own arguments (docs/p0-findings.md).
#  - bootopt=... log_buf_len=4M: stock header cmdline, kept verbatim; LK
#    parses bootopt= itself.
#  - maxcpus=8 nokaslr: as the 6.6 port. Bringing up the A72 pair (cpu8/9)
#    without the vendor power-up sequence hard-freezes the board; LK needs
#    their DT nodes, so maxcpus=8 is what keeps them off (checked below).
#  - console=tty0 fbcon=rotate:3: LK's framebuffer is portrait, the device
#    is held landscape.
#  - *_ignore_unused: keep LK's display clocks, power and rails on.
#  - cpuidle.off=1: WFI only until a CPU idle test.
#  - panic=0 oops=panic: an oops becomes a panic and the kernel then halts.
#    Mainline's restart (WDT_SWRST only) leaves this board in a dead
#    "limbo" that only the 10 s power + side hold leaves (gemini-nixos
#    docs/power-states.md); a halted kernel stops feeding the watchdog,
#    whose expiry is an external reset that self-boots (AGENTS.md rule 5).
#  - pstore: ramoops is described in the DTB (stock region 0x44410000).
#  - g_ether.*: fixed MACs for the USB bring-up network (as the 6.6 port),
#    so the host sees the same interface on every boot.
CMDLINE="bootopt=64S3,32N2,64N2 log_buf_len=4M maxcpus=8 nokaslr console=tty0 fbcon=rotate:3 fbcon=font:TER16x32 consoleblank=0 clk_ignore_unused pd_ignore_unused regulator_ignore_unused cpuidle.off=1 loglevel=7 panic=0 oops=panic g_ether.dev_addr=42:00:15:19:82:01 g_ether.host_addr=42:00:15:19:82:00"
CMDLINE="$CMDLINE${EXTRA_CMDLINE:+ $EXTRA_CMDLINE}"
OUTNAME="${OUTNAME:-boot.img}"

file -L "$BUSYBOX" | grep -q "aarch64.*statically linked" \
	|| { echo "$BUSYBOX is not a static aarch64 binary" >&2; exit 1; }
[[ -f "$OUT/Image.gz" && -f "$DTB" && -f "$KCONF" ]] \
	|| { echo "run bin/build-kernel.sh first" >&2; exit 1; }

refuse() { echo "REFUSING ($1): see AGENTS.md rules 4 and 5" >&2; exit 1; }
DTS_TEXT="$("$DTC" -q -I dtb -O dts "$DTB")"
# Rule 5, strand risk: the PMIC is reached only through the wrapper's
# MT6351 child with its regulators subnode (CONSYS VCN LDOs, w1). No PMIC
# keys (power-key reset lives in TOP_RST_MISC 0x02b6), RTC, codec, other
# MT6351 functions or always-on/boot-on/voltage settings on its rails.
# The pwrap node's body (from its compatible line to its closing brace).
PWRAP_NODE="$(awk '/"mediatek,mt6797-pwrap"/{f=1; d=1; print; next}
	f{print; d+=gsub(/{/,"{"); d-=gsub(/}/,"}"); if (d<=0) exit}' <<<"$DTS_TEXT")"
grep -qE '"mediatek,mt6351-[a-z]+"' <<<"$DTS_TEXT" && refuse "MT6351 function node other than the regulator child"
grep -qE 'regulator-(always-on|boot-on|min-microvolt|max-microvolt)' <<<"$PWRAP_NODE" \
	&& refuse "MT6351 rail with always-on/boot-on/voltage set"
grep -qE 'mediatek,mt63[0-9]+-keys' <<<"$DTS_TEXT" && refuse "PMIC keys node in DTB"
# LK needs the A72 nodes (target_fdt_cpus); only maxcpus=8 keeps them off.
grep -q '"arm,cortex-a72"' <<<"$DTS_TEXT" && ! grep -qw 'maxcpus=8' <<<"$CMDLINE" \
	&& refuse "A72 CPU nodes in DTB without maxcpus=8"
grep -qE '^CONFIG_(KEYBOARD_MTK_PMIC|MFD_MT6397|RTC_DRV_MT6397)=' "$KCONF" \
	&& refuse "PMIC keys/MFD/RTC driver in kernel config"
# Rule 4, panel: no display pipeline, no panel, no bias regulator, and no
# system sleep (the panel must be powered off before any sleep, and the
# code that does that is not ported yet).
grep -qE '"(ti,tps65132|solomon,ssd2092|mediatek,mt6797-dsi)"' <<<"$DTS_TEXT" \
	&& refuse "panel, bias or DSI node in DTB"
grep -qE '^CONFIG_(DRM_MEDIATEK|REGULATOR_TPS65132|PHY_MTK_MIPI_DSI)=' "$KCONF" \
	&& refuse "display/bias driver in kernel config"
grep -qE '^CONFIG_SUSPEND=y' "$KCONF" && refuse "CONFIG_SUSPEND=y (no sleep before panel-off is ported)"
# I1a: M4U/SMI drivers without consumers. An "iommus" property switches a
# larb port to the M4U on its first runtime resume; for the display that
# needs the identity map of LK's framebuffer first (I2). Until then: none.
# I2a: exactly one consumer, OVL0 through gemini-ovl-m4u, and only with
# LK's buffers mapped 1:1 (iommu-addresses).
n_iommus=$(grep -cE '^\s*iommus\s*=' <<<"$DTS_TEXT" || true)
if [ "$n_iommus" -gt 0 ]; then
	[ "$n_iommus" -eq 1 ] || refuse "more than one iommus consumer in DTB"
	awk '/ovl@1400b000 \{/,/\};/' <<<"$DTS_TEXT" | grep -qE '^\s*iommus\s*=' \
		|| refuse "iommus outside the OVL0 node"
	grep -q 'planet,gemini-ovl-m4u' <<<"$DTS_TEXT" || refuse "OVL0 consumer without gemini-ovl-m4u"
	grep -qE '^\s*iommu-addresses\s*=' <<<"$DTS_TEXT" || refuse "iommus without LK's 1:1 map"
fi
# I1b: scpsys powers every domain on at probe and genpd may cut unused ones
# later; LK's scanout lives in MM, so the framebuffer must hold it.
if grep -qE '^CONFIG_MTK_SCPSYS=y' "$KCONF"; then
	grep -qE 'pd_ignore_unused' <<<"$CMDLINE" || refuse "scpsys on without pd_ignore_unused"
	awk '/framebuffer@7dfb0000 \{/,/\};/' <<<"$DTS_TEXT" | grep -q 'power-domains' \
		|| refuse "scpsys on but the framebuffer does not hold MM"
fi

RD="$(mktemp -d)"
trap 'rm -rf "$RD"' EXIT
mkdir -p "$RD"/{bin,dev,proc,sys,tmp}
cp "$BUSYBOX" "$RD/bin/busybox"
cp "$ROOT/initramfs/init" "$RD/init"
chmod 755 "$RD/init" "$RD/bin/busybox"
( cd "$RD" && find . | LC_ALL=C sort | cpio -o -H newc --owner=0:0 --quiet ) \
	| gzip -9n > "$OUT/initramfs.cpio.gz"

python3 -I "$ROOT/bin/mkbootimg.py" --kernel "$OUT/Image.gz" --dtb "$DTB" \
	--ramdisk "$OUT/initramfs.cpio.gz" --cmdline "$CMDLINE" -o "$OUT/$OUTNAME"
SIZE=$(stat -c %s "$OUT/$OUTNAME")
(( SIZE <= BOOT_PART_SIZE )) || { echo "$OUTNAME is $SIZE bytes, boot holds $BOOT_PART_SIZE" >&2; exit 1; }
truncate -s "$BOOT_PART_SIZE" "$OUT/$OUTNAME"

echo "busybox: $("$BUSYBOX" | head -1)"
echo "cmdline: $CMDLINE"
echo "$OUTNAME: $SIZE bytes used, padded to $BOOT_PART_SIZE"
sha256sum "$OUT/initramfs.cpio.gz" "$OUT/$OUTNAME"
