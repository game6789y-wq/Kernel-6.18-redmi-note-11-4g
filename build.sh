#!/usr/bin/env bash
# SPDX-License-Identifier: GPL-2.0-only
set -euo pipefail
cd "$(dirname "$0")"
root=$PWD
tag=android17-6.18.68_r00
commit=32ad3c73f56946fe24e5d5c8a52c197b171d0692
upstream=${ACK_URL:-https://android.googlesource.com/kernel/common}
jobs=${JOBS:-$(nproc)}
export ARCH=arm64 LLVM=${LLVM:-1}
mode=${1:-build}
case "$mode" in
    prepare|check|build) ;;
    *) echo "Usage: $0 [prepare|check|build]" >&2; exit 2 ;;
esac
[[ "$jobs" =~ ^[1-9][0-9]*$ ]] || { echo 'Invalid JOBS' >&2; exit 2; }

# One immutable upstream object store. A changed port gets a separate
# worktree, so preparing a build never resets a developer's checkout.
mkdir -p .work
repo=$root/.work/ack.git
if [[ ! -d "$repo" ]]; then
    git init --quiet --bare "$repo"
fi
if ! git -C "$repo" cat-file -e "$commit^{commit}" 2>/dev/null; then
    git -C "$repo" fetch --no-tags --depth=1 "$upstream" "refs/tags/$tag:refs/tags/$tag"
fi
[[ "$(git -C "$repo" rev-parse "refs/tags/$tag^{commit}")" = "$commit" ]] ||
    { echo 'Unexpected Android common commit' >&2; exit 1; }
id=$({ echo "$commit"; find kernel patches configs -type f -print0 |
          LC_ALL=C sort -z | xargs -0 sha256sum; } | sha256sum | cut -c1-16)
src=$root/.work/linux-$id
out=$root/.work/out-$id
if [[ ! -e "$src" ]]; then
    git -C "$repo" worktree add --detach "$src" "$commit"
    git -C "$src" apply --index "$root/patches/"*.patch
    cp -R kernel/. "$src/"
    (cd kernel && find . -type f -print0) | xargs -0 git -C "$src" add -f --
    git -C "$src" write-tree >".work/tree-$id"
fi
[[ -s ".work/tree-$id" && "$(git -C "$src" rev-parse HEAD)" = "$commit" &&
   "$(git -C "$src" write-tree)" = "$(cat ".work/tree-$id")" ]] &&
    git -C "$src" diff --quiet &&
    [[ -z "$(git -C "$src" ls-files --others --exclude-standard)" ]] ||
    { echo "Incomplete or locally modified source at $src" >&2; exit 1; }
echo "Source tree: $src"
[[ "$mode" != prepare ]] || exit 0

mkdir -p "$out"
kmake() { make -C "$src" O="$out" "$@"; }
(
    cd "$out"
    "$src/scripts/kconfig/merge_config.sh" -m -Q \
        "$src/arch/arm64/configs/gki_defconfig" "$root/configs/spes.config"
)
kmake olddefconfig
# A misspelled or dependency-disabled symbol must not silently disappear.
python3 scripts/boards.py config "$out/.config"

# Each final DTB depends on the same base. Avoid concurrent recursive
# make invocations writing the same file.
kmake -j1 qcom/sm6225-xiaomi-{spes,spesn,spes-sm5602}.dtb
dist=$root/dist/$id/$mode
mkdir -p "$dist"
python3 scripts/boards.py package "$out/arch/arm64/boot/dts/qcom" "$dist"
cp "$out/.config" "$dist/kernel.config"
printf '%s\n' "$commit" >"$dist/ACK_COMMIT"
if [[ "$mode" = check ]]; then
    python3 -B tests/handoff.py "$dist" --libfdt "$src/scripts/dtc/libfdt"
    kmake -j"$jobs" \
        arch/arm64/kernel/setup.o arch/arm64/kernel/spes/ \
        drivers/clk/qcom/{clk-alpha-pll,gcc-sm6225,dispcc-sm6225,gpucc-sm6225}.o \
        drivers/pinctrl/qcom/pinctrl-sm6225.o drivers/cpufreq/cpufreq-dt-platdev.o \
        drivers/gpu/drm/msm/disp/dpu1/{dpu_hw_catalog,dpu_kms}.o \
        drivers/gpu/drm/msm/{msm_mdss,adreno/a6xx_catalog}.o \
        drivers/gpu/drm/panel/panel-xiaomi-38-0c.o \
        drivers/phy/qualcomm/phy-qcom-qmp-ufs.o drivers/ufs/host/ufs-qcom.o \
        drivers/input/touchscreen/edt-ft5x06.o drivers/nfc/st21nfc.o \
        drivers/power/supply/spes-fg.o drivers/iommu/arm/arm-smmu/arm-smmu-qcom.o \
        drivers/pinctrl/qcom/pinctrl-{lpass-lpi,sm6115-lpass-lpi}.o \
        sound/soc/qcom/qdsp6/{q6core,q6afe,q6afe-clocks,q6adm,q6asm}.o \
        drivers/misc/fastrpc.o drivers/soc/qcom/{apr,icc-bwmon,qcom_pd_mapper,ubwc_config}.o
else
    kmake -j"$jobs" Image.gz modules
    cp "$out/arch/arm64/boot/Image.gz" "$out/Module.symvers" "$out/System.map" "$dist/"
    kmake -j"$jobs" INSTALL_MOD_PATH="$dist" INSTALL_MOD_STRIP=1 modules_install
    # Drop the build-machine link from the module staging tree.
    find "$dist/lib/modules" -type l -name build -delete
    gzip -t "$dist/Image.gz"
    python3 scripts/boards.py image "$out/arch/arm64/boot/Image"
fi
(cd "$dist" && find . -type f ! -name SHA256SUMS -print0 |
    LC_ALL=C sort -z | xargs -0 sha256sum >SHA256SUMS)
echo "Outputs: $dist"
