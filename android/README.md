# α1 随行助手 · 离线试用

**0.4.1 实验版，GPU 推理和 Wi-Fi（PTP-IP）连接尚未用小米 17 和 ILCE-1 真机验证。** 先试取景，再开辅助。APK 自带最小 Ubuntu 24.04 arm64 用户空间、依赖、程序、四个 416 模型，以及 Linux 内 CPU ncnn；Vulkan GPU 版本在 APK 的 Android 原生库里。不含 Sony SDK。不需要 Termux、BusyBox、下载系统或手机编译。仅供持有对应授权的本人测试，勿分发 APK、SDK 或模型。

## 从 0.1.1 升级与离线切换

1. 停止并断开，再用同签名 APK 覆盖安装（0.2.0 → 0.4.1 版本码 3 → 8，0.3.x → 0.4.1 为 4–6 → 8）。**需重新选择一次原 `linux_arm_v8` 目录**：0.4.1 改了 chroot 内的程序（加入 PTP-IP）并新增 YOLO11s 模型，运行环境版本随之变化；旧环境保留、不会被覆盖。请勿卸载或删除 SDK 文件。建议安装前留 400 MB，导入时需至少 160 MB 可用空间。
2. 首页选「推理设备」和模型，两项都会保存在本机。连接后顶部显示会话模型；默认仅取景，按「开始辅助」才推理。切换须「停止并断开」，仅暂停不行。新连接只加载一个模型，清空跟踪状态，不自动恢复发令。若不满意，直接选回 YOLO11n；Android 通常不允许用旧 APK 覆盖降级。
3. 四种模式仍按位置、面积和分数跟踪任意入选动物，不偏向猎豹、不显示物种鉴定结果。人体、车辆标签不参与选点，但误识别仍可能发生。身体框不是眼睛。

| 模型 | 选点范围 |
| --- | --- |
| YOLO11n（默认） | 原始 COCO 十类：鸟、猫、狗、马、羊、牛、象、熊、斑马、长颈鹿 |
| YOLOv8n OIV7 | 601 类中保留 [109 个动物标签](../src/wildlife.hpp)，含 Cheetah 106、Leopard 307、Lion 313、Antelope 9、Rhinoceros 422 等。输出较大，可能较慢 |
| MegaDetector V6 YOLOv10 Compact | 3 类中只保留 animal 0；不区分动物种类，排除 person 1、vehicle 2 |
| YOLO11s（建议配合 GPU） | 与 YOLO11n 相同的 COCO 十类；Ultralytics 官方 yolo11s.pt 经 `setup/convert-models.sh` 导出为 416 输入。小米 17 GPU 重放每帧含前后处理约 27 ms（YOLO11n 约 19 ms），CPU 下明显更慢 |

## 推理设备：CPU 与 GPU

首页「推理设备」只有两个选项，默认 **CPU**，与 0.2.0 相同：模型在 Ubuntu chroot 里用 ncnn CPU 推理，连接相机时才加载。

选 **GPU · Vulkan** 后，App 立刻在 **Android 原生层**开始准备：从 APK 解出所选模型的 `param`/`bin` 到应用缓存目录，加载 ncnn Vulkan，再用空白帧连续跑三次推理完成预热，随后删除缓存里的模型文件。整个准备过程在后台线程，界面可继续操作；状态显示「GPU 准备中 / GPU 已就绪 / GPU 加载或推理失败」。

