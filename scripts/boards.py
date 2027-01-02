#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-only
"""Validate the compiled handset trees and produce an Android v0 DT table."""
from pathlib import Path
import argparse
import shutil
import struct
import subprocess
import tempfile

PORT = Path(__file__).resolve().parents[1]
BOARDS = {"spes": 0x20022, "spesn": 0x30022, "spes-sm5602": 0x40022}
SOC = [518, 0x10000]
PMIC = [0x2D, 0, 0, 0]
PREFIX = "sm6225-xiaomi-"
HEADER = struct.Struct(">8I")


def require(condition, message):
    if not condition:
        raise ValueError(message)


def config(path):
    actual = set(path.read_text().splitlines())
    fragment = (PORT / "configs/spes.config").read_text().splitlines()
    expected = {line for line in fragment if line.startswith("CONFIG_")}
    expected.update("CONFIG_" + key + "=y" for key in (
        "ARM64", "QCOM_SCM", "ARM_SMMU_QCOM", "SCSI_UFSHCD_PLATFORM",
        "BLK_DEV_DM", "DM_VERITY", "DM_DEFAULT_KEY", "FS_ENCRYPTION", "EXT4_FS",
        "F2FS_FS", "EROFS_FS", "SECURITY_SELINUX", "USB_CONFIGFS_F_FS",
        "QCOM_PD_MAPPER", "QCOM_UBWC_CONFIG", "DRM_MSM_DSI_7NM_PHY",
        "QCOM_INLINE_CRYPTO_ENGINE", "SCSI_UFS_CRYPTO", "BLK_DEV_SD",
        "FS_ENCRYPTION_INLINE_CRYPT", "ANDROID_USB_CONFIGFS_UEVENT", "PSTORE_PMSG",
    ))
    missing = expected - actual
    require(not missing, "Missing resolved settings: " + ", ".join(sorted(missing)))
    print(f"Verified {len(expected)} resolved kernel settings")


def image(path):
    with path.open("rb") as f:
        header = f.read(64)
    require(header[56:60] == b"ARM\x64", "Missing arm64 Image magic")
    size, flags = struct.unpack_from("<QQ", header, 16)
    require(size > 0 and flags & 7 == 2, "Expected little-endian arm64 with 4K pages")
    print(f"Verified 4K arm64 Image, memory size {size} bytes")
    data = path.read_bytes()
    for variant in BOARDS:
        dtb = path.parent / "dts/qcom" / f"{PREFIX}{variant}.dtb"
        require(dtb.stat().st_size > 0 and dtb.read_bytes() in data,
                f"Missing or mismatched embedded tree for {variant}")
        print(f"Verified embedded {variant} DTB")


class Tree:
    def __init__(self, path):
        self.path = path

    def get(self, node, prop, kind="s"):
        return subprocess.check_output(
            ["fdtget", "-t", kind, self.path, node, prop], text=True
        ).strip()

    def expect(self, node, prop, value):
        if isinstance(value, list):
            actual = [int(v, 16) for v in self.get(node, prop, "x").split()]
        else:
            actual = self.get(node, prop)
        require(actual == value, f"{self.path.name} {node} {prop}: {actual!r} != {value!r}")

    def children(self, node):
        return set(subprocess.check_output(
            ["fdtget", "-l", self.path, node], text=True
        ).splitlines())

    def label(self, name):
        return self.get("/__symbols__", name)


def board_name(dt):
    # Strict IDs for generated standalone overlays and merged trees.
    dt.expect("/", "qcom,msm-id", SOC)
    dt.expect("/", "qcom,pmic-id", PMIC)
    ids = [int(v, 16) for v in dt.get("/", "qcom,board-id", "x").split()]
    for variant, board_id in BOARDS.items():
        if ids == [board_id, 0]:
            return variant
    raise ValueError(f"Unknown qcom,board-id {ids!r}. No overlay selected")


def host_tool(directory, libfdt=None):
    binary = Path(directory) / "spes-fdt"
    args = ["cc", "-O2", "-Wall", "-Werror", PORT / "scripts/spes-fdt.c"]
    if libfdt:
        files = ("fdt", "fdt_ro", "fdt_rw", "fdt_sw", "fdt_wip",
                 "fdt_addresses", "fdt_empty_tree", "fdt_strerror")
        args += ["-I", libfdt, *(libfdt / (name + ".c") for name in files)]
    else:
        args += ["-lfdt"]
    subprocess.run([*args, "-o", binary], check=True)
    return binary


