#!/bin/bash
# usb_check.sh — 在 chroot 里运行：确认能看到并打开索尼相机（HANDOFF 任务 2 的验收）
# 只检查、只打印建议，不改任何系统设置。
echo "== lsusb"
lsusb || echo "lsusb 失败（/sys 或 /dev/bus/usb 没挂进来？）"
echo "== 索尼设备（054c）"
if ! lsusb -d 054c: ; then
    cat <<'T'
没看到索尼设备。依次检查：
  1. 相机：菜单 > 网络 > 传输/遥控 > PC 遥控功能 = 开，连接方式 = USB；USB 连接模式 = PC 遥控（不是大容量存储/MTP）
  2. 线和转接头：用支持数据的 USB-C 线；手机端要能做 USB 主机（OTG）
  3. 安卓侧（root shell，不在 chroot 里）：ls /sys/bus/usb/devices/*/idVendor 和 dmesg | tail
T
    exit 1
fi
echo "== 设备节点权限"
for d in $(lsusb -d 054c: | awk '{print "/dev/bus/usb/"$2"/"substr($4,1,3)}'); do ls -l "$d"; done
echo "== 接口占用（usbfs 驱动表示已被某个进程 claim）"
for i in /sys/bus/usb/devices/*; do
    [ "$(cat $i/idVendor 2>/dev/null)" = "054c" ] || continue
    for itf in "$i"/*:*; do echo "${itf##*/} driver=$(basename "$(readlink "$itf/driver" 2>/dev/null)" 2>/dev/null)"; done
done
cat <<'T'

如果后面 SDK 连接时报 busy / access denied：
  - 安卓的 MTP 文档服务（com.android.mtp）可能抢先打开了相机。可以在安卓 root shell 试：
        am force-stop com.android.mtp
    仍不行再考虑 pm disable-user com.android.mtp（会影响手机读相机照片，先问用户）。
  - SELinux：getenforce 为 Enforcing 时，KernelSU 的 su 域一般已允许访问 usbfs；
    确认是 SELinux 拒绝（dmesg | grep avc）后，再和用户商量是否临时 setenforce 0。
T
