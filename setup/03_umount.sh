#!/system/bin/sh
# 03_umount.sh — 卸载 chroot 的挂载点（先退出所有 chroot 里的 shell）
cd "$(dirname "$0")" && . ./env.sh
need_root; need_bb
for p in /sdcard /sys /proc /dev/shm /dev/pts /dev; do
    is_mounted "$CHROOT$p" && { "$BB" umount "$CHROOT$p" || "$BB" umount -l "$CHROOT$p"; }
done
grep " $CHROOT" /proc/self/mounts || echo "已全部卸载"
