#!/usr/bin/env bash
# SPDX-License-Identifier: GPL-2.0-only
# Run after ./build.sh build. No phone, root, network or disk image required.
set -euo pipefail
cd "$(dirname "$0")/../.."
export ARCH=arm64 LLVM=${LLVM:-1}
case "$LLVM" in
    1) cc=clang ;;
    -*) cc=clang$LLVM ;;
    */) cc=${LLVM}clang ;;
    *) echo "Unsupported LLVM setting" >&2; exit 2 ;;
esac
src=$(./build.sh prepare | sed -n 's/^Source tree: //p')
[[ -n $src ]]
id=${src##*/linux-}
out=$PWD/.work/out-$id
dist=$PWD/dist/$id/build
[[ -f $out/Module.symvers && -f $dist/Image.gz ]] ||
    { echo "Run ./build.sh build first" >&2; exit 1; }
tests=$PWD/tests/qemu
work=$(mktemp -d)
trap 'rm -rf "$work"' EXIT
cp "$tests"/{Makefile,spes_testbus.c} "$work/"
make -s -j"$(nproc)" -C "$src" O="$out" headers
make -s -C "$src" O="$out" M="$work" modules
gzip -dc "$dist/Image.gz" >"$work/Image"
cmp "$work/Image" "$out/arch/arm64/boot/Image"
"$cc" --target=aarch64-linux-gnu -nostdlib -nostdinc -fuse-ld=lld -static -Os \
    -I"$out/usr/include" -fno-builtin -fno-stack-protector -ffreestanding \
    -Wall -Werror -Wl,-e,_start -o "$work/init" "$tests/init.c"
cd "$work"
cat >archive.txt <<'LIST'
dir /dev 0755 0 0
dir /sys 0755 0 0
dir /binder 0755 0 0
nod /dev/console 0600 0 0 c 5 1
file /init init 0755 0 0
file /spes_testbus.ko spes_testbus.ko 0600 0 0
LIST
"$out/usr/gen_init_cpio" archive.txt >initramfs.cpio
qemu=(qemu-system-aarch64 -cpu cortex-a72 -accel tcg -smp 2 -m 1536
      -nographic -nodefaults -no-reboot -serial stdio)
"${qemu[@]}" -machine virt,gic-version=3,dumpdtb=virt.dtb
python3 "$tests/virtual_dt.py" "$dist"
for name in spes spesn spes-sm5602; do
    # Test two panel command lines and the default selection. A real panel
    # revision is independent of the board ID.
    case "$name" in
        spes) panel='msm_drm.dsi_display0=qcom,mdss_dsi_panel_k7_38_0c_0a_fhdp_video:config0' ;;
        spesn) panel='msm_drm.dsi_display0=qcom,mdss_dsi_panel_k7_38_0c_0b_fhdp_video:config0' ;;
        spes-sm5602) panel='' ;;
    esac
    timeout 180 "${qemu[@]}" -machine virt,gic-version=3 \
        -kernel Image -dtb "$name-virt.dtb" -initrd initramfs.cpio \
        -append "console=ttyAMA0,115200 earlycon=pl011,0x9000000 panic=2 rdinit=/init $panel" \
        >"$name.log" 2>&1 && grep -q 'SPES TEST: PASS - gauge' "$name.log" ||
        { tail -80 "$name.log"; exit 1; }
    grep -E 'Linux version|SPES TEST' "$name.log"
done
