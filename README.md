<div align="center">

# AlphaFocus

**On-device wildlife detection that steers the Sony α1's focus point from an Android phone**

English · [简体中文](README.zh-CN.md)

![version](https://img.shields.io/badge/version-0.4.1-blue)
![platform](https://img.shields.io/badge/platform-Android%2012%2B%20(root)-3ddc84)
![camera](https://img.shields.io/badge/camera-Sony%20%CE%B11%20(ILCE--1)-black)
![license](https://img.shields.io/badge/license-GPL--3.0-blue)
![status](https://img.shields.io/badge/status-experimental-orange)

</div>

When you shoot wildlife through grass and branches, the camera often focuses on the foreground. AlphaFocus reads the α1's live view on a rooted Android phone, finds and tracks animals with a local detection model, and moves the camera's AF area onto the target.

**The phone only picks where to focus. The α1 still does eye detection and focusing. AlphaFocus never half-presses or fires the shutter.**

> [!WARNING]
> This is experimental software for personal testing. It needs root, runs a Linux chroot on your phone, and controls your camera over USB or Wi-Fi. Do not use it for a shot you cannot afford to miss.

## Contents

- [Features](#features)
- [How it works](#how-it-works)
- [Requirements](#requirements)
- [Getting started](#getting-started)
- [Detection models](#detection-models)
- [Live-view pre-capture](#live-view-pre-capture)
- [Building from source](#building-from-source)
- [Project layout](#project-layout)
- [Status and roadmap](#status-and-roadmap)
- [Contributing](#contributing)
- [License and third-party notices](#license-and-third-party-notices)

## Features

- **Fully offline.** Detection, tracking and camera control all run on the phone. No network is needed in the field.
- **Two inference backends.** ncnn on the CPU (default), or ncnn with Vulkan on the GPU through the Android NDK.
- **Four switchable models.** YOLO11n, YOLO11s, YOLOv8n Open Images V7 (has cheetah, leopard and lion labels) and MegaDetector V6.
- **USB or Wi-Fi.** Connect over USB-C, or over Wi-Fi with PTP-IP, including access authentication and SSH fingerprint pinning.
- **Stable target tracking.** It prefers the animal it is already following and survives short occlusions. When it has to pick a new target, it weighs size, distance from the centre and score.
- **Safe controls.**
  - Every session starts in view-only mode. The phone sends AF commands only after you tap *Start assist* (开始辅助), and one tap pauses them.
  - Commands stop if heartbeats stop. Frames older than 500 ms never move the AF point.
- **Live-view pre-capture (experimental).** Save the 2 s before and 1 s after a trigger as a JPEG sequence in the phone's gallery. Trigger it by hand or automatically when the tracked animal suddenly moves.
- **Self-contained APK.** The APK ships a minimal Ubuntu 24.04 arm64 runtime, so you do not need Termux, BusyBox or a separate Linux install.

## How it works

```
 ┌──────────── Android phone (rooted) ────────────────────────────────────┐
 │                                                                        │
 │  AlphaFocus app (Java)          Shizuku root service                   │
 │  ├─ UI, preview, controls  ◄──► └─ starts a private Ubuntu 24.04 chroot│
 │  └─ optional ncnn Vulkan (GPU)       └─ af_assist (C++)                │
 │            ▲                            ├─ Sony Camera Remote SDK      │
 │            │  preview + target box      ├─ ncnn CPU detector           │
 │            └────────────────────────────┤─ tracker → AF point          │
 │                     (Unix sockets)      │                              │
 └─────────────────────────────────────────┼──────────────────────────────┘
                                           │ USB-C / Wi-Fi (PTP-IP)
                                     ┌─────▼─────┐
                                     │ Sony α1   │  eye AF + focusing
                                     └───────────┘
```

1. `af_assist` pulls live-view JPEGs from the camera through Sony's Camera Remote SDK (CrSDK), which only ships for Linux. This is why it runs in a chroot.
2. Each frame is decoded and run through the selected 416×416 model. Non-animal classes are dropped.
3. The tracker in [`src/af_core.hpp`](src/af_core.hpp) picks a target and smooths its position, then sends one AF-area command.
4. The app receives the preview and target box over a Unix socket and draws them on screen.

## Requirements

| | |
| --- | --- |
| Camera | Sony α1 (ILCE-1), set to PC Remote, with live view on |
| Phone | Rooted Android 12+ arm64 phone that works as a USB host (developed on a Xiaomi 17, Snapdragon 8 Elite Gen 5, Android 16) |
| Root bridge | [Shizuku](https://shizuku.rikka.app/) 13+ started with root, or Sui. ADB and wireless-debugging mode do not work |
| Sony SDK | The **Linux ARMv8** build of [Camera Remote SDK](https://support.d-imaging.sony.co.jp/app/sdk/en/index.html). You must obtain it from Sony yourself; it is **not** included in this repo or the APK |
| Storage | About 400 MB free (at least 160 MB during import) |

## Getting started

1. **Install the APK.** No release APK is published. [Build one yourself](#building-from-source) or download a debug build from this repo's GitHub Actions.
2. **Grant root and import the SDK.** Open *α1 随行助手*, allow it in Shizuku/Sui, then tap *Select linux_arm_v8 folder* (选择 linux_arm_v8 文件夹) and choose the SDK's `linux_arm_v8/` directory (with `CrAdapter/` inside). Wait for the Ubuntu and model self-checks to pass.
   - The app checks the SHA-256 of all 7 SDK libraries. They must match the ones the APK was built with.
3. **Set up the camera.** Use stills mode with USB *PC Remote* (or *Network → PC Remote* for Wi-Fi). AF-C with *Tracking: Spot* and animal eye AF is recommended. Close other tethering apps.
4. **Check the preview first.** Pick the inference device and model, then tap *Connect · view only* (连接相机 · 仅取景). Make sure the preview updates smoothly. In this mode the phone sends no AF commands.
5. **Then enable assist.** Point the camera at an animal (a video on another screen works) and tap *Start assist*.
   - The yellow box is the animal the phone picked, and the crosshair is the suggested AF point. Neither confirms that the camera has focused.
   - Watch where the camera's own AF area goes. If it goes the wrong way, tap *Pause* (暂停辅助).

To hand control back, tap *Stop & disconnect* (停止并断开). Sending the app to the background, locking the screen or losing the link also ends the session.

The app's interface is in Chinese; the names above are its button labels. Field troubleshooting, Wi-Fi setup and GPU details are in the [Android guide](android/README.md) (in Chinese).

## Detection models

| Model | Animals it tracks | Notes |
| --- | --- | --- |
| **YOLO11n** (default) | 10 COCO animals: bird, cat, dog, horse, sheep, cow, elephant, bear, zebra, giraffe | Fastest. No cheetah label |
| **YOLO11s** | Same 10 classes | About 3.6× larger; recommended with GPU. On Xiaomi 17 GPU: ~27 ms/frame end to end |
| **YOLOv8n OIV7** | [109 Open Images animal labels](src/wildlife.hpp), incl. cheetah, leopard, lion | Larger output, may be slower |
| **MegaDetector V6** (YOLOv10 Compact) | Generic `animal` class only | Good when you only care *where* an animal is |

All models take a fixed 416×416 input. To switch models, tap *Stop & disconnect* first; pausing is not enough.

Even with a cheetah label, the tracker does not prefer cheetahs. With several animals in frame it stays on the current one. Any model may miss or mislabel an animal that is partly hidden.

## Live-view pre-capture

> Experimental, not yet tested on a real camera.

The α1 does not create a full-resolution image before the shutter is pressed, and the SDK cannot get one. So pre-capture saves **live-view frames**: the same JPEG stream you see on screen, about 1024 px wide at about 30 fps. It is meant for reviewing a moment of action, not for replacing real photos.

- **Manual:** while connected, tap *Pre-capture* (预拍) or press a **volume key**. During a session the volume keys only trigger pre-capture. It saves the 2 s before and the 1 s after the trigger, about 90 frames.
- **Automatic:** enable it on the setup screen. It works only while assist is on, and fires when the tracked animal's box suddenly moves or changes size (take-off, sprint).
  - The target must be tracked steadily for 0.6 s first, and two triggers are at least 4 s apart.
  - Panning the camera quickly can also trigger it. The thresholds still need tuning in the field.
- **Where it saves:** `DCIM/AlphaFocus/AF_<date>_<time>/`. Frames are stored as-is, without re-encoding, and the trigger frame's file name ends in `_T`. Each clip is about 10–25 MB. Nothing is saved when less than 200 MB is free.
- **Memory:** frames are buffered in memory only (up to about 64 MB), so nothing is written until a trigger.

## Building from source

The build runs on Linux x86-64 and cross-compiles everything for arm64.

**Prerequisites:** JDK 21, Gradle 9.8.1, Android SDK 36, NDK 28.2.13676358 and CMake 3.22.1. You also need clang, lld, ninja, `dpkg-deb`, Python 3.11 with [uv](https://docs.astral.sh/uv/), and bubblewrap.

```bash
# 1. Download and convert the alternative models (pinned by SHA-256; needs network once)
bash setup/convert-models.sh

# 2. Build ncnn with Vulkan for the Android GPU path
bash setup/build-vulkan.sh

# 3. Cross-compile af_assist and package the Ubuntu arm64 runtime
export SONY_SDK_DIR=/path/to/crsdk        # contains headers/ and linux_arm_v8/
bash setup/build-arm64.sh

# 4. Build the APK
gradle -p android assembleDebug lintDebug
# → android/build/outputs/apk/debug/AlphaFocus-debug.apk
```

For a build you will actually use, run `assembleRelease` and sign the APK yourself with `apksigner`. See the [Android guide](android/README.md#开发与复验) for the full steps, including how the model-conversion sandbox is set up.

### Tests

These need neither the Sony SDK nor a camera:

```bash
g++ -std=c++17 -Isrc tests/test_tracker.cpp -o build/test_tracker && build/test_tracker
g++ -std=c++17 -DSTUB -Isrc src/af_assist.cpp -o build/af_assist_stub && build/af_assist_stub
g++ -std=c++17 -Isrc tests/test_mobile.cpp src/mobile_session.cpp -pthread -o build/test_mobile && build/test_mobile
```

### CI

[`.github/workflows/android.yml`](.github/workflows/android.yml) runs the tests above on every push and pull request.

If the repository variable `SDK_REPO` and the secret `SDK_REPO_TOKEN` are set, it also builds the debug APK:
- It checks the SDK out from a separate **private** repository and deletes it after the build. The SDK never goes into a cache or artifact.
- It verifies that the APK contains no SDK files, then uploads the APK as a build artifact.

Setup steps are in the [Android guide](android/README.md#用-github-actions-构建).

## Project layout

```
android/          Android app (Java): UI, Shizuku root service, GPU path (NDK)
src/              C++ core
  af_core.hpp       target selection and tracking
  af_assist.cpp     main program running in the chroot
  mobile_session.*  control and preview channel to the app
  sony_camera.*     Camera Remote SDK wrapper (USB / PTP-IP)
  ncnn_detector.*   YOLO / MegaDetector inference with ncnn
  wildlife.hpp      animal label tables
setup/            build, sysroot, packaging and model-conversion scripts
models/           bundled YOLO11n weights and model notices
tests/            tracker, session and payload tests
tools/            offline detection and camera debugging tools
third_party/      pinned ncnn source
```

## Status and roadmap

Verified on hardware (version 0.1.1, Xiaomi 17 + α1 over USB):
- View-only preview at about 30 fps.
- About 13 fps with assist on.
- The camera's own AF kept working normally.

Not yet verified on hardware: GPU inference, Wi-Fi (PTP-IP), pre-capture, end-to-end latency and long-run stability.

Planned:
- [ ] Field measurements: end-to-end latency, 30-minute stability, thermal throttling
- [ ] Support for other Sony bodies supported by the Camera Remote SDK

## Contributing

Issues and pull requests are welcome. Before you open a PR:

- Run the SDK-free tests above. If you change `src/af_core.hpp`, run `test_tracker` and `af_assist_stub`.
- **Never commit the Sony SDK, signing keys or APKs.** Sony's license does not allow redistributing the SDK.
- Keep model hashes in `setup/models.sha256` unchanged unless you have re-verified the toolchain and inference results.

## License and third-party notices

AlphaFocus is free software, licensed under the [GNU General Public License v3.0](LICENSE). You may redistribute and modify it under the terms of that license. It comes with no warranty.

Bundled and downloaded components have their own terms:

- **Sony Camera Remote SDK:** proprietary, not included. Obtain it from Sony under their license.
- **Ultralytics YOLO11 / YOLOv8 weights:** AGPL-3.0 or an Ultralytics commercial license.
- **MegaDetector V6:** AGPL-3.0.
- **Open Images annotations:** CC BY 4.0.
- **ncnn:** BSD-3-Clause. **libjpeg-turbo:** IJG / BSD.

See [models/NOTICE.md](models/NOTICE.md) for details.

AlphaFocus is an independent project. It is not affiliated with or endorsed by Sony. "Sony" and "α" are trademarks of Sony Group Corporation.
