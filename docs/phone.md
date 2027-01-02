# Read-only checks on Redmi Note 11 4G

Run these commands on the build host. The phone stays on its current slot. No command in this guide flashes or reboots it. The tool needs Python 3, a host C compiler, libfdt development headers and the device tree tools listed in the [build instructions](../README.md). Live checks also need ADB and an already authorized USB connection.

| Input | Command | What it checks |
| --- | --- | --- |
| Extracted build directory | `python3 scripts/phone.py --dist /path/to/build` | All files against the checksum list, the expected kernel and module release, the config, DTBO contents and all three embedded DTBs |
| Existing live FDT dump | `python3 scripts/phone.py --dtb live.dtb` | Board ID, the available firmware identifiers and the hardware layout |
| Phone running the port | `python3 scripts/phone.py --adb` | Live FDT, kernel release, Android boot status and device observations |
| Multiple ADB transports | `python3 scripts/phone.py --adb --serial SERIAL --dist /path/to/build` | The selected phone and a local build, including a release string comparison |

Use the directory that directly contains `SHA256SUMS` and `Image.gz`. Keep other files out of it. The checksums check consistency only. Matching a release string cannot prove which kernel commit is running or that vendor modules are compatible.

The tool reads `/sys/firmware/fdt` into a private temporary directory and removes it on normal exit. A stock ROM can block this read. The tool does not request root or change device permissions. Keep raw dumps private. The live script reads selected sysfs attributes and Android boot status without opening a radio, issuing I²C writes, changing charging limits or collecting logs. A device that cannot boot or expose ADB cannot be diagnosed this way.

## How to interpret the results

- Exit 0 means the requested checks passed. Offline checks alone say nothing about hardware boot.
- Exit 1 means a live observation differed from the expected state or could not be made. `CHECK` flags a mismatch and `UNKNOWN` indicates missing evidence. A permission restriction can hide a working peripheral.
- Exit 2 means the tool could not complete the requested checks. This includes an unrecognized board, missing input and inconsistent release files.

To validate each hardware revision, keep a separate record for `spes` (0x20022), `spesn` (0x30022) and `spes-sm5602` (0x40022). Check that `/dev/block/bootdevice` resolves to `/dev/block/platform/soc/4804000.ufshc` on the target ROM. Check for a nonempty SCSI disk under `/sys/devices/platform/soc/4804000.ufshc`, the correct SE1 gauge, touch input at SE2 address 0x38 and USB controller 4e00000.dwc3. Only the NFC board should expose ST21NFC. Panel selection 0A or 0B reports a driver setting. Inspect real display output and multi-touch separately. A registered NFC interface still requires an ST HAL and a real tag test.

Cycle count is a whole number. The MAX77729 register counts hundredths of a cycle and the SM5602 exposes a nine-bit count. The `voltage_ocv` value is the gauge's estimate in microvolts. See the pinned [MAX77729](https://github.com/xiaomi-spes-devs/android_kernel_xiaomi_spes/blob/5483eeae1a9db2481f153cec72837c188cacfbc9/drivers/power/supply/maxim/max77729_fuelgauge.c) and [SM5602](https://github.com/xiaomi-spes-devs/android_kernel_xiaomi_spes/blob/5483eeae1a9db2481f153cec72837c188cacfbc9/drivers/power/supply/syv/sm5602_fuelgauge.c) sources. The Maxim downstream driver overrides the board resistor factor. The port leaves calibrated current reporting and charger configuration out pending measurements.

The host tests run with `python3 -B tests/phone.py`. They create temporary sysfs fixtures for every variant, including a mismatched battery, missing NFC node, unrelated SCSI disk and incorrect USB name.
