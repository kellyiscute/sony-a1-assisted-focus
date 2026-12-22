# A1 外挂识别辅助对焦：交接文档

Dec 21, 2026 · @Kelly（初版）；同日云端会话更新（启动包、检测器）

## Android 离线版补充（2026-12-22）

- [x] 0.2.0：新增 YOLOv8n OIV7、MegaDetector V6 YOLOv10 Compact，保留 YOLO11n 为默认。首页离线切换，须先停止并断开。主机和 ARM64 QEMU 已验证真实 JPEG 推理；小米 17 实测仍待进行。
- 0.1.1 已在小米 17 + α1 实测取景、原模型推理和 AF。升级 0.2.0 前保留自己的 `linux_arm_v8` 文件夹，覆盖安装后需重选一次。构建、切换和回退见 [Android 说明](android/README.md)。下文为初版历史记录，不是 Android APK 安装步骤。

> 给手机上的 Claude Code：先读完本文件，再看「当前状态」和「任务清单」里已勾选的项，从第一个未勾选项接着做。用户用中文交流，人在野外，网络可能不稳定，时间紧：优先做出能用的最小版本。

## 目标与范围

在一台 root 过的安卓手机上运行一个程序：读取索尼 A1 的实时画面，用本地小模型识别动物，把相机的对焦点移到目标动物身上。合焦和眼部识别仍由相机完成。

要解决的问题只有一个：在 Safari（野生动物拍摄）场景下背景杂乱，相机会对到别的物体上。相机对焦速度没有问题，问题是选错目标。

不在范围内：

- 不直接驱动镜头合焦。实时画面约 1024px、30fps、延迟 100–200ms，做不过机内相位对焦。
- 不做预拍摄。遥控接口拿不到按快门前的全分辨率画面，A1 固件也没有这个功能。
- 不解决焦点轻微偏前偏后的问题，低分辨率实时画面判断不了。

可选的后续功能（主功能跑通后再做）：模型检测到动作时自动触发连拍。整条链路延迟约 0.2–0.3 秒，会丢掉动作最开头。

## 当前状态

### 2026-12-22 · Android 前台 MVP（优先于下方旧命令行说明）

- [x] 电脑端用实际 `headers/`、`linux_x86_64/`、`linux_arm_v8/` 编译链接，修正 ARM `char` 符号问题。下方“缺主库和头文件”是早期状态；本地有这些私有文件，未进 Git 或 APK。仍未见配套 RemoteCli、文档。
- [x] 已接通 Android、Shizuku root UserService、离线安装、`af_assist --mobile`、同一 JPEG 取景、帧耗时、暂停确认和失联保护。详见 [Android 说明](android/README.md)。主机及非特权 ARM64 QEMU 测试通过，不等于手机验证。
- [x] 小米 17 Android 16 已安装 0.1.1。该机提供 Shizuku API 的是 Sui，无独立管理器包；恢复官方 Provider 自动初始化后，实测 App 普通 UID、`app.alphafocus:camera` root UID、`libafbridge.so` 加载成功。未验证实际挂载和 USB。
- [ ] 真机从下方 1、2、4、6 开始验收；通过 App 探测与安装，不要执行旧的提权脚本。任务 8、10 的软件路径已完成，待验证真实帧率和交还机身控制。App 不设 PC 优先、不按 S1；断线终止会话，手动重连，默认只取景。不要把 SDK 成功返回、程序的瞄准十字或桌面测试当成机身已跟焦。

### 云端会话已完成（x86_64 上编译并测试，未在手机上跑过）

