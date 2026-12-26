<div align="center">

# AlphaFocus · α1 随行助手

**在 Android 手机上本地识别野生动物，自动把索尼 α1 的对焦点移到动物身上**

[English](README.md) · 简体中文

![version](https://img.shields.io/badge/version-0.4.1-blue)
![platform](https://img.shields.io/badge/platform-Android%2012%2B%20(root)-3ddc84)
![camera](https://img.shields.io/badge/camera-Sony%20%CE%B11%20(ILCE--1)-black)
![license](https://img.shields.io/badge/license-GPL--3.0-blue)
![status](https://img.shields.io/badge/status-experimental-orange)

</div>

隔着草丛和树枝拍野生动物时，相机经常对焦到前景上。AlphaFocus 在已 root 的 Android 手机上读取 α1 的实时取景，用本地检测模型找到并跟踪动物，再把相机的对焦区域移到目标身上。

**手机只负责选对焦位置，眼部识别和合焦仍由 α1 完成。AlphaFocus 不会模拟半按，也不会触发快门。**

> [!WARNING]
> 本项目是实验性软件，仅供个人测试。它需要 root 权限，会在手机上运行 Linux chroot，并通过 USB 或 Wi-Fi 控制相机。请不要在不容错过的拍摄中依赖它。

## 目录

- [功能](#功能)
- [工作原理](#工作原理)
- [使用条件](#使用条件)
- [快速上手](#快速上手)
- [检测模型](#检测模型)
- [取景预拍](#取景预拍)
- [从源码构建](#从源码构建)
- [目录结构](#目录结构)
- [进度与计划](#进度与计划)
- [参与贡献](#参与贡献)
- [许可与第三方声明](#许可与第三方声明)

## 功能

- **完全离线**：检测、跟踪和相机控制都在手机上完成，拍摄现场无需联网。
- **两种推理后端**：默认用 ncnn 在 CPU 上推理；也可以通过 Android NDK 改用 ncnn Vulkan 在 GPU 上推理。
- **四个模型随时切换**：YOLO11n、YOLO11s、YOLOv8n Open Images V7（有猎豹、花豹、狮子标签）、MegaDetector V6。
- **USB 或 Wi-Fi**：可用 USB-C 直连，也可以用 Wi-Fi（PTP-IP）连接，支持访问认证和 SSH 指纹固定。
- **稳定跟踪**：优先跟住当前这只动物，短暂遮挡不会跳走。需要重新选目标时，综合考虑面积、离画面中心的距离和检测分数。
- **安全的控制方式**：
  - 每次会话都从「仅取景」开始，点「开始辅助」后手机才发对焦指令，一键即可暂停。
  - 心跳中断就停止发指令；超过 500 ms 的旧画面不会触发移点。
- **取景预拍（实验性）**：把触发前 2 秒、触发后 1 秒的取景画面存成 JPEG 序列，放进手机相册。可以手动触发，也可以在跟随的动物突然动作时自动触发。
- **APK 自带运行环境**：内置最小的 Ubuntu 24.04 arm64 运行环境，不需要 Termux、BusyBox，也不用另装 Linux。

## 工作原理

```
 ┌──────────── Android 手机（已 root）─────────────────────────────────────┐
 │                                                                        │
 │  AlphaFocus App（Java）         Shizuku root 服务                       │
 │  ├─ 界面、预览、控制按钮   ◄──► └─ 启动私有的 Ubuntu 24.04 chroot        │
 │  └─ 可选 ncnn Vulkan（GPU）          └─ af_assist（C++）                │
 │            ▲                            ├─ 索尼 Camera Remote SDK       │
 │            │  预览画面 + 目标框         ├─ ncnn CPU 检测                 │
 │            └────────────────────────────┤─ 跟踪器 → 对焦点              │
 │                   （Unix socket）       │                              │
 └─────────────────────────────────────────┼──────────────────────────────┘
                                           │ USB-C / Wi-Fi（PTP-IP）
                                     ┌─────▼─────┐
                                     │ 索尼 α1   │  眼部识别 + 合焦
                                     └───────────┘
```

1. `af_assist` 通过索尼 Camera Remote SDK（CrSDK）从相机读取实时取景 JPEG。CrSDK 只有 Linux 版本，所以要在 chroot 里运行。
2. 每帧解码后，送入选定的 416×416 模型，丢掉非动物类别。
3. [`src/af_core.hpp`](src/af_core.hpp) 里的跟踪器选出目标并平滑位置，然后发出一条对焦区域指令。
4. App 通过 Unix socket 收到预览画面和目标框，画在屏幕上。

## 使用条件

| | |
| --- | --- |
| 相机 | 索尼 α1（ILCE-1），设为「PC 遥控」，打开实时取景 |
| 手机 | 已 root、可作 USB 主机（OTG）的 Android 12+ arm64 手机（开发用机：小米 17，骁龙 8 Elite Gen 5，Android 16） |
| root 桥接 | 用 root 启动的 [Shizuku](https://shizuku.rikka.app/) 13+，或 Sui。ADB 或无线调试模式不能用 |
| 索尼 SDK | [Camera Remote SDK](https://support.d-imaging.sony.co.jp/app/sdk/en/index.html) 的 **Linux ARMv8** 版。需要自行向索尼申请，本仓库和 APK **都不包含** |
| 存储空间 | 约 400 MB（导入时至少 160 MB 可用） |

## 快速上手

1. **安装 APK**：项目不发布正式 APK。可以[自己构建](#从源码构建)，或从本仓库的 GitHub Actions 下载调试包。
2. **授权并导入 SDK**：打开「α1 随行助手」，在 Shizuku 或 Sui 里授权。点「选择 linux_arm_v8 文件夹」，选中 SDK 的 `linux_arm_v8/` 目录（里面要有 `CrAdapter/`），等 Ubuntu 和模型自检通过。
   - App 会核对 SDK 全部 7 个库的 SHA-256，必须与构建 APK 时用的完全一致。
3. **设置相机**：选照片模式和 USB「PC 遥控」；用 Wi-Fi 时选「网络 → PC 遥控功能」。建议用 AF-C、「跟踪：定点」，并开启动物眼部识别。关掉其他遥控或导图应用。
4. **先看画面**：选好推理设备和模型，点「连接相机 · 仅取景」，确认画面流畅更新。这个模式下手机不发对焦指令。
5. **再开辅助**：把相机对准动物（对着另一块屏幕上的动物视频也行），点「开始辅助」。
   - 黄框是手机选中的动物，十字是建议的对焦点，两者都不代表相机已经合焦。
   - 观察相机自己的对焦框往哪里走；方向不对就点「暂停辅助」。

要把控制权交还给相机，点「停止并断开」。切到后台、锁屏或断线也会结束会话。

现场排查、Wi-Fi 设置和 GPU 的细节见 [Android 使用说明](android/README.md)。

## 检测模型

| 模型 | 跟踪的动物 | 说明 |
| --- | --- | --- |
| **YOLO11n**（默认） | COCO 的 10 类动物：鸟、猫、狗、马、羊、牛、象、熊、斑马、长颈鹿 | 最快，没有猎豹标签 |
| **YOLO11s** | 同样 10 类 | 约大 3.6 倍，建议配合 GPU。小米 17 GPU 上每帧约 27 ms（含解码和后处理） |
| **YOLOv8n OIV7** | [109 个 Open Images 动物标签](src/wildlife.hpp)，含猎豹、花豹、狮子 | 输出较大，可能较慢 |
| **MegaDetector V6**（YOLOv10 Compact） | 只有通用的 `animal` 类 | 只关心动物在哪、不区分物种时适用 |

所有模型都是固定 416×416 输入。切换模型要先点「停止并断开」，只暂停不够。

有猎豹标签不等于优先锁定猎豹。画面里有多只动物时，跟踪器会继续跟当前这只。动物只露出一部分时，任何模型都可能漏检或认错。

## 取景预拍

> 实验性功能，尚未在真机上验证。

α1 在按下快门之前不会生成全尺寸照片，SDK 也拿不到，所以「预拍」保存的是**取景画面**：和屏幕上看到的是同一路 JPEG，约 1024 像素宽、约 30 fps。适合事后回看动作瞬间，不能代替正式照片。

- **手动**：连上相机后，点「预拍」或按手机**音量键**（会话期间音量键只用来预拍）。保存触发前 2 秒和触发后 1 秒，约 90 张。
- **自动**：在首页勾选后，只在「开始辅助」期间生效。正在跟随的动物框突然移动或大小突变（起飞、起跑）时触发。
  - 要先稳定跟住 0.6 秒，两次触发至少间隔 4 秒。
  - 快速摇动相机也可能误触发，阈值还要实拍再调。
- **保存位置**：`DCIM/AlphaFocus/AF_日期_时间/`。原样保存，不重新压缩；触发那一帧的文件名带 `_T`。每段约 10–25 MB，剩余空间不足 200 MB 时不保存。
- **内存缓冲**：画面只缓存在内存里（最多约 64 MB），触发之前不会写手机存储。

## 从源码构建

构建在 Linux x86-64 上进行，所有程序都交叉编译成 arm64。

**准备工具**：JDK 21、Gradle 9.8.1、Android SDK 36、NDK 28.2.13676358、CMake 3.22.1，另外还要 clang、lld、ninja、`dpkg-deb`、Python 3.11 + [uv](https://docs.astral.sh/uv/)，以及 bubblewrap。

```bash
# 1. 下载并转换备选模型（按固定 SHA-256 校验，首次需要联网）
bash setup/convert-models.sh

# 2. 编译 Android GPU 用的 ncnn Vulkan
bash setup/build-vulkan.sh

# 3. 交叉编译 af_assist，打包 Ubuntu arm64 运行环境
export SONY_SDK_DIR=/path/to/crsdk        # 含 headers/ 和 linux_arm_v8/
bash setup/build-arm64.sh

# 4. 构建 APK
gradle -p android assembleDebug lintDebug
# → android/build/outputs/apk/debug/AlphaFocus-debug.apk
```

实际使用的版本请用 `assembleRelease` 构建，再用 `apksigner` 自己签名。完整步骤（包括模型转换沙箱的设置）见 [Android 使用说明](android/README.md#开发与复验)。

### 测试

以下测试不需要索尼 SDK，也不需要相机：

```bash
g++ -std=c++17 -Isrc tests/test_tracker.cpp -o build/test_tracker && build/test_tracker
g++ -std=c++17 -DSTUB -Isrc src/af_assist.cpp -o build/af_assist_stub && build/af_assist_stub
g++ -std=c++17 -Isrc tests/test_mobile.cpp src/mobile_session.cpp -pthread -o build/test_mobile && build/test_mobile
```

### CI

[`.github/workflows/android.yml`](.github/workflows/android.yml) 在每次推送和 PR 时运行上面的测试。

如果设置了仓库变量 `SDK_REPO` 和 secret `SDK_REPO_TOKEN`，还会构建调试版 APK：
- SDK 从单独的**私有**仓库检出，构建完就删除，不会进入缓存或产物。
- 构建后会核对 APK 里没有 SDK 文件，再把 APK 上传为构建产物。

配置步骤见 [Android 使用说明](android/README.md#用-github-actions-构建)。

## 目录结构

```
android/          Android App（Java）：界面、Shizuku root 服务、GPU 推理（NDK）
src/              C++ 核心
  af_core.hpp       目标选择与跟踪
  af_assist.cpp     在 chroot 里运行的主程序
  mobile_session.*  与 App 之间的控制和预览通道
  sony_camera.*     Camera Remote SDK 封装（USB / PTP-IP）
  ncnn_detector.*   用 ncnn 跑 YOLO / MegaDetector
  wildlife.hpp      动物标签表
setup/            构建、sysroot、打包和模型转换脚本
models/           自带的 YOLO11n 权重和模型声明
tests/            跟踪、会话和打包内容测试
tools/            离线检测和相机调试工具
third_party/      固定版本的 ncnn 源码
```

## 进度与计划

已在真机上验证（0.1.1 版本，小米 17 + α1，USB 连接）：
- 仅取景约 30 fps。
- 开启辅助后约 13 fps。
- 相机自身的自动对焦工作正常。

尚未在真机上验证：GPU 推理、Wi-Fi（PTP-IP）、取景预拍、端到端延迟、长时间运行的稳定性。

计划：
- [ ] 实测：端到端延迟、30 分钟稳定性、发热降频
- [ ] 支持 Camera Remote SDK 支持的其他索尼机身

## 参与贡献

欢迎提 Issue 和 PR。提交 PR 前请注意：

- 先跑上面不需要 SDK 的测试。改了 `src/af_core.hpp` 的话，一定要跑 `test_tracker` 和 `af_assist_stub`。
- **不要提交索尼 SDK、签名密钥或 APK。** 索尼的许可协议不允许再分发 SDK。
- `setup/models.sha256` 里的模型哈希不要随意改；只有在重新验证工具链和推理结果之后才能更新。

## 许可与第三方声明

AlphaFocus 是自由软件，采用 [GNU 通用公共许可证 v3.0（GPL-3.0）](LICENSE)。你可以按该许可证的条款再分发和修改本项目。本项目不提供任何担保。

自带和下载的组件各自适用自己的条款：

- **索尼 Camera Remote SDK**：专有软件，不包含在本项目中，需按索尼的许可自行获取。
- **Ultralytics YOLO11 / YOLOv8 权重**：AGPL-3.0，或 Ultralytics 商业许可。
- **MegaDetector V6**：AGPL-3.0。
- **Open Images 标注**：CC BY 4.0。
- **ncnn**：BSD-3-Clause。**libjpeg-turbo**：IJG / BSD。

详见 [models/NOTICE.md](models/NOTICE.md)。

AlphaFocus 是独立项目，与索尼无关，也未获索尼认可。「Sony」和「α」是索尼集团的商标。