- **第一次准备某个模型需要二三十秒**（小米 17 重放：YOLO11n 23.6 秒、MDv6 19.7 秒、OIV7 31.1 秒），几乎全部花在编译 GPU 着色器、创建管线上，初始化 Vulkan 只要约 50 ms。成功后用 ncnn 自带的 `PipelineCache` 把着色器和驱动管线缓存存到 App 私有目录 `files/gpu/<模型>.cache`（约 1.7 MB），之后再准备同一模型时加载约 0.13–0.16 秒，加预热共约 0.4–0.6 秒。缓存带 ncnn 版本、着色器源码哈希、整体哈希和驱动 UUID 校验，不匹配（如系统更新驱动）时自动重新编译并重写。进入 App 就按上次选择自动准备，提前打开 App、等就绪后再连线即可。
- **准备进度是真实的**：界面显示已用秒数和当前步骤（解压模型 → 初始化 Vulkan → 读取网络结构 → 读取权重并创建 GPU 管线，附已读 MB → 预热 1–3 帧 → 首次另有「保存着色器缓存」）。已读 MB 只表示读了多少权重，**不是时间百分比**：首次准备时前 10% 的权重就要约 9 秒。「预计还需」只取本机上次同一模型、同一缓存状态的实测总用时；没有记录时显示「暂无预计时间」，超过上次用时会直接写「已超过上次用时」，不会停在 99%。
- **黄色主按钮在准备时变成进度条**：灰色底，黄色填充表示进度。本机第一次准备某模型（同一缓存状态）时，按钮写「进度 xx%」，按已完成步骤和已读权重计，不是时间比例；之后按钮写「预计 xx%」，把当前真实进度对照本机上次准备时记录的「进度—用时」曲线换算成时间比例。两种情况都显示已用秒数；超过上次总用时会写「已超上次」，不会假装停在 99%。旁边的「取消 GPU 准备」和切回 CPU 一直可用。
- **准备中可以点「取消 GPU 准备」**：在下一次读权重或下一帧预热时停止，状态变为「已取消」，可点「重新准备 GPU」或切回 CPU。初始化 Vulkan 和读取结构这两步本身不可中断，但都在 0.1 秒内。
- **准备期间「连接相机」按钮不可用**，避免准备好之前就开始会话。可以随时点回 CPU，CPU 不受影响。
- 会话中的推理帧从 Ubuntu chroot 经本地 socket 送到 Android 侧 Vulkan，结果再送回 chroot 里的对焦逻辑，AF 指令仍由 chroot 通过 CrSDK 发出；GPU 用的是 Android 已加载的 Vulkan 驱动，不是 chroot 里的 glibc 程序。会话顶部显示「GPU · Vulkan 辅助中」。
- **不是纯 GPU**：YOLO11n 275 层中 273 层走 Vulkan，`matmul_178`、`matmultransb_0` 由 CPU 完成；MDv6 253 层中 251 层走 Vulkan（`matmul_161`、`matmultransb_0` 在 CPU）；OIV7 204 层全部走 Vulkan。三者的 JPEG 解码、缩放补边和框后处理都在 CPU。
- 失败会显示「GPU 加载或推理失败 · 请选择 CPU」，会话内单帧 GPU 结果超过 500 ms 时暂停辅助（与 CPU 超时相同），迟到结果按帧号丢弃，不会用来发 AF；再次开始时若上一帧结果仍未返回，或 GPU 通道出错，就断开并提示（错误码 22）。**不会悄悄退回 CPU**。切回 CPU 只需点「CPU · 默认」，下次进入 App 不再预热 GPU。
- 准备和推理都不接管相机；暂停、停止按钮与 GPU 准备无关，会话内的暂停不等待推理完成。

小米 17（Adreno 840）上普通 shell 权限、只用公开图片的 YOLO11n 重放（1024×768 JPEG，按 30 fps 节奏，每轮 300 秒）：CPU 前约 30 秒 13 ms/帧，之后在 13 ms 和约 160 ms 两档间来回跳，60 秒后约三分之一的帧超过 60 ms，p95 约 160 ms；慢档与大核降到 883 MHz、整体 CPU 占用下降同时出现。GPU 两轮均值 18.9 / 17.5 ms，p95 21.4 ms，最慢 40 ms，没有超过 60 ms 的帧（含解码和后处理 23–26 ms）。不降频时 CPU 单帧其实比 GPU 快；GPU 的价值是不跳慢档。这是重放，不是 α1 实时取景，不代表连线后的帧率或长时间发热。

## 相机连接：USB 与 Wi-Fi（PTP-IP）

