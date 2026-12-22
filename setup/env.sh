# env.sh — 各脚本共用的设置（安卓侧，root shell 中 source）
CHROOT="${CHROOT:-/data/local/chroot/ubuntu}"
UBUNTU_TARBALL_URL="https://cdimage.ubuntu.com/ubuntu-base/releases/24.04/release/ubuntu-base-24.04.5-base-arm64.tar.gz"
UBUNTU_TARBALL_SHA256="a91d5a93010193712d346d761372b7c9db6dfcf093893161c64ca107f05914f2"

# KernelSU / SukiSU 自带 busybox；找不到再试 Magisk 和系统路径
for b in /data/adb/ksu/bin/busybox /data/adb/ap/bin/busybox /data/adb/magisk/busybox "$(command -v busybox 2>/dev/null)"; do
    if [ -n "$b" ] && [ -x "$b" ]; then BB="$b"; break; fi
done

need_root() {
    if [ "$(id -u)" != "0" ]; then echo "请先 su 成为 root 再运行" >&2; exit 1; fi
}
need_bb() {
    if [ -z "$BB" ]; then echo "找不到 busybox（KernelSU 一般在 /data/adb/ksu/bin/busybox）" >&2; exit 1; fi
}
is_mounted() { grep -q " $1 " /proc/self/mounts; }
