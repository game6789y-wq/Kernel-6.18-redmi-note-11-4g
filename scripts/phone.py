#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-only
"""Read-only board identification, release checks and post-boot observations."""
import argparse
import gzip
import hashlib
from pathlib import Path
import re
import struct
import subprocess
import sys
import tempfile
import zlib

import boards

HERE = Path(__file__).resolve().parent
RELEASE = "6.18.68-spes"
ACK = "32ad3c73f56946fe24e5d5c8a52c197b171d0692"
LIMIT = 2 * 1024 * 1024


def board(path, tmp):
    if path.stat().st_size > LIMIT:
        raise ValueError("Live DTB exceeds the 2 MiB arm64 limit")
    tool = boards.host_tool(tmp)
    result = subprocess.run([tool, path], capture_output=True)
    if result.returncode:
        raise ValueError("Cannot identify this tree. Check permissions, wiring and firmware IDs")
    number = int(result.stdout, 16)
    names = {n: k for k, n in boards.BOARDS.items()}
    boards.require(number in names, "Board is outside the supported set")
    return names[number]


def verify_dist(dist, tmp):
    """Validate local build outputs without following manifest paths or executing supplied code."""
    manifest = {}
    for line in (dist / "SHA256SUMS").read_text().splitlines():
        match = re.fullmatch(r"([0-9a-f]{64})  \./(.+)", line)
        boards.require(match, "Invalid SHA256SUMS entry")
        digest, name = match.groups()
        boards.require(name not in manifest, "Duplicate checksum entry")
        manifest[name] = digest
    actual = {}
    for f in dist.rglob("*"):
        boards.require(not f.is_symlink(), "Unexpected symlink in release directory")
        boards.require(f.is_file() or f.is_dir(), "Unexpected special file in build directory")
        if f.is_file() and f != dist / "SHA256SUMS":
            actual[f.relative_to(dist).as_posix()] = hashlib.sha256(f.read_bytes()).hexdigest()
    boards.require(actual == manifest, "Missing, additional or modified release files")
    required = {"Image.gz", "dtbo.img", "kernel.config", "System.map", "Module.symvers", "ACK_COMMIT"}
    boards.require(required <= actual.keys(), "Incomplete build directory")
    boards.require((dist / "ACK_COMMIT").read_text().strip() == ACK, "Unexpected ACK commit")
    releases = {p.split("/")[2] for p in actual if p.startswith("lib/modules/") and p.endswith(".ko")}
    boards.require(len(releases) == 1 and releases <= {RELEASE, RELEASE + "+"},
                   "Missing modules or inconsistent release directories")
    boards.config(dist / "kernel.config")
    # Reapply each packaged overlay and check actual hardware bindings via libfdt.
    boot = tmp / "boot"
    dts = boot / "dts/qcom"
    boards.package(dist, dts)
    boards.require((dist / "dtbo.img").read_bytes() == (dts / "dtbo.img").read_bytes(),
                   "Android DTBO table differs from the packaged overlays")
    with gzip.open(dist / "Image.gz", "rb") as f:
        image = f.read(128 * 1024 * 1024 + 1)
    boards.require(len(image) <= 128 * 1024 * 1024, "Unexpectedly large kernel")
    version = releases.pop()
    boards.require(b"Linux version " + version.encode() + b" " in image,
                   "Kernel banner and module tree differ")
    (boot / "Image").write_bytes(image)
    boards.image(boot / "Image")
    print(f"PASS  release consistency for {version}, {len(actual)} files")
    return version


