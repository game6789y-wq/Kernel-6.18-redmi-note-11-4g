#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-only
"""Run the kernel handoff on native DTBs and Khaje firmware trees."""
import argparse
from pathlib import Path
import struct
import subprocess
import sys
import tempfile

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / "scripts"))
from boards import BOARDS, PREFIX, Tree, host_tool, require


CMDLINE = ("androidboot.console=ttyMSM0 console=ttyMSM0,115200n8 "
           "earlycon=msm_geni_serial,0x4a90000 androidboot.slot_suffix=_a "
           "console=ttyMSM01 keep=\"one two\" bootconfig")
PARTS = "vbmeta,boot,system,vendor,dtbo"
POWER = "/soc/i2c@4a84000"
UART = "/soc/qcom,qup_uart@4a90000"
NFC = "/soc/i2c@4a90000"
TOUCH = "/soc/i2c@4a88000/touchscreen"
RAMOOPS = "/reserved-memory/ramoops@5d000000"


def fixture(name, path):
    # The stock base keeps both SoC pairs and a zero board ID. Its empty
    # SE4 I2C controller is enabled even when UART owns the pins.
    power = """
        max77729@66 { compatible = "maxim,max77729"; reg = <0x66>; };
        sc8551-charger@65 { compatible = "sc,sc8551-standalone"; reg = <0x65>; };
    """ if name == "spes" else """
        sm5602@71 { compatible = "sm,sm5602"; reg = <0x71>; };
        sc8551-charger@66 { compatible = "sc,sc8551-standalone"; reg = <0x66>; };
        bq2589x@6a { compatible = "ti,bq2589x-1"; reg = <0x6a>; };
        rt1711h@4e { compatible = "richtek,rt1711h"; reg = <0x4e>; };
    """
    nfc = 'st_st21nfc@8 { compatible = "st,st21nfc"; reg = <8>; };' if name == "spesn" else ""
    uart = "disabled" if nfc else "ok"
    source = """
/dts-v1/;
/memreserve/ 0x70700000 0x2000;
/ {
    compatible = "qcom,khaje";
    qcom,msm-id = <518 0x10000 586 0x10000>;
    qcom,board-id = <0 0>;
    #address-cells = <2>;
    #size-cells = <2>;
    chosen {};
    memory { device_type = "memory"; reg = <0 0 0 0>; };
    firmware {
        android {
            compatible = "android,firmware";
            vbmeta { compatible = "android,vbmeta"; parts = "vbmeta,boot,system,vendor,dtbo"; };
        };
    };
    reserved-memory {
        #address-cells = <2>;
        #size-cells = <2>;
        ranges;
        ramoops@5d000000 {
            compatible = "ramoops";
            reg = <0 0x5d000000 0 0x400000>;
            record-size = <0x80000>; pmsg-size = <0x200000>; console-size = <0x100000>;
        };
    };
    soc {
        ufshc@4804000 { status = "ok"; };
        i2c@4a84000 { status = "ok"; %s };
        i2c@4a88000 { touchscreen { compatible = "focaltech,fts"; reg = <0x38>; }; };
        i2c@4a90000 { status = "ok"; %s };
        qcom,qup_uart@4a90000 { status = "%s"; };
    };
};
""" % (power, nfc, uart)
    subprocess.run(["dtc", "-q", "-I", "dts", "-O", "dtb", "-o", path, "-"],
                   input=source, text=True, check=True)


