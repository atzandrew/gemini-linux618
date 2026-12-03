#!/bin/bash
# Read-only data capture on the Gemini PDA running Planet's stock Debian
# (3.18.41 BSP). Runs as root on the device; writes a gzip tar to stdout.
#   ssh gemini@<ip> sudo bash -s < bin/stock-capture.sh > stock-cap.tgz
# Progress and errors go to stderr.
#
# Nothing is written to the hardware. The one sysfs write is the register
# address into mt-pmic/pmic_access, which the stock driver treats as a READ
# when the write is at most 5 bytes (store_pmic_access(),
# drivers/misc/mediatek/power/mt6797/pmic.c); longer input is a register
# WRITE, so every address is checked to be at most 4 hex digits and is
# written without a newline in a single printf.
set -u
OUT=$(mktemp -d /tmp/stockcap.XXXXXX)
log() { echo "[cap] $*" >&2; }
grab() { # grab <src> [name]: copy one file's contents if readable
	local n=${2:-$(echo "$1" | sed 's|^/||; s|/|__|g')}
	timeout 5 cat "$1" > "$OUT/$n" 2>/dev/null || rm -f "$OUT/$n"
}

log "dmesg first (PMIC reads below log three lines each)"
dmesg > "$OUT/dmesg-before.txt"
uname -a > "$OUT/uname.txt"
for f in /proc/cmdline /proc/iomem /proc/interrupts /proc/cpuinfo /proc/fb \
         /proc/meminfo /proc/version; do grab $f; done

log "device tree as handed over by LK"
[ -r /sys/firmware/fdt ] && cp /sys/firmware/fdt "$OUT/fdt.dtb"
tar -C /proc -chf "$OUT/proc-device-tree.tar" device-tree 2>/dev/null

log "framebuffer"
mkdir -p "$OUT/fb"
for f in /sys/class/graphics/fb*/*; do [ -f "$f" ] && grab "$f" "fb/$(echo "$f" | sed 's|/sys/class/graphics/||; s|/|__|g')"; done
command -v fbset >/dev/null && fbset -i > "$OUT/fbset.txt" 2>&1

log "GPU, cpufreq, regulators, eMMC, watchdog"
mkdir -p "$OUT/proc-vendor"
# Vendor /proc files are read from this allowlist ONLY: some stock read
# handlers act on read. Reading /proc/mtk_battery_cmd/current_cmd disables
# charging (current_cmd_read() sets cmd_discharging = 1,
# drivers/power/mediatek/battery_common.c); hit on 2026-12-03.
for f in /proc/gpufreq/gpufreq_opp_dump /proc/gpufreq/gpufreq_var_dump \
         /proc/gpufreq/gpufreq_state /proc/gpufreq/gpufreq_power_dump \
         /proc/cpufreq/cpufreq_freq /proc/cpufreq/cpufreq_volt \
         /proc/cpufreq/cpufreq_oppidx /proc/mali/frequency \
         /proc/mali/utilization /proc/wdk; do
	[ -f "$f" ] && grab "$f" "proc-vendor/$(echo "$f" | sed 's|^/proc/||; s|/|__|g')"
done
find /sys/devices -maxdepth 4 -iname '*mali*' > "$OUT/mali-paths.txt" 2>/dev/null
while read -r p; do
	for f in "$p"/*; do [ -f "$f" ] && grab "$f" "gpu__$(basename "$p")__$(basename "$f")"; done
done < "$OUT/mali-paths.txt"
for r in /sys/class/regulator/regulator.*; do
	printf '%s|%s|%s|%s|%s\n' "$(basename $r)" "$(cat $r/name 2>/dev/null)" \
		"$(cat $r/microvolts 2>/dev/null)" "$(cat $r/state 2>/dev/null)" \
		"$(cat $r/num_users 2>/dev/null)"
done > "$OUT/regulators.txt"
mkdir -p "$OUT/mmc"
for f in /sys/kernel/debug/mmc0/ios /sys/kernel/debug/mmc0/clock \
         /sys/kernel/debug/mmc0/mmc0:0001/ext_csd /sys/kernel/debug/mmc1/ios; do grab "$f" "mmc/$(echo "$f" | sed 's|/sys/kernel/debug/||; s|/|__|g')"; done
for f in /sys/class/mmc_host/mmc0/mmc0:0001/*; do [ -f "$f" ] && grab "$f" "mmc/$(basename "$f")"; done
grab /sys/kernel/debug/clk/clk_summary
grab /sys/kernel/debug/gpio

log "MT6351 register dump 0x0000-0x0FFE (read-only via pmic_access)"
PA=/sys/devices/platform/mt-pmic/pmic_access
if [ -w "$PA" ]; then
	for ((a = 0; a <= 0x0ffe; a += 2)); do
		s=$(printf '%x' $a)
		[ ${#s} -le 4 ] || { log "refusing address $s"; break; }
		printf '%s' "$s" > "$PA" || continue
		printf '0x%04x 0x%04x\n' $a "$(cat "$PA")"
	done > "$OUT/mt6351-regs.txt"
else
	log "no pmic_access, skipped"
fi

dmesg > "$OUT/dmesg-after.txt"
log "done: $(ls "$OUT" | wc -l) entries"
tar -C "$OUT" -czf - .
rm -rf "$OUT"
