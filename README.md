# Android Common 6.18 for Redmi Note 11 4G

Experimental ARM64 port for the Snapdragon 680 (SM6225, Khaje) Redmi Note 11 4G family. **Hardware boot and Android compatibility are unverified. Do not flash the raw outputs.** One kernel embeds all three merged board trees. It also supports the common DTB and a matching overlay provided by a loader.

| Handset | DT target | Qualcomm board ID | Fuel gauge | SC8551 (disabled) | SE4 |
| --- | --- | --- | --- | --- | --- |
| Global | `spes` | `0x20022 0` | MAX77729 | `0x65` | Debug UART |
| NFC | `spesn` | `0x30022 0` | SM5602 | `0x66` | ST21NFC over I²C |
| Global, later power board | `spes-sm5602` | `0x40022 0` | SM5602 | `0x66` | Debug UART |

These are the three handset overlays in the [Redmi downstream kernel](https://github.com/xiaomi-spes-devs/android_kernel_xiaomi_spes/tree/5483eeae1a9db2481f153cec72837c188cacfbc9/arch/arm64/boot/dts/vendor/qcom). All three specify MSM ID `518 0x10000` and PMIC ID `0x2d 0 0 0`. The product name alone cannot distinguish the two global boards. Other SoCs and unlisted revisions are outside the verified board map.

## Build

Use a Linux host with Git, Python 3, make, Clang, LLVM and LLD. One example for Ubuntu 24.04 or Debian 13 is

```sh
sudo apt-get update
sudo apt-get install -y bc bison build-essential clang-19 device-tree-compiler \
    flex git kmod libelf-dev libfdt-dev libssl-dev lld-19 llvm-19 python3 python3-yaml rsync zstd
export LLVM=-19
./build.sh check
./build.sh build
```

- `prepare` fetches [android17-6.18.68_r00](https://android.googlesource.com/kernel/common/+/32ad3c73f56946fe24e5d5c8a52c197b171d0692), verifies the commit, applies the [driver](patches/ack-6.18.patch) and [arm64 handoff](patches/boot.patch) patches and installs [the new sources](kernel) in an isolated Git worktree. It prints the complete kernel source path. Set `ACK_URL` to a local mirror containing that tag for offline builds.
- `check` resolves [the handset fragment](configs/spes.config) over the ACK ARM64 GKI config, checks required settings, compiles the changed driver objects, builds the device trees and verifies each overlay extracted from the Android DTBO table. It also runs the [firmware tests](tests/handoff.py) with the pinned kernel’s libfdt.
- `build` builds `Image.gz` and the matching modules, verifies the ARM64 header and all three embedded DTBs byte for byte, then stages checksums, `kernel.config`, `System.map`, `Module.symvers` and device trees. The default uses unversioned LLVM programs. Set `JOBS` to limit parallel compilation.

Outputs are under `dist/<source-id>/<mode>/`. Edit files in this repository, then rerun the build. Port changes create a new source directory under `.work/`. The GKI-derived configuration builds device drivers into the kernel, uses genksyms and omits Rust and debug info. This build has its own module ABI.

### ARM64 smoke test in CI and locally

After a full build, install `qemu-system-arm` on the build host and run `./tests/qemu/run.sh`. The test boots the packaged kernel on QEMU `virt` with a minimal ARM64 initramfs. It checks Binder device creation, the protocol version, nine driver registrations and panel argument parsing. A temporary, test-only I²C adapter binds the gauge and NFC clients copied from each compiled tree. It supplies fixed register values for voltage and capacity and exercises the Android NFC device interface using virtual GPIOs.

These tests do not emulate a Snapdragon SoC, the display hardware, NFC radio, firmware or the Android framework. The simulated bus module stays out of the distribution.

## Boot chain and validation

The [Redmi Android device configuration](https://github.com/xiaomi-spes-devs/android_device_xiaomi_spes/blob/lineage-24.0/BoardConfig.mk) uses boot header v3, a vendor boot image and a separate DTBO partition. The base `sm6225-xiaomi-spes-common.dtb` goes with the matching `dtbo.img` in a device build. Each merged `sm6225-xiaomi-<target>.dtb` is for inspection or a loader that accepts a complete tree. Applying another board overlay to a merged tree is unsupported.

With `CONFIG_XIAOMI_SPES_HANDOFF=y`, the [early arm64 selector](kernel/arch/arm64/kernel/spes/handoff.c) recognizes either a complete native board or a downstream Khaje tree. In the latter case, it selects the embedded DTB in RAM. A conflicting board, a bare common DTB or a failed Khaje handoff stops boot before peripheral probing. The kernel does not write the bootloader's DTB or DTBO partitions. See [how to reproduce the firmware tests](docs/handoff.md).

The board tests check the IDs, NFC/UART mux, battery bus, UFS, display, touch, GPIO assignments, USB mode and reserved regions. They cannot verify bootloader selection, GPIO electrical behavior or Android services. Before testing on hardware, identify the live board using a read-only dump from a known working system.

```sh
adb exec-out cat /sys/firmware/fdt > live.dtb
python3 scripts/boards.py identify live.dtb
```

The command compiles the same selector on the host with `cc` and `libfdt-dev`. It checks the SoC, power devices, touchscreen, UFS and SE4 routing along with the available IDs. A merged downstream tree can keep board ID zero and omit the overlay PMIC ID. The tool handles this case only when the hardware matches. It rejects raw overlays and ambiguous layouts. Access to the live tree depends on device permissions. Treat the dump as private because it can contain serial numbers and boot arguments.

The K7 38 0C display revision is independent of the board ID. The built-in panel driver selects the 0B sequence when the bootloader passes a matching `msm_drm.dsi_display0` panel name. Otherwise it defaults to 0A. For a confirmed 0B display with no bootloader panel argument, a device build can specify `panel_xiaomi_38_0c.revision_b=1`. Verify this selection before testing.

For each board ID, confirm bootloader memory fixups, early logs, UFS enumeration and recovery access before mounting partitions read-write. Verify the display on both K7 panel revisions, ten-point touch, PMIC keys, gauge readings and USB gadget enumeration. Test the ST HAL and tag reads only on the NFC board. Keep SE4 early console arguments off the NFC model.

## Read-only phone checks

With a complete extracted build directory, run the first command to verify the checksums, module release, kernel banner, built-in DTBs and Android DTBO table. Use the second with one already authorized Android phone to check the running kernel. The [diagnostic guide](docs/phone.md) explains the output and permissions.

```sh
python3 scripts/phone.py --dist /path/to/build
python3 scripts/phone.py --adb
```

## Bring-up limits

- The tree includes SM6225 clocks, TLMM, the QMP UFS PHY match, DPU 6.10, Adreno speed bins, a K7 38 0C panel driver, FT3418 touch support and board-specific battery telemetry. Panel timing and touch reporting still need hardware tests.
- The ST21NFC driver provides the Android character device, poll, transfers, reset and IRQ polarity operations. Recovery-mode firmware loading and secure-element control are outside its current interface.
- The read-only gauge driver reports terminal voltage, estimated open-circuit voltage, capacity and cycle count. Charger programming, Type-C PD and the charge pump stay disabled pending board-specific power and thermal validation. USB is peripheral-only. Do not rely on this build to charge the phone.
- APR, FastRPC, QDSP6 audio services and LPASS pin control are built in. DSP firmware, codec routing, sound card integration and vendor clients still require device work.
- Matching firmware, a compatible Android ramdisk, vendor modules and HALs are required. The original 4.19 modules cannot be reused. Camera, audio, fingerprint, sensors, suspend, cellular service and wireless connectivity still need integration or device validation. The build does not package or sign boot, vendor_boot or AVB images.

## Source credits

The Android kernel is pinned by commit in [build.sh](build.sh). The SM6225 SoC and clock sources, pin control, display support and parts of the board description are adapted from [sm6225-mainline at 2184aa03](https://gitlab.nura.eco/sm6225-mainline/kernels/linux-v.7.2.1-archived/-/tree/2184aa034996702753905703a666b08c7c640ec0), including work by Ivaylo Ivanov and SCOS100. The SoC-specific integration changes draw on that tree's clock, SMMU, UFS, GPU, UBWC and remote processor changes. Board routing, the NFC interface and gauge formats follow [xiaomi-spes-devs at 5483eeae](https://github.com/xiaomi-spes-devs/android_kernel_xiaomi_spes/tree/5483eeae1a9db2481f153cec72837c188cacfbc9). File-level SPDX identifiers and the kernel's licensing terms apply.