- 代码拆分：`src/af_core.hpp`（数据结构、接口、`Config`、`TargetTracker`、`run`，与 SDK 无关）、`src/af_assist.cpp`（主程序，`-DSTUB` 回归测试保留）。`run()` 增加了 `stop` / `paused` 两个可选开关，供任务 10 使用。
- `NcnnDetector`（任务 7）：`src/ncnn_detector.{hpp,cpp}`。libjpeg-turbo 解码（用 DCT 缩放直接解成长边 ≥416 的小图）→ letterbox 416×416（补灰 114）→ ncnn 推理 → 解 YOLO11 输出（84×3549，前 4 行 cx/cy/w/h，后 80 行已 sigmoid 的类分）→ 只保留动物类 → 不分类别 NMS（IoU 0.5）→ 去 letterbox 输出归一化 `Box`。
- 模型：`models/yolo11n_416.ncnn.{param,bin}`，由 Ultralytics 8.4.251 + pnnx 20261020 从官方 yolo11n.pt 导出。**输入必须是 416×416**：导出图里注意力层的 Reshape 是写死形状的，不能喂长方形输入。要换 640 需重新导出（需要电脑或云端会话，手机上不要装 PyTorch）。
- ncnn 源码：`third_party/ncnn-20261020.tar.gz`（与导出用的 pnnx 同版本，来自 Gitee 镜像的 20261020 标签），手机上离线编译，不需要访问 GitHub。
- 离线检测工具 `tools/detect_jpeg`：打印框和耗时，`-o 目录` 输出画框图（红框 = TargetTracker 会选中的目标）。
- 逻辑测试 `tests/test_tracker.cpp`：单只跟随、两只不跳、遮挡 8 帧不跳到背景、无动物不发指令、丢失后换目标、暂停开关。全部通过；`af_assist_stub` 仍为 100 帧 18 条指令。
- 手机端脚本 `setup/`（见下文「手机端上手步骤」）：只做过语法检查和 shellcheck，**没有在安卓上跑过**。

### 检测器离线测试结果

数据：Hugging Face `testdummyvt/african_wild_life` 的 val 集，225 张（水牛、斑马、犀牛、大象），缩到长边 ≤1024 并压成 JPEG 80 模拟实时画面。

| 指标 | 结果 |
| --- | --- |
| 有动物框（≥0.35）的图片 | 220 / 225（98%） |
| 真实框召回（IoU > 0.5） | 347 / 379（92%） |
| TargetTracker 首选目标落在真实动物上 | 219 / 220 |
| x86 4 线程耗时 | 解码 1.4 ms，推理 30.7 ms，后处理 0.2 ms |

类别映射（印证了「COCO 认不全非洲动物」的风险，但因为所有动物类一视同仁，不影响选目标）：水牛 → cow 64 / elephant 14；犀牛 → cow 37 / elephant 19 / horse 14；斑马、大象基本正确；一张测试图里的狮子也被检出为动物类。

观察：`headBias = 0.30` 对正面、竖向的动物能落在头部附近；对侧身的水牛、犀牛会落在背上（头在框的左右两端）。相机拿到点后会在主体上启动跟踪和动物眼部对焦，所以多数情况下应该没问题，实拍时留意。

### SonyCamera 草稿（未编译过真 SDK）

- `src/sony_camera.{hpp,cpp}`：按记忆写的 `ICamera` 实现，包括连接（优先 USB）、等待 `OnConnected`、断连后自动重连、`getLiveView`、`setAfPoint`（夹紧边缘后映射到 0..639 × 0..479，可选遥控触摸）、`halfPress`（S1）。**所有 SDK 名字、签名、取值都没核实**，逐处标了 `TODO(核实)`。
- 云端只做过这些检查：用一个按记忆假设接口的替身头文件做 `-fsyntax-only`，以及 CMake 的 SDK 配置分支能走通。两者都只说明我们自己的 C++ 没写错，不说明 SDK 接口对。
- `tools/lv_dump`（存几帧实时画面，打印尺寸和 fps）、`tools/af_poke`（对焦点依次移到中心和四角，每处停 3 秒）。
- `CMakeLists.txt`：给了 `-DSONY_SDK_DIR=...` 就编 `sony_camera` 和上面两个工具，并让 `af_assist` 接上相机（定义 `HAVE_SONY_CAMERA`）；会把 `CrAdapter/` 复制到 build 目录。假设的 SDK 目录结构也标了 `TODO(核实)`。
- `af_assist` 接相机后有一个临时开关：终端输入 `p` 回车切换暂停/恢复，`q` 回车退出。

### 已收到的 SDK 文件

用户只上传了 4 个 aarch64 适配库：`libCr_PTP_USB.so`、`libCr_PTP_IP.so`、`libssh2.so`、`libusb-1.0.so`。**还缺**主库 `libCr_Core.so`、头文件（`CameraRemote_SDK.h` 等）、RemoteCli 示例和文档。手机端要拿到完整 SDK 压缩包（官网入口：https://support.d-imaging.sony.co.jp/app/sdk/en/index.html ，当前 Ver. 2.02.00，列有 Linux 64bit ARMv8 和 ILCE-1）。**SDK 不得提交进本仓库**（许可协议限制，`.gitignore` 已排除 `sdk/`）。