- 首页「相机连接」选择会保存在本机。默认 USB，与之前完全相同。
- **Wi-Fi · PTP-IP**：Ubuntu 内的 CrSDK 用 `libCr_PTP_IP.so`（导入 SDK 时已包含）连接相机，自检会加载它。填了 IP 时，先在搜索结果里找这个 IP 的 ILCE-1，找不到就直接按 IP 连接；IP 留空则只靠自动搜索。
- **推荐连法**：手机开热点，相机用「Wi-Fi 接入点」方式连接手机热点，并填写相机 IP。按 Android 的路由规则，热点网段通常可以直达（尚未实测）；连相机自建的 Wi-Fi 时，没有互联网的 Wi-Fi 可能不是默认网络，导致连不上。
- **访问认证**：开启时填写机身「访问认证信息」里的用户名和密码。第一次成功连接时记住 SSH 指纹，以后指纹变化会拒绝连接（错误 24），可在首页清除。用户名和密码保存在本 App 的私有设置里，只通过 Binder 传给 root 服务，再以环境变量交给 Ubuntu 内程序，不出现在命令行参数里。
- 首次连接最多等 30 秒，用于机身确认配对；Wi-Fi 模式下等待首帧最多 50 秒，取景超过 1.5 秒无新画面就断开（USB 为 0.9 秒）。

## 取景预拍

