# AlphaFocus · 索尼 α1 随行助手

拍野生动物时，α1 有时会对焦在前景的枝叶上。AlphaFocus 通过 USB 读取相机实时画面，在手机上检测、跟踪动物，把对焦区域移到目标身上。**手机选点，α1 负责眼部识别和合焦。助手不会模拟半按或触发快门。**

**0.1.1 实测**：Kelly 用已 root 的小米 17（Android 16）直连 Sony α1（ILCE-1），仅取景约 **30 fps**，开启辅助后约 **13 fps**，并确认机身自动对焦正常。这是该组合的实测反馈，尚未测量端到端延迟和长时间运行时的发热、降频情况。

## 出发前准备

- **相机和线材**：Sony α1、支持数据传输的 USB-C 线，手机作为 OTG 主机。
- **手机**：已 root 的小米 17。通过 root 启动 Shizuku 13+；如果已有 Sui 提供 Shizuku API 13+，无需另装管理器。ADB 或无线调试模式不适用。
- **软件**：可信的签名 APK（可[从源码构建](#从源码构建)）和自行向 Sony 申请的 Camera Remote SDK（CrSDK）。仓库和 APK 都不含 Sony SDK。将 `linux_arm_v8/` 整个目录私下复制到手机本地，保留 `CrAdapter/`。导入时会核对 7 个库的 SHA-256，必须与构建 APK 时的版本一致。

APK 内置最小 Ubuntu 24.04 arm64 运行环境。Android 负责界面和授权，Shizuku 的 root 服务启动 Ubuntu chroot，CrSDK 在其中与相机通信，ncnn 在 CPU 上运行检测模型。手机无需另装 Ubuntu，拍摄时无需联网。

## 第一次试拍

1. **先不接相机。** 安装 APK，打开「α1 随行助手」，在 Sui 或 Shizuku 弹窗中授权。留出至少 160 MB 可用空间，点「选择 linux_arm_v8 文件夹」，等 Ubuntu 和模型自检通过。
2. **配置机身。** 选照片模式、USB「PC 遥控」，开启实时取景。建议用 AF-C、「跟踪：定点」和动物眼部识别。退出其他遥控或导图应用，再用 USB 直连。
3. **先看画面。** 点「连接相机 · 仅取景」，确认画面连续更新约 30 秒。此时手机不发对焦指令。
4. **再试移点。** 在另一块屏幕上播放动物视频，将相机对准屏幕，点「开始辅助」。黄框是手机选中的动物，十字是建议对焦点，**不是机身合焦确认**。观察机身实际对焦位置是否跟着动物移动；方向不对就暂停。

**需要接手时**，点「暂停辅助」，等确认后手机停止发送新指令，保留取景；已经发给 SDK 的指令无法撤回。要交还机身控制，点「停止并断开」。切到后台、锁屏或断线都会结束会话，手动重连后仍从仅取景开始。手机无响应时先拔线，改用机身操作。

遇到授权失败、SDK 校验不通过或没有画面，见 [Android 现场排查](android/README.md#现场排查)。

## 拍猎豹时，模型能做什么？

0.1.1 使用 **Ultralytics YOLO11n**（416 × 416，AGPL-3.0），只保留 COCO 中的 10 类动物。斑马、大象有对应标签，猎豹没有。猎豹可能被误认成其他动物，仍可参与选点，也可能漏检。多只动物同框时，助手优先跟随上一只；重新选目标时，更偏向面积大、靠近画面中心、检测分数高的动物。

[0.2.0 模型选择提案（PR #3）](https://github.com/kellyiscute/sony-a1-assisted-focus/pull/3) 保留 YOLO11n 作为默认模型，另提供两个备选模型，需「停止并断开」后再切换。**0.1.1 不支持切换。**

- **YOLOv8n OIV7**：有猎豹、花豹和狮子等标签，但不会优先锁定猎豹。
- **MegaDetector V6 YOLOv10 Compact**：只用 `animal` 类选点，适合只关心动物位置、不区分物种的场景。

动物只露出半身或被草遮挡时，仍可能漏检或选错目标。新模型的真机帧率和野外跟焦效果还需单独验证。

## 从源码构建

在 Linux x86-64 上按 [Android 构建与复验说明](android/README.md#开发与复验) 准备工具链。首次构建需联网下载公开依赖。设置 `SONY_SDK_DIR` 指向含 `headers/` 和 `linux_arm_v8/` 的私有 SDK 根目录，`ANDROID_HOME` 指向 Android SDK。构建 0.1.1 时，在仓库根目录运行：

```bash
bash setup/build-arm64.sh
gradle -p android assembleDebug lintDebug
```

调试包位于 `android/build/outputs/apk/debug/AlphaFocus-debug.apk`。实际试用请改用 `assembleRelease`，再用 `apksigner` 在本机签名。只给可信应用授予 root 权限；请勿上传 SDK、签名密钥或分发试用包。

实现细节：[目标选择与跟踪](src/af_core.hpp) · [取景与辅助控制](src/mobile_session.cpp) · [相机通信](src/sony_camera.cpp) · [早期实验记录](HANDOFF.md)