从这 4 个库能确认的：
- 最低需要 GLIBC_2.17、GLIBCXX_3.4.21：Ubuntu 24.04 chroot 满足。
- SDK 自带的 libusb 依赖 `libudev.so.1`：`04_chroot_deps.sh` 已加装 `libudev1`。
- USB 适配层自己调 libusb，会 detach 内核驱动并 claim 接口。日志出现 `Failed to claim i/f` 或 `Failed to detach kernel` 时，说明设备被别的进程占用（多半是 `com.android.mtp`）。

### 未完成
- 手机上的 chroot 环境、ncnn 编译、真实相机测试：都还没做。

## 环境与约束

- 相机：索尼 A1（ILCE-1），USB-C 直连手机，手机做 USB 主机。
- 手机：Xiaomi 17，骁龙 8 Elite Gen 5，Android 16，内核 6.12.23（GKI），root 方案 KernelSU / SukiSU。SELinux 状态、Termux 是否已装、页大小未知，用 `setup/00_probe.sh` 查。
- 没有电脑。所有编译、调试都在手机上完成，用户人在野外，网络可能不稳定。
- 用户正在或即将开始 Safari 行程，时间紧。优先做出能用的最小版本，不要追求完善。
- 用户用中文交流。

选定的技术路线：

- 在手机上用 root 建一个 Ubuntu 24.04 arm64 chroot（真 chroot，不是 proot），把 `/dev`（含 `/dev/bus/usb`）挂进去。选 Ubuntu 是因为 glibc 较新（2.39），索尼 SDK 一般以 Ubuntu 为目标平台；核实 SDK 要求后如有冲突再换。
- 在 chroot 里运行索尼官方 Camera Remote SDK 的 Linux ARMv8 版。SDK 没有安卓版，这是绕开自己实现 PTP 协议的办法。
- 模型 YOLO11n，ncnn 在 CPU 上推理（开 ARM82 fp16）。chroot 里很难用上 GPU，不要在这上面花时间。
- Claude Code 本身也装在 chroot 里，这样能直接用编译器、`lsusb` 和 SDK。

备选路线（chroot 里 USB 走不通时）：用 libgphoto2 或自己通过安卓 USB Host 实现索尼的 PTP 扩展协议。工作量大得多，且 libgphoto2 未必暴露设置对焦点位置的属性。

## 手机端上手步骤

1. 装 Termux（F-Droid 版），打开后 `su` 拿 root（KernelSU 管理器里给 Termux 授权）。
2. 把本仓库放到手机上：在浏览器登录 GitHub 下载仓库 ZIP 到 `/sdcard/Download/`，然后
   `mkdir -p /data/local/af && cd /data/local/af && /data/adb/ksu/bin/busybox unzip /sdcard/Download/sony-a1-assisted-focus-*.zip`
3. `cd` 到解压出的目录，`sh setup/00_probe.sh`，把输出贴给 Claude（任务 1）。
4. `sh setup/01_make_chroot.sh`（下载约 30MB 的 Ubuntu base；也可以先用浏览器下好，把路径作参数传进去）。
5. 把仓库复制进 chroot：`cp -r . /data/local/chroot/ubuntu/root/sony-a1-assisted-focus`
6. `sh setup/02_enter_chroot.sh` 进入 chroot，然后：
   `cd /root/sony-a1-assisted-focus && bash setup/04_chroot_deps.sh`（装编译工具和 Claude Code）
   `bash setup/05_build.sh`（编 ncnn 约几分钟，然后编本项目并跑逻辑测试）。
7. 接相机（PC 遥控模式），`bash setup/usb_check.sh`；然后运行 `claude`，让它读本文件继续。

## 架构与数据流

程序是一个单线程主循环，相机和模型各藏在一个接口后面，逻辑部分不依赖 SDK。

1. `ICamera::getLiveView` 取一帧实时画面（JPEG）。
2. `IDetector::detect` 解码并推理，输出归一化坐标（0 到 1）的检测框。
3. `TargetTracker::update` 选出并保持一个目标，输出平滑后的瞄准点。
4. 主循环按限频和死区决定是否调用 `ICamera::setAfPoint`。
5. 相机在该点上启动自身的跟踪和动物眼部对焦。

