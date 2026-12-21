# α1 随行助手 · 离线试用

**0.2.0 实验版，新增模型尚未用小米 17 和 ILCE-1 真机验证。** 先试取景，再开辅助。APK 自带最小 Ubuntu 24.04 arm64 用户空间、依赖、程序、CPU ncnn 和三个 416 模型；不含 Sony SDK。不需要 Termux、BusyBox、下载系统或手机编译。仅供持有对应授权的本人测试，勿分发 APK、SDK 或模型。

## 从 0.1.1 升级与离线切换

1. 停止并断开，确认本地仍有原 `linux_arm_v8` 目录，再用同签名 APK 覆盖安装（版本码 2 → 3）。**需重新选择一次该目录**，旧环境不会被覆盖。请勿卸载或删除 SDK 文件。建议安装前留 300 MB，导入时需至少 160 MB 可用空间。
2. 首页点选模型，选择会保存在本机。连接后顶部显示会话模型；默认仅取景，按「开始辅助」才推理。切换须「停止并断开」，仅暂停不行。新连接只加载一个模型，清空跟踪状态，不自动恢复发令。若不满意，直接选回 YOLO11n；Android 通常不允许用旧 APK 覆盖降级。
3. 三种模式仍按位置、面积和分数跟踪任意入选动物，不偏向猎豹、不显示物种鉴定结果。人体、车辆标签不参与选点，但误识别仍可能发生。身体框不是眼睛。

| 模型 | 选点范围 |
| --- | --- |
| YOLO11n（默认） | 原始 COCO 十类：鸟、猫、狗、马、羊、牛、象、熊、斑马、长颈鹿 |
| YOLOv8n OIV7 | 601 类中保留 [109 个动物标签](../src/wildlife.hpp)，含 Cheetah 106、Leopard 307、Lion 313、Antelope 9、Rhinoceros 422 等。输出较大，可能较慢 |
| MegaDetector V6 YOLOv10 Compact | 3 类中只保留 animal 0；不区分动物种类，排除 person 1、vehicle 2 |

## 首次安装

1. 将 APK 及自己合法取得的 `sdk/linux_arm_v8/` **整个目录**私下复制到手机本地，例如 `Documents/linux_arm_v8`。选择子目录而不是存储根目录。不要把私有库发到仓库或对话。目录必须包含 `libCr_Core.so`、`libmonitor_protocol.so`、`libmonitor_protocol_pf.so`，以及 `CrAdapter/` 下的 `libCr_PTP_USB.so`、`libCr_PTP_IP.so`、`libusb-1.0.so`、`libssh2.so`。版本由构建时七个文件的 SHA-256 精确限定，不是任选一个 ARM SDK。
2. 安装 APK。如果已有 **Sui** 提供的 Shizuku API 13+，无需另装管理器；否则用 KernelSU / SukiSU 授权 **Shizuku 13+**，让它“通过 root 启动”。打开随行助手，在 Sui 或 Shizuku 弹窗中授权本 App。拒绝后可点连接重试。ADB / 无线调试 UID 2000 不可用。重启后检查服务是否已启动。
3. 留至少 160 MB 可用空间。点「选择 linux_arm_v8 文件夹」并允许访问该目录。App 只打开指定的七个文件，经文件描述符交接。安装在独立的 `/data/local/alphafocus/<版本>/`，逐文件检查大小和 SHA-256。在私有挂载空间里启动实际 chroot，试加载 USB 适配库、解码自生成灰色 JPEG 并依次自检全部三个模型。成功后才切换到新目录；失败后重选。无需插相机。
4. 该目录不属于 Android 应用数据，卸载 APK 不会自动删除它。首版不提供自动清理旧版本；不要删除其他 chroot。App 不开网络端口，不请求联网、相机或全盘存储权限。

## 第一次连线

