#!/bin/bash
# 04_chroot_deps.sh — 在 chroot 里运行：装编译工具、库，以及 Claude Code
#   sh 02_enter_chroot.sh   然后   bash /sdcard/.../setup/04_chroot_deps.sh
set -e
export DEBIAN_FRONTEND=noninteractive
apt-get update
apt-get install -y --no-install-recommends \
    build-essential cmake pkg-config git curl ca-certificates xz-utils unzip less nano \
    libusb-1.0-0-dev libudev1 libturbojpeg0-dev usbutils htop
# Claude Code（官方安装脚本，支持 linux arm64）
if ! command -v claude >/dev/null; then
    curl -fsSL https://claude.ai/install.sh | bash
fi
echo
echo "完成。lsusb 检查相机：bash setup/usb_check.sh"
echo "启动 Claude Code：cd 仓库目录 && claude"