目标选择的规则：

- 只保留动物类别（COCO 类别 14 到 23），过滤置信度低于 0.35 和面积小于画面 0.3% 的框。
- 已有目标时，优先选与上一帧目标 IoU 超过 0.25 的框。
- 目标丢失少于 15 帧时保持原瞄准点，不换目标。
- 重新选目标时，面积大、置信度高、靠近画面中心的优先。
- 瞄准点取框内水平居中、从顶部往下 30% 处，更容易落在头部。
- 画面里没有动物时不发指令，对焦点留给用户手动控制。

所有阈值集中在 `Config`（`src/af_core.hpp`）和 `DetectorOptions`（`src/ncnn_detector.hpp`）里，实拍后需要调。

相机端的预设（由用户在机身上设，或用 SDK 设）：AF-C、对焦区域为“跟踪：定点”、打开动物眼部对焦、PC 遥控模式。

## 任务清单

按顺序做，每一步验证通过再做下一步。第 2 步是最大的不确定点，走不通就停下来告诉用户。

- [ ] 1\. 查清环境：已知 Xiaomi 17 / 骁龙 8 Elite Gen 5 / Android 16 / 内核 6.12.23 / KernelSU（SukiSU）。剩余项（SELinux、Termux、busybox 路径、页大小、挂载命名空间）用 `setup/00_probe.sh` 查。
- [ ] 2\. 建 arm64 chroot（`setup/01_make_chroot.sh`、`02_enter_chroot.sh`），接上相机，在 chroot 里用 `lsusb` 确认能看到索尼设备（厂商 ID 054c，`setup/usb_check.sh`）。
- [ ] 3\. 用户从索尼官网下载 Camera Remote SDK 的 Linux ARMv8 版（需要同意许可协议，只能由用户本人下载），解压进 chroot（例如 `/root/sdk/`，不要放进仓库）。
- [ ] 4\. 编译并运行 SDK 自带的 RemoteCli 示例，确认能连接相机、能取实时画面、能遥控快门。
- [ ] 5\. 读 SDK 文档，核实“待核实事项”一节的每一条，把结论写回本文档。
- [ ] 6\. 实现 `SonyCamera`。**草稿已写好**（见「SonyCamera 草稿」），先对照完整 SDK 把所有 `TODO(核实)` 改对，再 `cmake -DSONY_SDK_DIR=/root/sdk` 编译。然后用 `build/lv_dump` 存几帧给用户看，再用 `build/af_poke` 让用户在相机屏幕上确认对焦点确实移动、四角位置对得上。拔插 USB 线，确认能自动重连。
- [x] 7\. 实现 `NcnnDetector`。云端已完成并离线测试（见上）。**手机上还需要**：`setup/05_build.sh` 编译后，用 `detect_jpeg` 对第 6 步存下的真实实时画面跑一次，确认框位置正确，记录手机上的耗时，试 `-t 2/4/6` 选线程数。
- [ ] 8\. 接通主循环。打印每一环节的耗时（取帧、解码、推理、发指令；`NcnnDetector::lastTiming()` 已提供后三项中的前两项），确认整体帧率。
- [ ] 9\. 实拍调参：对着动物或屏幕上的动物视频调 `Config` 里的阈值。
- [ ] 10\. 加一个简单的开关方式（比如终端按键或音量键）让用户随时暂停外挂、恢复手动控制。已有临时版：终端输入 `p` 回车切换暂停。还没做“一键”方式。音量键可从 `/dev/input/event*` 读（chroot 里 `/dev` 已挂载）。
- [ ] 11\. 可选：检测到动作时自动触发连拍。

## 待核实事项

以下内容都是凭记忆写的，没有联网或对照文档核实过，一律以 SDK 自带文档和 RemoteCli 示例源码为准。