def identify(path):
    with tempfile.TemporaryDirectory() as tmp:
        result = subprocess.run([host_tool(tmp), path], capture_output=True, text=True)
        require(result.returncode == 0, "Unrecognized DTB or conflicting hardware. No overlay selected")
        board_id = int(result.stdout, 16)
    names = {number: name for name, number in BOARDS.items()}
    require(board_id in names, "Unknown board ID")
    variant = names[board_id]
    print(f"{variant} (0x{board_id:05x})  {PREFIX}{variant}-board.dtbo")


def identity(dt, variant):
    require(board_name(dt) == variant, f"{dt.path.name}: wrong qcom,board-id for {variant}")
    dt.expect("/", "compatible", f"xiaomi,{variant} qcom,sm6225")


def check_board(dt, variant):
    identity(dt, variant)
    for name in ("ufs_mem_hc", "ufs_mem_phy", "usb", "usb_hsphy", "mdss",
                 "mdss_dsi0", "mdss_dsi0_phy", "qupv3_id_0", "i2c1", "i2c2",
                 "gpi_dma0", "sdhc_2", "pon_pwrkey", "pon_resin"):
        dt.expect(dt.label(name), "status", "okay")
    for processor, label in (("remoteproc_adsp", "adsp"), ("remoteproc_cdsp", "cdsp")):
        dsp = dt.label(processor)
        dt.expect(dsp, "status", "okay")
        rpc = dsp + "/glink-edge/fastrpc"
        dt.expect(rpc, "compatible", "qcom,fastrpc")
        dt.expect(rpc, "label", label)
        dt.expect(rpc, "qcom,glink-channels", "fastrpcglink-apps-dsp")
    dt.expect(dt.label("remoteproc_adsp") + "/glink-edge/apr", "compatible", "qcom,apr-v2")
    dt.expect("/firmware/android", "compatible", "android,firmware")
    dt.expect("/firmware/android", "boot_devices", "soc/4804000.ufshc")
    ufs = dt.label("ufs_mem_hc")
    require(ufs == "/soc/ufshc@4804000", f"{variant}: unexpected UFS platform path {ufs}")
    dt.expect("/soc", "ranges", [])
    dt.expect("/soc", "dma-ranges", [0, 0, 0, 0, 0x10, 0])
    dt.expect(ufs, "reg", [0, 0x4804000, 0, 0x3000, 0, 0x4810000, 0, 0x8000])
    dt.expect(ufs, "compatible", "qcom,sm6115-ufshc qcom,ufshc jedec,ufs-2.0")
    dwc = dt.label("usb_dwc3")
    require(dwc.endswith("/dwc3@4e00000"), f"{variant}: Android expects UDC 4e00000.dwc3")
    dt.expect(dwc, "compatible", "snps,dwc3")
    dt.expect(dwc, "reg", [0, 0x4e00000, 0, 0xcd00])
    dt.expect(dwc, "dr_mode", "peripheral")
    dt.expect("/reserved-memory/ramoops@5d000000", "reg", [0, 0x5d000000, 0, 0x400000])
    dt.expect("/reserved-memory/memory@56610000", "reg", [0, 0x56610000, 0, 0x5000])
    tlmm = int(dt.get(dt.label("tlmm"), "phandle", "x"), 16)
    panel = dt.label("mdss_dsi0") + "/panel@0"
    pmgpio = int(dt.get(dt.label("pm6125_gpios"), "phandle", "x"), 16)
    dt.expect(panel, "compatible", "xiaomi,38-0c")
    dt.expect(panel, "enable-gpios", [pmgpio, 9, 0])
    dt.expect(panel, "reset-gpios", [tlmm, 82, 1])
    touch = dt.label("i2c2") + "/touchscreen@38"
    dt.expect(touch, "compatible", "focaltech,ft3418")
    dt.expect(touch, "interrupts-extended", [tlmm, 80, 2])
    dt.expect(touch, "reset-gpios", [tlmm, 86, 1])
    dt.expect("/regulator-touch-avdd", "gpio", [tlmm, 98, 0])
    power = dt.label("i2c1")
    maxim = variant == "spes"
    gauge = "fuel-gauge@36" if maxim else "fuel-gauge@71"
    pump = "charger@65" if maxim else "charger@66"
    devices = {gauge, pump}
    devices.update({"pmic@66"} if maxim else {"charger@6a", "typec@4e"})
    require(dt.children(power) == devices, f"{variant}: unexpected power board")
    dt.expect(f"{power}/{gauge}", "compatible",
              "maxim,max77729-fuel-gauge" if maxim else "siliconmitus,sm5602")
    dt.expect(f"{power}/{gauge}", "reg", [0x36 if maxim else 0x71])
    dt.expect(f"{power}/{pump}", "compatible", "sc,sc8551-standalone")
    dt.expect(f"{power}/{pump}", "interrupts-extended", [tlmm, 84, 2])
    for dev in devices - {gauge}:
        dt.expect(f"{power}/{dev}", "reg", [int(dev.split("@")[1], 16)])
        dt.expect(f"{power}/{dev}", "status", "disabled")

    nfc = variant == "spesn"
    bus = dt.label("i2c4")
    dt.expect(bus, "status", "okay" if nfc else "disabled")
    dt.expect(dt.label("uart4"), "status", "disabled" if nfc else "okay")
    require(dt.children(bus) == ({"nfc@8"} if nfc else set()), f"{variant}: wrong NFC bus")
    if nfc:
        node = bus + "/nfc@8"
        dt.expect(bus, "clock-frequency", [400000])
        dt.expect(node, "reg", [8])
        dt.expect(node, "compatible", "st,st21nfc")
        dt.expect(node, "interrupts-extended", [tlmm, 70, 1])
        dt.expect(node, "irq-gpios", [tlmm, 70, 0])
        dt.expect(node, "reset-gpios", [tlmm, 69, 1])
        dt.expect(node, "clkreq-gpios", [tlmm, 71, 0])
    print(f"Verified {variant} (board 0x{BOARDS[variant]:05x})")


