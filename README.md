# sony-a1-assisted-focus

在 root 过的安卓手机上，读取索尼 A1 的实时画面，用 YOLO11n 识别动物，把相机的对焦点移到目标动物身上；合焦和眼部识别仍由相机完成。

手机首选 [Android 离线安装与验收](android/README.md)。仅支持 root 模式 Shizuku，尚待小米 17 + ILCE-1 实机验收。旧命令行路线和研究记录见 [HANDOFF.md](HANDOFF.md)。

```
src/af_core.hpp          目标选择/跟踪/主循环（与 SDK 无关）
src/ncnn_detector.*      IDetector：libjpeg-turbo + ncnn + YOLO11n
src/af_assist.cpp        主程序（-DSTUB 为逻辑回归测试）
tests/test_tracker.cpp   跟踪逻辑测试
tools/detect_jpeg.cpp    对 JPEG 离线检测、出画框图
models/                  yolo11n 416×416 ncnn 模型（AGPL-3.0，来自 Ultralytics）
third_party/             ncnn 20261020 源码（离线编译用）
setup/                   手机端：环境检查、建 chroot、装依赖、编译、USB 检查
```

索尼 Camera Remote SDK 受许可协议限制，不放进本仓库（放在 `sdk/` 下会被 `.gitignore` 忽略）。