实现全在 Android 端：`Session` 的取景线程把每帧原始 JPEG 交给 `PreCapture`。`PreBuffer` 在内存中保留最近 2 秒（最多 150 帧、64 MB），触发后再收 1 秒，交给单独的低优先级线程，经 MediaStore 写到 `DCIM/AlphaFocus/AF_时间/`（Android 10 起写自己的图片无需存储权限）。自动触发由 `MotionTrigger` 根据帧头里的目标框判断，只有开启辅助时帧头才带目标框。`PreBuffer` 和 `MotionTrigger` 不依赖 Android，可用 `bash tests/java/run.sh` 在电脑上测试。用户说明见[仓库首页](../README.md#取景预拍开发中尚未真机验证)。

## 首次安装

1. 将 APK 及自己合法取得的 `sdk/linux_arm_v8/` **整个目录**私下复制到手机本地，例如 `Documents/linux_arm_v8`。选择子目录而不是存储根目录。不要把私有库发到仓库或对话。目录必须包含 `libCr_Core.so`、`libmonitor_protocol.so`、`libmonitor_protocol_pf.so`，以及 `CrAdapter/` 下的 `libCr_PTP_USB.so`、`libCr_PTP_IP.so`、`libusb-1.0.so`、`libssh2.so`。版本由构建时七个文件的 SHA-256 精确限定，不是任选一个 ARM SDK。
2. 安装 APK。如果已有 **Sui** 提供的 Shizuku API 13+，无需另装管理器；否则用 KernelSU / SukiSU 授权 **Shizuku 13+**，让它“通过 root 启动”。打开随行助手，在 Sui 或 Shizuku 弹窗中授权本 App。拒绝后可点连接重试。ADB / 无线调试 UID 2000 不可用。重启后检查服务是否已启动。
3. 留至少 160 MB 可用空间。点「选择 linux_arm_v8 文件夹」并允许访问该目录。App 只打开指定的七个文件，经文件描述符交接。安装在独立的 `/data/local/alphafocus/<版本>/`，逐文件检查大小和 SHA-256。在私有挂载空间里启动实际 chroot，试加载 USB 和网络适配库、解码自生成灰色 JPEG 并依次自检全部四个模型。成功后才切换到新目录；失败后重选。无需插相机。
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
| GPU 一直「准备中」或失败 | 先在首页切回 CPU 验证相机和 AF 仍正常；再看是否被系统限制后台，重进 App 重试。GPU 失败不影响 CPU 路径。 |
| 22 | GPU 连续超时或通道失败，会话已断开。GPU 状态会显示失败；改用 CPU，或重新点 GPU 预热后再连。 |
| 21、无首帧、画面过期 | 查 OTG、线、遥控模式、机身实时取景、USB 占用、SDK 与机身固件兼容性；断开再连。43 表示子进程超时强制结束，检查机身。 |
| AF 写入失败或框不跟 | 停用辅助，检查区域是否可写、位置编码、是否需要 PC 优先、遥控触摸或半按；不要猜测机身已跟踪。 |

### Wi-Fi 连接错误码

| 错误码 | 含义 |
| --- | --- |
| 23 | 网络中没找到 ILCE-1：确认相机连在同一网络、已开 PC 遥控，或填写相机 IP |
| 24 | 相机 SSH 指纹与记住的不同，已拒绝连接 |
| 25 | 相机开启了访问认证，但没填用户名和密码 |
| 26 | 访问认证失败：用户名或密码不对 |
| 27 | 其他 Wi-Fi 连接失败，例如机身未确认配对、SSH 指纹读取失败 |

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

先在仓库根目录编译 Android 原生 GPU 库：`setup/build-vulkan.sh` 按固定 SHA-256 下载公开的 ncnn 20261020、glslang 和 libjpeg-turbo 3.1.2，用 NDK 28.2 编译 `NCNN_VULKAN=ON`、`NCNN_SIMPLEVK=ON`、`NCNN_INT8=OFF`、`NCNN_OPENMP=ON` 的静态库到 `build/gpu/`（不提交），并把许可文件放进 `build/mobile/assets/licenses/`。不改上游源码，也不需要旧试验里那处临时 libc++ 字符串哈希兼容代码。然后：

```bash
export SONY_SDK_DIR=/absolute/path/to/sdk
export ANDROID_HOME="$HOME/Android/Sdk"
bash setup/build-vulkan.sh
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

## 用 GitHub Actions 构建

`.github/workflows/android.yml` 分两个 job：

- **checks**：每次推送和 PR 都跑，不需要 SDK。包括 `test_tracker`、`af_assist_stub`、`test_mobile`，以及 `tests/java` 里的预拍逻辑测试。
- **apk**：按上文「开发与复验」的步骤构建 `AlphaFocus-debug.apk`，并用 `CheckPayload` 核对包里没有 SDK 文件。构建结果在该次运行页面的 Artifacts 里，保留 14 天。没配置 SDK 时这个 job 会跳过，显示一条提示，不算失败。

APK 构建需要 Sony SDK。SDK 放在**单独的私有仓库**里，本仓库仍然不含 SDK。放到 GitHub 上是否符合 Sony 的许可，请自行确认。只需配置一次：

1. **建 SDK 仓库**：新建一个私有仓库，例如 `alphafocus-crsdk`。在仓库根目录放 `headers/`（含 `CameraRemote_SDK.h`）和整个 `linux_arm_v8/`，保留里面的 `CrAdapter/`。网页上传单个文件不能超过 25 MB；超过时改用 git 推送。
2. **建只读 token**：GitHub「Settings → Developer settings → Fine-grained personal access tokens」，Repository access 只选这个 SDK 仓库，权限 Contents 设为 Read-only，并设好过期时间。
3. **在本仓库填配置**：「Settings → Secrets and variables → Actions」。
   - Secrets 页加 `SDK_REPO_TOKEN`，值为上一步的 token。
   - Variables 页加 `SDK_REPO`，值为 `你的用户名/alphafocus-crsdk`。
4. **运行**：在 Actions 页选「Android APK → Run workflow」；推送到 main 或在 PR 上推送也会自动运行。首次构建要转换模型、编译 ncnn Vulkan，较慢；之后这两步走缓存。
5. **安装**：在手机浏览器登录 GitHub，打开那次运行，下载 Artifacts 里的 zip，解压后安装 APK。

注意事项：

- **签名不同**：这是 debug 包，签名和本机签的试用版不同。第一次装要先卸载试用版，然后重新选择 `linux_arm_v8` 目录。
- **签名变化**：之后各次构建通过缓存沿用同一把 debug 密钥，可以直接覆盖安装。缓存连续 7 天没用会被清掉，签名会变，又得卸载重装。每次运行摘要里会列出签名证书的 SHA-256，可以用来对比。
- **SDK 只在构建时用**：SDK 只在构建时检出到工作目录的 `sdk/`，构建结束即删除，不进缓存，也不进产物。
