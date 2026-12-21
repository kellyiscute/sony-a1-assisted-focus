#!/system/bin/sh
# 01_make_chroot.sh — 解出 Ubuntu 24.04 arm64 根文件系统到 $CHROOT（HANDOFF 任务 2）
#   用法：sh 01_make_chroot.sh [本地 tar.gz 路径]
#   不给路径时从 cdimage.ubuntu.com 下载（约 30MB）。网络差时可先在浏览器下到 /sdcard/Download 再传路径。
# 只写 $CHROOT 目录，不改系统设置。
set -e
cd "$(dirname "$0")" && . ./env.sh
need_root; need_bb
if [ -e "$CHROOT/usr/bin/apt" ]; then echo "已存在 $CHROOT，跳过。要重建请先 sh 03_umount.sh 再删目录。"; exit 0; fi
TB="$1"
mkdir -p "$CHROOT"
if [ -z "$TB" ]; then
    TB="$CHROOT/../ubuntu-base-arm64.tar.gz"
    if [ ! -f "$TB" ]; then
        echo "下载 $UBUNTU_TARBALL_URL"
        if command -v curl >/dev/null; then curl -fL -o "$TB.part" "$UBUNTU_TARBALL_URL"
        else "$BB" wget -O "$TB.part" "$UBUNTU_TARBALL_URL"; fi
        mv "$TB.part" "$TB"
    fi
fi
SUM="$("$BB" sha256sum "$TB" | cut -d' ' -f1)"
if [ "$SUM" != "$UBUNTU_TARBALL_SHA256" ]; then
    echo "校验和不符：$SUM（期望 $UBUNTU_TARBALL_SHA256）。如果是更新的版本，确认来源后改 env.sh。" >&2; exit 1
fi
echo "解压到 $CHROOT"
"$BB" tar -xzf "$TB" -C "$CHROOT"

# 网络：DNS、hosts
rm -f "$CHROOT/etc/resolv.conf"
printf "nameserver 1.1.1.1\nnameserver 8.8.8.8\nnameserver 223.5.5.5\n" > "$CHROOT/etc/resolv.conf"
printf "127.0.0.1 localhost\n::1 localhost\n" > "$CHROOT/etc/hosts"

# 安卓内核的 paranoid network：只有 aid_inet(3003) 等组的进程能开网络套接字。
# 把这些组加进 chroot，并让 root 和 apt 的沙箱用户 _apt 加入。
cat >> "$CHROOT/etc/group" <<'G'
aid_inet:x:3003:root,_apt
aid_net_raw:x:3004:root,_apt
aid_net_admin:x:3005:root
G
mkdir -p "$CHROOT/etc/apt/apt.conf.d"
echo 'APT::Sandbox::User "root";' > "$CHROOT/etc/apt/apt.conf.d/01android"
mkdir -p "$CHROOT/sdcard"
echo "完成。下一步：sh 02_enter_chroot.sh"
