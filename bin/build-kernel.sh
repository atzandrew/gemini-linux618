#!/usr/bin/env bash
# Build the Gemini PDA kernel: pinned upstream base + file-tree delta +
# kernel/config/gemini_defconfig + config fragment (kernel/config/gemini.config).
#
#   bin/build-kernel.sh            # fetch base if needed, overlay delta, build
#   bin/build-kernel.sh dtbs       # just the DTB (quick check)
#
# Output: out/Image.gz, out/mt6797-planet-gemini.dtb,
# out/modroot/lib/modules/<release> (stripped modules)
# (bin/build-boot-img.sh appends the DTB to Image.gz, as LK expects).
set -euo pipefail

ROOT="$(cd "$(dirname "$0")/.." && pwd)"
source "$ROOT/kernel/BASE"

SRC="$ROOT/build/src"
OBJ="$ROOT/build/obj"
OUT="$ROOT/out"
DTB=mediatek/mt6797-planet-gemini.dtb
# Native gcc on an arm64 host (hydra); cross gcc elsewhere. Override with
# CROSS_COMPILE=... if needed.
if [[ "$(uname -m)" == aarch64 ]]; then
	CROSS_COMPILE="${CROSS_COMPILE-}"
else
	CROSS_COMPILE="${CROSS_COMPILE-aarch64-linux-gnu-}"
fi
JOBS="${JOBS:-$(nproc)}"
# LOCALVERSION= (set but empty) stops setlocalversion adding "-dirty": the
# delta always leaves the base tree modified. The release is
# <version>-gemini (CONFIG_LOCALVERSION in gemini.config) plus KLOCAL, if set.
# KLOCAL=-k1 gives a test kernel its own /lib/modules/<release> on the
# device, so the previous kernel and its modules stay a working way back.
# Commit the kernel is built from, taken now (the checkout may move during
# the build). Saved next to the modules: gemini-debian's image build reads it
# for build-info instead of asking git at image time.
KREV="$(git -C "$ROOT" rev-parse --short HEAD)"
[[ -z "$(git -C "$ROOT" status --porcelain --untracked-files=no)" ]] || KREV="$KREV +uncommitted changes"
MK=(make -C "$SRC" O="$OBJ" ARCH=arm64 CROSS_COMPILE="$CROSS_COMPILE" LOCALVERSION="${KLOCAL-}" -j"$JOBS")

fetch_base() {
	if [[ ! -d "$SRC/.git" ]]; then
		mkdir -p "$(dirname "$SRC")"
		git clone --depth 1 --branch "$BASE_TAG" "$BASE_URL" "$SRC"
	fi
	local head
	head="$(git -C "$SRC" rev-parse HEAD)"
	if [[ "$head" != "$BASE_COMMIT" ]]; then
		echo "base mismatch: $SRC is $head, kernel/BASE pins $BASE_COMMIT" >&2
		exit 1
	fi
	# Reset to pristine base so deleted delta files never linger.
	git -C "$SRC" reset -q --hard "$BASE_COMMIT"
	git -C "$SRC" clean -qfdx
}

apply_delta() {
	cp -a "$ROOT/kernel/delta/." "$SRC/"
	echo "delta applied: $(git -C "$SRC" status --short | wc -l) files differ from $BASE_TAG"
}

configure() {
	mkdir -p "$OBJ"
	# Base kernel/config/gemini_defconfig (the Cosmo's trimmed base), then
	# the Gemini fragment. Documented choices (including every =n that
	# keeps Linux away from the PMIC and the display) live in gemini.config.
	cp "$ROOT/kernel/config/gemini_defconfig" "$OBJ/.config"
	"${MK[@]}" olddefconfig
	# KFRAG=file adds a test-only fragment on top (e.g. trace.config for
	# a tracing kernel; pair it with KLOCAL=-tr1 for its own module tree).
	"$SRC/scripts/kconfig/merge_config.sh" -m -O "$OBJ" \
		"$OBJ/.config" "$ROOT/kernel/config/gemini.config" ${KFRAG:+"$KFRAG"}
	"${MK[@]}" olddefconfig
	# Fail loudly if the fragment asked for something Kconfig dropped.
	local missing=0
	while IFS= read -r line; do
		[[ "$line" =~ ^(#\ )?CONFIG_ ]] || continue
		grep -qxF "$line" "$OBJ/.config" && continue
		# "=n" is also met when Kconfig hides the symbol (a dependency is
		# off): then it must not be set to y or m anywhere.
		if [[ "$line" =~ ^#\ (CONFIG_[A-Z0-9_]+)\ is\ not\ set$ ]] \
			&& ! grep -qE "^${BASH_REMATCH[1]}=" "$OBJ/.config"; then
			continue
		fi
		echo "not applied: $line" >&2; missing=1
	done < <(sed 's/=n$/ is not set/; s/^\(CONFIG_[A-Z0-9_]*\) is not set$/# \1 is not set/' \
		"$ROOT/kernel/config/gemini.config")
	return $missing
}

fetch_base
apply_delta
configure

mkdir -p "$OUT"
if [[ "${1:-}" == "dtbs" ]]; then
	"${MK[@]}" W=1 "$DTB"
	cp "$OBJ/arch/arm64/boot/dts/$DTB" "$OUT/"
	exit 0
fi

"${MK[@]}" Image.gz "$DTB" modules
cp "$OBJ/arch/arm64/boot/Image.gz" "$OUT/"
cp "$OBJ/arch/arm64/boot/dts/$DTB" "$OUT/"
# Modules for a later root filesystem (out/modroot/lib/modules/<release>).
rm -rf "$OUT/modroot"
"${MK[@]}" INSTALL_MOD_PATH="$OUT/modroot" INSTALL_MOD_STRIP=1 modules_install >/dev/null
rm -f "$OUT"/modroot/lib/modules/*/build "$OUT"/modroot/lib/modules/*/source
echo "$KREV" > "$OUT/modroot/gemini-linux618-rev"
echo "modules: $(du -sh "$OUT/modroot" | cut -f1) in out/modroot"
echo "built $(cat "$OBJ/include/config/kernel.release")"
sha256sum "$OUT/Image.gz" "$OUT/$(basename "$DTB")"
