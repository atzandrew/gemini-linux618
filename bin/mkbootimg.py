#!/usr/bin/env python3
"""Pack an Android boot image, header v0, as the Gemini PDA's LK loads it.

LK (stock MediaTek, p22 `boot`) reads a v0 header with page size 2048 and
takes the DTB from the END of the kernel payload (it scans the last 2 MiB of
the kernel for the FDT magic and ignores any header DTB field), so the
kernel payload is Image.gz with the DTB appended.

Geometry defaults are the stock values (Planet debian_boot.img, 2019), except
the kernel address: 0x40200000 (2 MiB aligned) as the 6.6 port used, since
stock's 0x40080000 suits the 3.18 kernel's text offset only.

    mkbootimg.py --kernel Image.gz --dtb board.dtb --ramdisk rd.cpio.gz \
        --cmdline "..." -o boot.img
    mkbootimg.py --unpack boot.img DIR     # split an image (for checks)
"""
import argparse, hashlib, os, struct, sys

PAGE = 2048


def pad(b, page=PAGE):
    return b + b"\0" * ((-len(b)) % page)


def pack(kernel, ramdisk, cmdline, kernel_addr, ramdisk_addr, tags_addr,
         second_addr, name=b"", page=PAGE):
    if len(cmdline) > 511:
        sys.exit("cmdline longer than 511 bytes (v0 header limit)")
    sha = hashlib.sha1()
    for blob in (kernel, ramdisk, b""):
        sha.update(blob)
        sha.update(struct.pack("<I", len(blob)))
    hdr = struct.pack("<8s10I16s512s32s1024s", b"ANDROID!",
                      len(kernel), kernel_addr, len(ramdisk), ramdisk_addr,
                      0, second_addr, tags_addr, page, 0, 0,
                      name, cmdline, sha.digest(), b"")
    return pad(hdr, page) + pad(kernel, page) + pad(ramdisk, page)


def unpack(path, outdir):
    d = open(path, "rb").read()
    (magic, ks, ka, rs, ra, ss, sa, ta, ps, hv, osv, name, cmd, ident,
     xcmd) = struct.unpack_from("<8s10I16s512s32s1024s", d)
    assert magic == b"ANDROID!", "not an Android boot image"
    k_off = ps
    r_off = k_off + ks + (-ks % ps)
    os.makedirs(outdir, exist_ok=True)
    open(os.path.join(outdir, "kernel"), "wb").write(d[k_off:k_off + ks])
    open(os.path.join(outdir, "ramdisk"), "wb").write(d[r_off:r_off + rs])
    open(os.path.join(outdir, "cmdline"), "wb").write(cmd.rstrip(b"\0"))
    print(f"kernel {ks:#x}@{ka:#x} ramdisk {rs:#x}@{ra:#x} second {ss:#x}@{sa:#x} "
          f"tags@{ta:#x} page {ps} hdrver {hv} name {name.rstrip(bytes(1))!r}")


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--kernel")
    ap.add_argument("--dtb", help="appended to the kernel payload")
    ap.add_argument("--ramdisk")
    ap.add_argument("--cmdline", default="")
    ap.add_argument("--kernel-addr", type=lambda x: int(x, 0), default=0x40200000)
    ap.add_argument("--ramdisk-addr", type=lambda x: int(x, 0), default=0x45000000)
    ap.add_argument("--tags-addr", type=lambda x: int(x, 0), default=0x44000000)
    ap.add_argument("--second-addr", type=lambda x: int(x, 0), default=0x40f00000)
    ap.add_argument("-o", "--output")
    ap.add_argument("--unpack", nargs=2, metavar=("IMG", "DIR"))
    a = ap.parse_args()
    if a.unpack:
        unpack(*a.unpack)
        return
    if not (a.kernel and a.ramdisk and a.output):
        ap.error("--kernel, --ramdisk and -o are required")
    kernel = open(a.kernel, "rb").read()
    if a.dtb:
        kernel += open(a.dtb, "rb").read()
    img = pack(kernel, open(a.ramdisk, "rb").read(), a.cmdline.encode(),
               a.kernel_addr, a.ramdisk_addr, a.tags_addr, a.second_addr)
    open(a.output, "wb").write(img)


if __name__ == "__main__":
    main()