1. 相机选照片、USB PC 遥控（非 MTP、USB 串流），开启实时取景，AF-C、跟踪：定点、动物眼部识别。用支持数据的 USB-C 线直连，手机做 OTG 主机。退出其他遥控或导照片程序。
2. 点「连接相机 · 仅取景」。依次观察 Sony USB `054c`、SDK 已连接、画面和连续递增的帧号。**看到 USB 不等于能占用设备，看到画面不等于能控焦。** 先连续观察 30 秒，转动手机检查比例。若有配套 RemoteCli，用它单独做 USB 和取景对照，不能同时连接。
3. 用另一块屏幕播放动物视频，点「开始辅助」。黄框和十字是当前目标与建议点，不是机身回报。观察相机实际焦点有无移动、方向是否正确、能否启动跟踪。首版只写 AF 区域位置，坐标暂按 639×479、`(x << 16) | y`，不切换机身优先级、不按 S1、不拍照。需另用 `af_poke` 在受控环境核对中心和四角。若不匹配，停用辅助，仅取景。
4. 「暂停辅助」等待程序确认后停止发令，保留取景；已经进入 SDK 的一次调用不可撤销。要完全交还机身，点「停止并断开」。离开前台、锁屏、授权丢失或断线时结束会话。重连需手动，默认只取景。若手机异常，先拔线，切回机内跟踪定点 S、灵敏度 1、手动半按。

## 现场排查

| 现象 | 下一步 |
| --- | --- |
| 无授权、UID 2000、绑定超时 | 确认 Shizuku 以 root 启动、允许本 App，重开 App；记录 Shizuku 版本和日志。 |
| 校验失败 | 确认目录包含全部七个原版文件。版本变更需重新构建，不关闭校验。 |
| 32、34–39 | 分别检查挂载命名空间、proc/sys、设备、USB、chroot、能力限制。记录页大小及拒绝信息。**不**修改 SELinux、分区或系统应用。 |
| 20、40、41、127 | 自检、执行权限或加载器失败。核对 ARM64、页大小、动态依赖、文件执行策略。 |
| 21、无首帧、画面过期 | 查 OTG、线、遥控模式、机身实时取景、USB 占用、SDK 与机身固件兼容性；断开再连。43 表示子进程超时强制结束，检查机身。 |
| AF 写入失败或框不跟 | 停用辅助，检查区域是否可写、位置编码、是否需要 PC 优先、遥控触摸或半按；不要猜测机身已跟踪。 |

## 开发与复验

Linux x86-64，Python 3、curl、dpkg-deb、Clang/LLD、CMake、Ninja、pkg-config、readelf。构建机还需 JDK 21、Gradle 9.8.1、Android SDK 36 / Build Tools 36、NDK 28.2.13676358、SDK CMake 3.22.1。首次构建需联网下载公开依赖；手机运行离线。不要在不受信任的构建环境中放入 SDK。

先从仓库根目录用 `uv`、`bubblewrap`（需允许非特权用户命名空间）准备两个备选模型。使用独立的 Python 3.11 环境和全新构建目录，不放任何凭据、私有 SDK 或签名文件。来源和许可见 [NOTICE](../models/NOTICE.md)。仅从官方地址下载并核对固定 SHA-256；转换在无网络、无用户主目录的命名空间中执行，仅允许列出的 PyTorch / Ultralytics 层，使用 `weights_only=True`。不要为兼容其他检查点禁用这些限制。原始与中间文件在 `build/models/`，导出文件在 `models/`，不提交。转换、打包各自核验 [六个模型文件](../setup/models.sha256)，若不一致需重新验证工具链和推理结果，不要直接修改哈希。

```bash
export MODEL_VENV="$PWD/build/converter"
uv venv --python 3.11 "$MODEL_VENV"
uv pip install --python "$MODEL_VENV/bin/python" --only-binary :all: \
    torch==2.9.1+cpu torchvision==0.24.1+cpu --index https://download.pytorch.org/whl/cpu
uv pip install --python "$MODEL_VENV/bin/python" --only-binary :all: ultralytics==8.4.251 pnnx==20261020
bash setup/convert-models.sh
```

