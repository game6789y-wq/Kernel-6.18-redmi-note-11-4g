#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-only
"""Attach a simulated I2C bus to QEMU virt, using clients from each real DTB."""
from pathlib import Path
from shutil import copy
from subprocess import check_output, run
import sys


def get(dt, node, prop, kind="s"):
    return check_output(["fdtget", "-t", kind, dt, node, prop], text=True).strip()


def simulate(base, board):
    src = base / f"sm6225-xiaomi-{board}.dtb"
    out = Path(f"{board}-virt.dtb")
    copy("virt.dtb", out)

    def put(node, prop, *values, kind="x"):
        run(["fdtput", "-t", kind, out, node, prop, *values], check=True)

    def create(node):
        run(["fdtput", "-c", out, node], check=True)

    gpio = "/pl061@9030000"
    pin = get(out, gpio, "phandle", "x")
    put(gpio, "#interrupt-cells", "2")
    put(gpio, "interrupt-controller")
    create("/sim-i2c")
    put("/sim-i2c", "compatible", "test,spes-qemu-bus", kind="s")
    put("/sim-i2c", "#address-cells", "1")
    put("/sim-i2c", "#size-cells", "0")
    put("/", "test-board", board, kind="s")
    for label in ("i2c1", "i2c4"):
        bus = get(src, "/__symbols__", label)
        for name in check_output(["fdtget", "-l", src, bus], text=True).split():
            if not name.startswith(("fuel-gauge@", "nfc@")):
                continue
            orig = bus + "/" + name
            dst = "/sim-i2c/" + name
            create(dst)
            put(dst, "compatible", get(src, orig, "compatible"), kind="s")
            put(dst, "reg", get(src, orig, "reg", "x"))
            if name.startswith("nfc@"):
                # Keep polarity, but use the virtual PL061 instead of TLMM.
                for i, prop in enumerate(("irq-gpios", "reset-gpios", "clkreq-gpios")):
                    flags = get(src, orig, prop, "x").split()[-1]
                    put(dst, prop, pin, str(i), flags)
                flags = get(src, orig, "interrupts-extended", "x").split()[-1]
                put(dst, "interrupts-extended", pin, "0", flags)


if __name__ == "__main__":
    for variant in ("spes", "spes-sm5602", "spesn"):
        simulate(Path(sys.argv[1]), variant)
