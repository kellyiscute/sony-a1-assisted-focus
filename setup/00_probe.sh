#!/system/bin/sh
# 00_probe.sh — 只读：收集手机环境信息（HANDOFF 任务 1）。在 root shell 里运行，把输出整段贴给 Claude。
cd "$(dirname "$0")" && . ./env.sh
echo "== 设备"
for p in ro.product.manufacturer ro.product.model ro.product.device ro.soc.manufacturer ro.soc.model \
         ro.board.platform ro.build.version.release ro.build.version.sdk ro.build.display.id ro.product.cpu.abi; do
    echo "$p = $(getprop $p)"
done
echo "== 内核";      uname -a
echo "== 页大小";    getconf PAGESIZE 2>/dev/null || echo "?"
echo "== CPU";       grep -E "^(processor|CPU part)" /proc/cpuinfo | paste - - 2>/dev/null | head -12
for c in /sys/devices/system/cpu/cpu[0-9]*; do printf "%s max=%s\n" "${c##*/}" "$(cat $c/cpufreq/cpuinfo_max_freq 2>/dev/null)"; done
echo "== 内存";      grep -E "MemTotal|MemAvailable" /proc/meminfo
echo "== 存储 /data"; df -h /data | tail -1
echo "== 身份";      id
echo "== SELinux";   getenforce 2>/dev/null; cat /proc/self/attr/current 2>/dev/null; echo
echo "== root 方案"
[ -d /data/adb/ksu ] && echo "KernelSU 目录存在：/data/adb/ksu"
[ -x /data/adb/ksud ] && /data/adb/ksud -V 2>/dev/null
[ -d /data/adb/magisk ] && echo "Magisk 目录存在"
echo "busybox: ${BB:-未找到}"
echo "== Termux";    [ -d /data/data/com.termux ] && echo "已安装" || echo "未安装"
echo "== 挂载命名空间"; readlink /proc/self/ns/mnt; readlink /proc/1/ns/mnt
echo "== /data 挂载选项"; grep " /data " /proc/mounts | head -2
echo "== USB 设备（/dev/bus/usb）"; ls -lR /dev/bus/usb 2>/dev/null | head -30
echo "== USB 设备 VID:PID"
for d in /sys/bus/usb/devices/*; do
    [ -f "$d/idVendor" ] && echo "${d##*/}  $(cat $d/idVendor):$(cat $d/idProduct)  $(cat $d/manufacturer 2>/dev/null) $(cat $d/product 2>/dev/null)"
done
echo "== 索尼设备（054c）"
grep -l 054c /sys/bus/usb/devices/*/idVendor 2>/dev/null || echo "没看到（相机没接，或没开 PC 遥控模式）"
echo "== 可能抢占 USB 的安卓服务"
pidof com.android.mtp >/dev/null && echo "com.android.mtp 正在运行" || echo "com.android.mtp 未运行"
echo "== chroot"
[ -d "$CHROOT" ] && echo "已存在：$CHROOT" || echo "尚未创建：$CHROOT"