均为 RGB、等比缩放、灰色 114 补齐、除以 255。固定输出 `out0` 为 `[4+类别数,3549]`，前四行是像素 `cx,cy,w,h`，后续为 sigmoid 分数。MDv6 采用 Ultralytics ncnn 对应的 one-to-many 分支，**不是**含 TopK 的 end-to-end `xyxy` 输出。两个备选模型先取每个候选的最高分类再过滤动物；原模型仍取最高动物类。保留分数 >0.25，按动物跨类 NMS（IoU 0.5），跟踪器另检查 ≥0.35 和面积。形状不符时自检失败，运行时暂停辅助。

```bash
export SONY_SDK_DIR=/absolute/path/to/sdk
export ANDROID_HOME="$HOME/Android/Sdk"
bash setup/build-arm64.sh
gradle -p android assembleDebug lintDebug
```

调试 APK 在 `android/build/outputs/apk/debug/AlphaFocus-debug.apk`。实际试用请用 `assembleRelease` 并通过 Android `apksigner` 在本机签署 `android/build/outputs/apk/release/AlphaFocus-release-unsigned.apk`。不要提交签名密钥。`build/mobile/assets/ubuntu.zip` 已嵌入 APK，不需单独安装。它是逐个 ELF 依赖收集的 Ubuntu 运行环境，不是通用发行版，没有 shell 或包管理器。`setup/noble-arm64.lock` 取自经 Ubuntu Archive 2018 签名核验的 Noble / Noble Updates main、universe arm64 索引；旧版本下架需重新验证官方索引和 SHA-256 再更新锁文件。

```bash
mkdir -p build/check
javac -d build/check tests/CheckPayload.java android/src/main/java/app/alphafocus/Entry.java build/mobile/java/app/alphafocus/Payload.java
java -cp build/check app.alphafocus.CheckPayload android/build/outputs/apk/debug/AlphaFocus-debug.apk "$(mktemp -d)" "$SONY_SDK_DIR/linux_arm_v8"
```

原有 x86-64 ncnn、libturbojpeg 开发库就绪后，`cmake -S . -B build -DSONY_SDK_DIR="$SONY_SDK_DIR"`，`cmake --build build`，运行 `build/test_tracker`、`build/af_assist_stub`、`build/test_mobile`。另可设 `LD_LIBRARY_PATH="$SONY_SDK_DIR/linux_x86_64/CrAdapter"` 运行 `build/af_assist --self-test`，不连接相机。

从仓库根目录运行 `build/test_models` 验证标签、跟踪器、空场和形状拒绝。`build/detect_jpeg --model oiv7 frame.jpg`、`build/af_assist --self-test mdv6` 支持 `yolo11`（默认）、`oiv7`、`mdv6`。不要只用 `-m` 替换另一个模型的文件。

### 边界与测量

- 普通 Java Activity 只在前台持有会话，不开后台常驻服务。只通过 Shizuku root UserService；Binder 只接收固定操作和描述符。子进程新建私有挂载空间、只读映射 proc/sys，映射 null、urandom 和实际运行时的 USB 总线，进入真 chroot 并限制能力。进程结束由内核回收挂载。**chroot 不是安全沙箱**，只可使用自己可信的签名 APK 和 SDK。
- `af_assist --mobile` 默认暂停；只在开启辅助时解码并推理。控制和预览用两对已连接 Unix socket，确认与心跳不排在大图后。一次发送中的 JPEG 外只保留一个最新待发帧；界面也只取最新解码结果。心跳 250 ms，超过 1.5 s 无心跳停止控制；500 ms 过期帧不发 AF，取景过期约 900 ms 时 UI 清空并断开。前台断开控制后等待约 3.5 s，再强制结束卡住的 SDK。未发 S1，故无需释放模拟半按。
- 取帧、解码、推理（含预处理）、AF 调用是本进程分段耗时，不含传感器曝光和机身执行。`fps` 是处理帧率；丢预览为发送端覆盖次数，不是 USB 丢帧。默认 CPU 4 线程；用 `detect_jpeg -t 2/4/6` 分别测同一批真实 JPEG，记录温度和降频。用另一设备同时拍摄入画和机身响应来量端到端。目标：≥10 fps、移点 ≤0.5 秒、空场零指令、半秒遮挡不跳、30 分钟稳定。以上均待真机测量。
