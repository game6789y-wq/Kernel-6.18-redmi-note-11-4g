#!/system/bin/sh
# SPDX-License-Identifier: GPL-2.0-only
# Sent on stdin over adb. No files, device nodes or partitions are written.
# The optional root is for the host's simulated sysfs tests.
root=${1:-}
sys=$root/sys
read_value() {
    value=$(cat "$2" 2>/dev/null) || value=unknown
    printf '%s=%s\n' "$1" "$value"
}
has_path() {
    if [ -e "$2" ]; then
        echo "$1=yes"
    elif [ -x "${2%/*}" ]; then
        echo "$1=no"
    else
        echo "$1=unknown"
    fi
}

read_value release "$root/proc/sys/kernel/osrelease"
if [ -z "$root" ]; then
    printf 'android=%s\n' "$(getprop sys.boot_completed 2>/dev/null)"
else
    read_value android "$root/boot_completed"
fi
power=$sys/class/power_supply/battery
read_value capacity "$power/capacity"
read_value voltage "$power/voltage_now"
read_value present "$power/present"
read_value cycles "$power/cycle_count"
read_value ocv "$power/voltage_ocv"
read_value panel_b "$sys/module/panel_xiaomi_38_0c/parameters/revision_b"
has_path nfc_driver "$sys/class/misc/st21nfc"
has_path nfc_dev "$root/dev/st21nfc"
has_path usb "$sys/class/udc/4e00000.dwc3"
has_path ramoops "$sys/bus/platform/drivers/ramoops/5d000000.ramoops"
# Check the parent of the actual power_supply, not an unrelated I2C client.
case "$(readlink -f "$power/device" 2>/dev/null)" in
    */4a84000.i2c/*/*-0036) echo gauge=max77729 ;;
    */4a84000.i2c/*/*-0071) echo gauge=sm5602 ;;
    *) echo gauge=unknown ;;
esac

ufs=unknown
for disk in "$sys"/block/sd*; do
    case "$(readlink -f "$disk/device" 2>/dev/null)" in
        "$sys"/devices/platform/soc/4804000.ufshc/*)
            sectors=$(cat "$disk/size" 2>/dev/null) || continue
            if [ "$sectors" -gt 0 ] 2>/dev/null; then ufs=yes; break; fi ;;
    esac
done
echo "ufs=$ufs"

# The vendor fstab uses /dev/block/bootdevice/by-name for late mounts.
target=$(readlink -f "$root/dev/block/bootdevice" 2>/dev/null)
if [ ! -d "$target" ]; then
    echo bootdevice=unknown
elif [ "$target" = "$root/dev/block/platform/soc/4804000.ufshc" ]; then
    echo bootdevice=yes
else
    echo bootdevice=no
fi

touch=unknown
for event in "$sys"/class/input/event*; do
    case "$(readlink -f "$event/device" 2>/dev/null)" in
        */4a88000.i2c/*/*-0038/*) touch=yes; break ;;
    esac
done
echo "touch=$touch"

panel=unknown
for status in "$sys"/class/drm/card*-DSI-*/status; do
    state=$(cat "$status" 2>/dev/null) || continue
    case "$state" in
        connected) panel=yes; break ;;
        disconnected) panel=no ;;
    esac
done
echo "panel=$panel"