- SDK 是否提供 Linux ARMv8 版，以及当前版本是否支持 ILCE-1。
- ~~SDK 的 Linux 版依赖哪些库（libusb、glibc 版本等），chroot 的发行版版本是否满足。~~ 已确认（适配层）：需要 GLIBC ≥ 2.17，以及 libudev1；Ubuntu 24.04 满足。`libCr_Core.so` 到手后再查一次 `readelf -V`。
- 连接流程的函数名：`SCRSDK::Init`、`EnumCameraObjects`、`Connect`。
- 取实时画面的函数名：`GetLiveViewImageInfo`、`GetLiveViewImage`，以及实际的分辨率和帧率。
- 优先设定：是否要先把 `CrDeviceProperty_PriorityKeySettings` 设成 `CrPriorityKey_PCRemote`，SDK 才能改属性（草稿里连接后会设）。
- 没有新帧时 `GetLiveViewImage` 返回什么（记得是 `CrWarning_Frame_NotUpdate`），实时画面数据前面有没有额外头部。
- SDK 目录结构：头文件、`libCr_Core.so`、`CrAdapter/` 的位置（`CMakeLists.txt` 按 `app/CRSDK`、`external/crsdk` 假设）。
- 设置对焦点的属性：`CrDeviceProperty_AF_Area_Position`，值是否为 `(x << 16) | y`，坐标范围是否为 x 0 到 639、y 0 到 479，边缘是否有不可用区域。
- 设置对焦区域模式的属性：`CrDeviceProperty_FocusArea`，以及“跟踪：定点”对应的取值。
- A1 是否支持遥控触摸操作（Remote Touch Operation）和通过 SDK 开启跟踪，对应的属性或指令名是什么。如果支持，它可能比反复移动对焦点更好。
- 对焦点移动后，相机是否需要重新半按快门（S1）才会在新位置启动跟踪。
- 安卓内核是否允许 chroot 内的 libusb 直接访问相机，是否需要把 SELinux 设为宽容模式，安卓自带的 MTP 或 PTP 服务（`com.android.mtp`）是否会抢占设备。
- 实时画面的宽高比与对焦坐标系是否一致，是否有黑边需要换算。

## 验收标准

最小可用版本要同时满足以下几条，每条都要在真机上实测，不能只凭代码推断。

- 相机通过 USB 连上手机后，程序启动即可工作，不需要电脑。
- 画面中有一只动物且背景杂乱时，对焦点在 1 秒内移到动物身上，并在它移动时跟住。
- 画面中有多只动物时，对焦点不在它们之间来回跳。
- 动物被短暂遮挡（约半秒）后，对焦点不跳到背景上。
- 画面中没有动物时，程序不发任何对焦指令。
- 整条链路帧率不低于 10fps，从动物入画到对焦点移动的延迟不超过 0.5 秒。
- 连续运行 30 分钟不崩溃、不断连，手机不过热降频到不可用。
- 用户能随时一键暂停外挂。

测试方法：野外没有动物可测时，用另一块屏幕播放野生动物视频，相机对着屏幕拍。逻辑部分的回归测试：`build/test_tracker` 和 `build/af_assist_stub`。

## 风险与回退

- chroot 内访问不到 USB 设备。这是最可能卡住的一步。先试停掉安卓的 MTP 服务（`am force-stop com.android.mtp`），确认是 SELinux 拒绝（`dmesg | grep avc`）后再和用户商量宽容模式；仍不通则改走备选路线，并先告诉用户工作量会大很多。
- 安卓挂载命名空间：KernelSU 的 `su` 可能每个会话一个挂载命名空间，挂载只在该会话可见。`02_enter_chroot.sh` 每次都会检查并补挂，所以每次都用它进入。
- 通用模型认不全非洲动物（见上面的测试结果）。草丛里只露半身的动物可能漏检。有网络时可以换成野生动物专用的检测模型（需要重新导出 ncnn）。
- 外挂指令干扰相机自身的跟踪。如果相机已经跟对了目标，反复移动对焦点可能反而打断它。实测后可能要改成只在相机跟丢时才介入。
- 手机发热和耗电。持续推理加 USB 供电，在野外高温下可能降频。必要时减少线程、隔帧推理。
- 线缆在车上容易松脱。程序要能检测断连并自动重连。
- 模型许可：Ultralytics YOLO11 权重为 AGPL-3.0。个人使用没问题；仓库若公开或分发程序需注意。

不用手机的回退方案（用户已知）：把相机的 AF 跟踪灵敏度调到 1（锁定），对焦区域用“跟踪：定点 S”，手动把点压在动物身上再半按快门。外挂出问题时，用户应能立刻退回这个方案。

涉及用户设备的操作要先问用户：改 SELinux 模式、禁用系统应用、刷内核模块、重新挂载 `/data`、任何可能影响手机正常使用的系统改动。