def exercise(dist, tmp, libfdt, downstream):
    tool = host_tool(tmp, libfdt)
    src, out = tmp / "live.dtb", tmp / "translated.dtb"
    native = {v: dist / f"{PREFIX}{v}.dtb" for v in BOARDS}
    count = 0

    def put(node, prop, *values, kind="x"):
        subprocess.run(["fdtput", "-t", kind, src, node, prop, *map(str, values)], check=True)

    def create(node):
        subprocess.run(["fdtput", "-c", src, node], check=True)

    def check(board, ok):
        nonlocal count
        result = subprocess.run([tool, src, native[board]], capture_output=True)
        require(result.returncode == (0 if ok else 1), f"{name} -> {board}, expected {ok}, "
                f"got {result.returncode} {result.stderr!r}")
        count += 1
        if ok:
            out.write_bytes(result.stdout)
        else:
            require(not result.stdout, "Refused handoff produced data")

    for name, board_id in BOARDS.items():
        if downstream:
            src.write_bytes((downstream / f"{name}-stock.dtb").read_bytes())
        else:
            fixture(name, src)
        expected_id = f"{board_id:x}"
        for dt in (native[name], src):
            require(subprocess.check_output([tool, dt], text=True).strip() == expected_id,
                    f"{dt}: failed to identify {name}")
        put("/chosen", "bootargs", CMDLINE, kind="s")
        put("/chosen", "linux,initrd-start", "80000000")
        put("/chosen", "linux,initrd-end", 0, "81000000")
        put("/chosen", "rng-seed", "12345678", "abcdef01")
        put("/memory", "reg", 0, "40000000", 0, "c0000000")
        put("/memory", "linux,usable-memory", 0, "40000000", 0, "b0000000")
        create("/memory@100000000")
        put("/memory@100000000", "device_type", "memory", kind="s")
        put("/memory@100000000", "reg", 1, 0, 0, "40000000")
        extra = "/reserved-memory/test@70000000"
        create(extra)
        put(extra, "reg", 0, "70000000", 0, "4000")
        put(extra, "no-map")
        put(extra, "compatible", "test,never-copy", kind="s")
        good = src.read_bytes()
        for target in native:
            check(target, target == name)
        dt = Tree(out)
        dt.expect("/", "qcom,board-id", [board_id, 0])
        dt.expect("/firmware/android", "boot_devices", "soc@0/4804000.ufshc")
        dt.expect("/firmware/android/vbmeta", "parts", PARTS)
        dt.expect("/memory@40000000", "linux,usable-memory", [0, 0x40000000, 0, 0xb0000000])
        dt.expect("/memory@100000000", "reg", [1, 0, 0, 0x40000000])
        dt.expect("/chosen", "linux,initrd-start", [0x80000000])
        dt.expect("/chosen", "linux,initrd-end", [0, 0x81000000])
        dt.expect("/chosen", "rng-seed", [0x12345678, 0xabcdef01])
        dt.expect(RAMOOPS, "compatible", "ramoops")
        dt.expect("/reserved-memory/firmware@70000000", "no-map", [])
        require(b"test,never-copy" not in out.read_bytes(), "Imported a downstream driver")
        if not downstream:
            blob = out.read_bytes()
            offset, = struct.unpack_from(">I", blob, 16)
            require(struct.unpack_from(">QQ", blob, offset) == (0x70700000, 0x2000),
                    "Lost memreserve")
        expected = CMDLINE.split("androidboot.slot_suffix")[1]
        dt.expect("/chosen", "bootargs", "androidboot.slot_suffix" + expected
                  if name == "spesn" else CMDLINE)

        put("/", "qcom,msm-id", "206", "10000")
        put("/", "qcom,board-id", expected_id, 0)
        put("/", "qcom,pmic-id", "2d", 0, 0, 0)
        put("/chosen", "linux,initrd-start", 1, "8000000")
        put("/chosen", "linux,initrd-end", 1, "9000000")
        check(name, True)
        dt.expect("/chosen", "linux,initrd-start", [1, 0x8000000])

        for changes in [
            ("/", "qcom,msm-id", "24a", "10000"),
            ("/", "qcom,board-id", "50022", 0),
            ("/", "qcom,board-id", "30022" if name != "spesn" else "40022", 0),
            ("/", "qcom,pmic-id", "2e", 0, 0, 0),
            (TOUCH, "reg", "39"),
            ("/chosen", "linux,initrd-end", "7fffffff"),
            ("/memory", "linux,usable-memory", 0, "90000000", 0, "100000"),
            ("/memory", "reg", "ffffffff", "ffffffff", 0, 1),
            (extra, "reg", 0, "46001000", 0, "4000"),
        ]:
            src.write_bytes(good)
            put(*changes)
            check(name, False)
        for node, prop, value in [
            (POWER, "status", "disabled"), (UART, "status", "ok" if name == "spesn" else "disabled"),
            ("/firmware/android/vbmeta", "parts", "boot,,system"),
            ("/soc/ufshc@4804000", "status", "disabled"),
        ]:
            src.write_bytes(good)
            put(node, prop, value, kind="s")
            check(name, False)
        src.write_bytes(good)
        create(NFC + "/other@8")
        put(NFC + "/other@8", "compatible", "st,st21nfc", kind="s")
        put(NFC + "/other@8", "reg", 8)
        check(name, False)
        src.write_bytes(good)
        put(RAMOOPS, "console-size", 0)
        check(name, True)
        require("compatible" not in subprocess.check_output(["fdtget", "-p", out, RAMOOPS],
                                                           text=True).split(), "Unsafe ramoops")
        src.write_bytes(good[:64])
        check(name, False)
        print(f"PASS {name} Khaje and native tree validation")
    print(f"PASS {count} handoff cases including cross-board refusals")


if __name__ == "__main__":
    parser = argparse.ArgumentParser()
    parser.add_argument("dist", type=Path)
    parser.add_argument("--libfdt", type=Path)
    parser.add_argument("--downstream", type=Path, help="directory with <name>-stock.dtb trees")
    args = parser.parse_args()
    with tempfile.TemporaryDirectory() as work:
        exercise(args.dist, Path(work), args.libfdt, args.downstream)
