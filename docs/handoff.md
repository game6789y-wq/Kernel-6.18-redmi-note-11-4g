# Redmi Note 11 4G boot handoff

## What selects a board

The Android 17 Common Kernel build embeds the three merged trees in the ARM64 Image. The [standalone DTBs and embedded copies](../kernel/arch/arm64/boot/dts/qcom/spes.mk) use the same device tree sources and overlay rules. The build compares all three compiled DTBs with the bytes inside the uncompressed Image.

The [selector](../kernel/arch/arm64/kernel/spes/handoff.c) runs before the first Linux device tree scan. An already merged native tree takes the normal scan path after identity checks. A downstream `qcom,khaje` tree supplies the firmware data for one embedded tree. Other platforms such as QEMU virt use their own DTB.

| Target | ID | Enabled downstream power devices on SE1 | SE4 |
| --- | --- | --- | --- |
| `spes` | `0x20022` | MAX77729 at 0x66, SC8551 at 0x65 | UART |
| `spesn` | `0x30022` | SM5602 at 0x71, SC8551 at 0x66, BQ2589x at 0x6a, RT1711H at 0x4e | ST21NFC at 0x08, UART disabled |
| `spes-sm5602` | `0x40022` | Same SM5602 layout as `spesn` | UART |

The downstream [Khaje base](https://github.com/xiaomi-spes-devs/android_kernel_xiaomi_spes/blob/5483eeae1a9db2481f153cec72837c188cacfbc9/arch/arm64/boot/dts/vendor/qcom/khaje.dtsi) lists both 518 and 586. Applying its handset overlays can leave the root ID at zero and the PMIC ID absent. The selector accepts that exact SoC pair with the matching hardware. A lone 586, a contradictory nonzero board ID or a conflicting PMIC ID fails. The [downstream QUP definition](https://github.com/xiaomi-spes-devs/android_kernel_xiaomi_spes/blob/5483eeae1a9db2481f153cec72837c188cacfbc9/arch/arm64/boot/dts/vendor/qcom/bengal-qupv3.dtsi) leaves an empty I²C controller enabled on both UART variants. Only those downstream layouts allow it.

The native MAX77729 gauge has a separate address at 0x36. The native power paths leave charger programming disabled. On the NFC model the handoff blanks the shared ROM's SE4 early console and ttyMSM0 console selectors in `/chosen/bootargs`. It does not rewrite bootconfig, boot image headers or vendor ramdisks. Device builds must also keep SE4 console options out of those other inputs.

## What the handoff carries over

- The new live tree keeps firmware RAM banks and usable ranges, including 64-bit addresses, and checks the initrd against usable RAM.
- Fixed reservations and memory reservation entries survive. A partially overlapping fixed region fails the handoff. Duplicate identical ranges share one reservation. Dynamic downstream memory pools and drivers stay in the old tree.
- The downstream ramoops area is made writable by the pstore driver only when the firmware describes the matching address, sizes and mapping. An unrecognized layout leaves the area reserved without a ramoops binding.
- Boot arguments, initrd bounds and entropy pass to Linux. The firmware copy of the RNG seed is cleared after translation. Android gets the downstream UFS path `soc/4804000.ufshc` and the existing firmware vbmeta partition list if provided. Boot verification and image signing remain the responsibility of the device build.

## Android storage paths

The device [init script](https://github.com/xiaomi-spes-devs/android_device_xiaomi_spes/blob/27117e4be687dc2a5955999e7f017cadbb5654db/init/init.target.rc) creates `/dev/block/bootdevice` under the assumption that the platform parent is `soc`. The [fstab](https://github.com/xiaomi-spes-devs/android_device_xiaomi_spes/blob/27117e4be687dc2a5955999e7f017cadbb5654db/init/fstab.qcom) relies on that link. The parent has no register address, so [Linux uses its literal node name](https://github.com/aosp-mirror/kernel_common/blob/32ad3c73f56946fe24e5d5c8a52c197b171d0692/drivers/of/device.c). The DTS retains the name `soc` with identity address translation and keeps the 36-bit DMA window. The tests check the UFS controller path and the Android firmware property together.

A matching path alone does not establish access to encrypted userdata. The device fstab requires hardware-wrapped keys. Verify storage and key provisioning on a test device before attempting a data mount. Keep the Android encryption and verification settings intact.

## Reproduce on a Linux host

Run `./build.sh check` from the repository root for the synthetic regression suite. Each of the three variants is tested with both correct and incorrect targets, multi-bank memory, missing or mismatched hardware, malformed inputs and a conflicting reservation.

For a second run with compiled downstream inputs, point `DOWNSTREAM` at an existing checkout of [xiaomi-spes-devs/android_kernel_xiaomi_spes](https://github.com/xiaomi-spes-devs/android_kernel_xiaomi_spes/tree/5483eeae1a9db2481f153cec72837c188cacfbc9). The commands below create temporary files on the host. Use Bash with the build dependencies from the [README](../README.md).

```bash
set -euo pipefail
test "$(git -C "$DOWNSTREAM" rev-parse HEAD)" = 5483eeae1a9db2481f153cec72837c188cacfbc9
src=$(./build.sh prepare | sed -n 's/^Source tree: //p')
dist="dist/${src##*/linux-}/check"
work=$(mktemp -d)
trap 'rm -rf "$work"' EXIT
dts="$DOWNSTREAM/arch/arm64/boot/dts/vendor/qcom"
compile_dts() {
    cpp -nostdinc -undef -D__DTS__ -x assembler-with-cpp -I"$DOWNSTREAM/include" "$dts/$1" |
        dtc -q -@ -I dts -O dtb -o "$work/$2" -
}
compile_dts khaje.dts khaje.dtb
for board in spes spesn spes-sm5602; do
    compile_dts "$board-khaje-idp-nopmi-overlay.dts" "$board.dtbo"
    fdtoverlay -i "$work/khaje.dtb" -o "$work/$board-stock.dtb" "$work/$board.dtbo"
    python3 scripts/boards.py identify "$work/$board-stock.dtb"
done
python3 -B tests/handoff.py "$dist" --libfdt "$src/scripts/dtc/libfdt" --downstream "$work"
```

The test supplies synthetic bootloader fixups to the compiled downstream trees. The QEMU test boots the ARM64 kernel on virtual hardware and exercises simulated devices. These checks cannot establish bootloader acceptance, Android startup, real UFS I/O, charging, cellular service or NFC radio operation on a phone. Keep the original recovery path available and do not flash raw CI outputs.
