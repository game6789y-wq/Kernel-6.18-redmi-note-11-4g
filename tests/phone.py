#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-only
"""Exercise the same read-only sysfs queries used by the on-device checker."""
from pathlib import Path
import subprocess
import sys
import tempfile
import unittest

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / "scripts"))
import phone


class PhoneTests(unittest.TestCase):
    def setUp(self):
        tmp = tempfile.TemporaryDirectory()
        self.addCleanup(tmp.cleanup)
        self.root = Path(tmp.name)

    def file(self, path, data=""):
        dest = self.root / path
        dest.parent.mkdir(parents=True, exist_ok=True)
        dest.write_text(data + "\n")

    def device(self, path, target):
        dest = self.root / path / "device"
        real = self.root / "sys/devices/platform/soc" / target
        real.mkdir(parents=True, exist_ok=True)
        dest.parent.mkdir(parents=True, exist_ok=True)
        dest.symlink_to(real, target_is_directory=True)

    def populate(self, variant):
        maxim = variant == "spes"
        self.file("boot_completed", "1")
        self.file("proc/sys/kernel/osrelease", phone.RELEASE + "+")
        self.file("sys/module/panel_xiaomi_38_0c/parameters/revision_b", "Y")
        self.file("sys/class/udc/4e00000.dwc3")
        self.file("sys/class/drm/card0-DSI-1/status", "connected")
        self.file("sys/block/sda/size", "4096")
        self.device("sys/block/sda", "4804000.ufshc/host0/target0:0:0/0:0:0:0")
        self.device("sys/class/input/event3", "4a88000.i2c/i2c-2/2-0038/input/input3")
        power = "sys/class/power_supply/battery"
        self.device(power, "4a84000.i2c/i2c-1/1-" + ("0036" if maxim else "0071"))
        for prop, value in (("voltage_now", "4070000"), ("present", "1"), ("capacity", "70"),
                            ("cycle_count", "125"), ("voltage_ocv", "4100000")):
            self.file(f"{power}/{prop}", value)
        (self.root / "sys/class/misc").mkdir(parents=True, exist_ok=True)
        (self.root / "dev").mkdir(exist_ok=True)
        controller = self.root / "dev/block/platform/soc/4804000.ufshc"
        controller.mkdir(parents=True)
        (self.root / "dev/block/bootdevice").symlink_to(controller, target_is_directory=True)
        if variant == "spesn":
            self.file("sys/class/misc/st21nfc")
            self.file("dev/st21nfc")

    def report(self):
        text = subprocess.check_output(["sh", phone.HERE / "read-phone.sh", self.root], text=True)
        return dict(line.split("=", 1) for line in text.splitlines())

    def test_global_max(self):
        self.populate("spes")
        self.assertEqual({s for _, s in phone.evaluate("spes", self.report())}, {"PASS"})

    def test_nfc(self):
        self.populate("spesn")
        report = self.report()
        self.assertEqual({s for _, s in phone.evaluate("spesn", report)}, {"PASS"})
        (self.root / "dev/st21nfc").unlink()
        self.assertIn("CHECK", [s for _, s in phone.evaluate("spesn", self.report())])

    def test_global_sm(self):
        self.populate("spes-sm5602")
        report = self.report()
        self.assertEqual({s for _, s in phone.evaluate("spes-sm5602", report)}, {"PASS"})
        self.assertIn("CHECK", [s for _, s in phone.evaluate("spes", report)])
        self.assertIn("CHECK", [s for _, s in phone.evaluate("spesn", report)])

    def test_incomplete_and_wrong_reports(self):
        self.populate("spesn")
        report = self.report()
        for key, bad in (("release", "4.19"), ("capacity", "101"), ("present", "0"),
                         ("android", "0"), ("gauge", "max77729"), ("panel", "no"),
                         ("cycles", "512"), ("voltage", "0"), ("ocv", "-12")):
            self.assertIn("CHECK", [s for _, s in phone.evaluate("spesn", {**report, key: bad})])
        missing = phone.evaluate("spesn", {})
        self.assertTrue(missing and all(s == "UNKNOWN" for _, s in missing))

    def test_android_bootdevice(self):
        self.populate("spesn")
        link = self.root / "dev/block/bootdevice"
        link.unlink()
        self.assertEqual(self.report()["bootdevice"], "unknown")
        link.symlink_to(self.root / "dev/block/platform", target_is_directory=True)
        self.assertEqual(self.report()["bootdevice"], "no")

    def test_ufs_android_platform_path(self):
        self.populate("spes")
        disk = self.root / "sys/block/sda/device"
        wrong = self.root / "sys/devices/platform/soc@0/4804000.ufshc/host0"
        wrong.mkdir(parents=True)
        disk.unlink()
        disk.symlink_to(wrong, target_is_directory=True)
        self.assertEqual(self.report()["ufs"], "unknown")

    def test_other_disk_and_usb_name(self):
        self.populate("spes")
        (self.root / "sys/block/sda/device").unlink()
        self.device("sys/block/sda", "usb/host1/target1:1:0/1:1:0:0")
        (self.root / "sys/class/udc/4e00000.dwc3").unlink()
        self.file("sys/class/udc/4e00000.usb")
        report = self.report()
        self.assertEqual(report["ufs"], "unknown")
        self.assertEqual(report["usb"], "no")


if __name__ == "__main__":
    unittest.main()