def table(blobs):
    # Same layout as mkdtboimg.py create --page_size=4096. Qualcomm ABL
    # matches properties inside the overlays. The six optional fields are 0.
    size = HEADER.size
    offset = size * (len(blobs) + 1)
    entries = bytearray()
    for blob in blobs:
        magic, length = struct.unpack_from(">II", blob)
        require(magic == 0xd00dfeed and length == len(blob), "Malformed overlay")
        entries += HEADER.pack(length, offset, 0, 0, 0, 0, 0, 0)
        offset += length
    header = HEADER.pack(0xd7b7ab1e, offset, size, size, len(blobs), size, 4096, 0)
    return header + entries + b"".join(blobs)


def package(source, dest):
    base = source / (PREFIX + "spes-common.dtb")
    Tree(base).expect("/", "qcom,board-id", [0, 0])
    Tree(base).expect("/", "qcom,msm-id", SOC)
    Tree(base).expect("/", "qcom,pmic-id", PMIC)
    overlays = [source / f"{PREFIX}{v}-board.dtbo" for v in BOARDS]
    merged = [source / f"{PREFIX}{v}.dtb" for v in BOARDS]
    data = table([p.read_bytes() for p in overlays])
    require(len(data) <= 25165824, "DTBO table exceeds the device partition")
    with tempfile.TemporaryDirectory() as tmp:
        # Exercise the exact payloads extracted from the finished table.
        for i, variant in enumerate(BOARDS):
            length, offset, *_ = HEADER.unpack_from(data, HEADER.size * (i + 1))
            overlay = Path(tmp) / f"{variant}.dtbo"
            overlay.write_bytes(data[offset:offset + length])
            identity(Tree(overlay), variant)
            output = Path(tmp) / f"{variant}.dtb"
            subprocess.run(["fdtoverlay", "-i", base, "-o", output, overlay], check=True)
            check_board(Tree(output), variant)
            # Different libfdt releases can serialize the same tree differently.
            if output.read_bytes() != merged[i].read_bytes():
                check_board(Tree(merged[i]), variant)

    dest.mkdir(exist_ok=True, parents=True)
    for path in [base, *overlays, *merged]:
        shutil.copyfile(path, dest / path.name)
    (dest / "dtbo.img").write_bytes(data)


if __name__ == "__main__":
    cli = argparse.ArgumentParser()
    sub = cli.add_subparsers(required=True)
    for function in (config, image, identify, package):
        cmd = sub.add_parser(function.__name__)
        cmd.set_defaults(function=function)
        cmd.add_argument("path", type=Path)
        if function is package:
            cmd.add_argument("dest", type=Path)
    args = cli.parse_args()
    try:
        args.function(args.path, *([args.dest] if args.function is package else []))
    except (OSError, ValueError, struct.error, subprocess.CalledProcessError) as exc:
        cli.error(str(exc))
