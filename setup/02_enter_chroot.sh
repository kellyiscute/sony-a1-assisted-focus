#!/system/bin/sh
# 02_enter_chroot.sh — 挂载（幂等）并进入 chroot。可带命令：sh 02_enter_chroot.sh lsusb
# 挂载：/dev（含 /dev/bus/usb，热插拔的新设备节点也会出现）、/dev/pts、/dev/shm、/proc、/sys、/sdcard
cd "$(dirname "$0")" && . ./env.sh
need_root; need_bb
[ -x "$CHROOT/bin/bash" ] || { echo "chroot 不存在，先运行 01_make_chroot.sh" >&2; exit 1; }
m() {  # m 源 目标 [mount 参数...]
    src="$1"; dst="$CHROOT$2"; shift 2
    mkdir -p "$dst"
    is_mounted "$dst" || "$BB" mount "$@" "$src" "$dst" || echo "挂载失败：$dst" >&2
}
m /dev       /dev      -o bind
# 安卓的挂载点多为 shared 传播；设成 rslave，免得在 chroot/dev 下的挂载反向传播到系统 /dev
"$BB" mount --make-rslave "$CHROOT/dev" 2>/dev/null
m /dev/pts   /dev/pts  -o bind      # 绑定系统的 devpts，不新建实例，避免影响 Termux 终端
m tmpfs      /dev/shm  -t tmpfs -o mode=1777
m proc       /proc     -t proc
m sysfs      /sys      -t sysfs
[ -d /storage/emulated/0 ] && m /storage/emulated/0 /sdcard -o bind
# /dev/bus/usb 已随 /dev 绑定进去；这里再检查一下
[ -d "$CHROOT/dev/bus/usb" ] || echo "注意：chroot 里没有 /dev/bus/usb（还没插任何 USB 设备时可能不存在）"

export HOME=/root TERM="${TERM:-xterm-256color}" LANG=C.UTF-8 \
       PATH=/root/.local/bin:/usr/local/sbin:/usr/local/bin:/usr/sbin:/usr/bin:/sbin:/bin
unset LD_PRELOAD   # Termux 的 LD_PRELOAD 在 chroot 里会出错
if [ $# -gt 0 ]; then exec "$BB" chroot "$CHROOT" /usr/bin/env "$@"
else exec "$BB" chroot "$CHROOT" /bin/bash -l; fi