def evaluate(variant, stats, expected_release=None):
    """Only accept a complete runtime report. Missing evidence remains unknown."""
    nfc = "yes" if variant == "spesn" else "no"
    gauge = "max77729" if variant == "spes" else "sm5602"
    results = []

    def check(key, label, accepted):
        value = stats.get(key)
        if value in (None, "", "unknown"):
            state = "UNKNOWN"
        else:
            state = "PASS" if accepted(value) else "CHECK"
        results.append((label, state))

    check("release", "Kernel release", lambda v: v == expected_release if expected_release
          else v in (RELEASE, RELEASE + "+"))
    check("android", "Android reports boot complete", lambda v: v == "1")
    check("ufs", "Nonempty SCSI disk under soc/4804000.ufshc", lambda v: v == "yes")
    check("bootdevice", "Android bootdevice resolves to the UFS controller", lambda v: v == "yes")
    check("gauge", f"Battery bound to {gauge}", lambda v: v == gauge)
    check("present", "Battery present", lambda v: v == "1")
    check("capacity", "Capacity returned in percent", lambda v: v.isdigit() and 0 <= int(v) <= 100)
    check("voltage", "Voltage returned in microvolts", lambda v: v.isdigit() and int(v) > 0)
    check("cycles", "Cycle count returned", lambda v: v.isdigit() and
          0 <= int(v) <= (655 if variant == "spes" else 511))
    check("ocv", "Open-circuit voltage returned", lambda v: v.isdigit() and int(v) > 0)
    check("nfc_driver", f"ST21NFC misc registration expected {nfc}", lambda v: v == nfc)
    check("nfc_dev", f"ST21NFC device node expected {nfc}", lambda v: v == nfc)
    check("touch", "Touch input on SE2 at 0x38", lambda v: v == "yes")
    check("panel", "DSI connector reports connected", lambda v: v == "yes")
    check("panel_b", "Panel selection readable", lambda v: v in ("Y", "N"))
    check("usb", "USB gadget controller registered", lambda v: v == "yes")
    return results


def device_read(adb, args, data=None):
    reply = subprocess.run([*adb, *args], input=data, capture_output=True, timeout=25)
    if reply.returncode:
        raise ValueError("ADB read failed. Check authorization, device selection and permissions")
    return reply.stdout


def main():
    cli = argparse.ArgumentParser(description=__doc__)
    modes = cli.add_mutually_exclusive_group()
    modes.add_argument("--adb", action="store_true", help="read a connected, already authorized phone")
    modes.add_argument("--dtb", type=Path, help="identify a local raw live DTB")
    cli.add_argument("--serial", help="select one ADB transport")
    cli.add_argument("--dist", type=Path, help="check a complete build directory")
    args = cli.parse_args()
    if not (args.dist or args.adb or args.dtb) or (args.serial and not args.adb):
        cli.error("Specify --adb, --dtb or --dist. Use --serial only with --adb")
    try:
        with tempfile.TemporaryDirectory() as work:
            tmp = Path(work)
            release = verify_dist(args.dist, tmp) if args.dist else None
            if args.adb:
                adb = ["adb"] + (["-s", args.serial] if args.serial else [])
                data = device_read(adb, ["exec-out", "cat", "/sys/firmware/fdt"])
                boards.require(len(data) <= LIMIT, "Invalid size for the live DTB")
                args.dtb = tmp / "live.dtb"
                args.dtb.write_bytes(data)
            if args.dtb:
                variant = board(args.dtb, tmp)
                print(f"Board {variant} (0x{boards.BOARDS[variant]:05x})")
            if not args.adb:
                print("Offline checks only. No phone boot or peripherals tested.")
                return 0
            report = device_read(adb, ["shell", "sh", "-s"], (HERE / "read-phone.sh").read_bytes())
            stats = {}
            for line in report.decode("ascii", errors="replace").splitlines():
                key, sep, value = line.partition("=")
                boards.require(sep and key not in stats, "Incomplete or duplicate ADB response")
                stats[key] = value
            results = evaluate(variant, stats, release)
            for label, state in results:
                print(f"{state:7} {label}")
            print("Panel selection", {"Y": "0B", "N": "0A"}.get(stats.get("panel_b"), "unknown"))
            print("Ramoops bound", {"yes": "yes", "no": "no"}.get(stats.get("ramoops"), "unknown"))
            print("These observations do not verify charging, touch events, image output or NFC reads.")
            return 0 if all(state == "PASS" for _, state in results) else 1
    except (OSError, EOFError, ValueError, struct.error, zlib.error, subprocess.SubprocessError) as exc:
        print("Cannot complete read-only checks:", type(exc).__name__ if isinstance(
            exc, subprocess.SubprocessError) else str(exc), file=sys.stderr)
        return 2


if __name__ == "__main__":
    sys.exit(main())
