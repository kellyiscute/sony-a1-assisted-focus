// sony_camera.cpp — ICamera 的索尼 Camera Remote SDK 实现（草稿，按记忆写成，未编译）
//
// 手机端拿到完整 SDK 后要做的事：
//   1. 对照 app/CRSDK/*.h 修正下面所有 TODO(核实) 处的名字、签名、取值；
//   2. 对照 RemoteCli（app/CameraDevice.cpp 一类文件）核对连接、实时画面、设属性的流程；
//   3. 用 tools/lv_dump 和 tools/af_poke 在真机上验证。
//
// 已从 SDK 的 aarch64 适配库（libCr_PTP_USB.so）字符串确认的事：
//   - USB 适配层自己调 libusb：会 detach 内核驱动并 claim 接口。失败时日志里会有
//     "Open USB(UD): Failed to claim i/f" / "Failed to detach kernel"，那就是被别的进程（如 com.android.mtp）占用。
//   - 最低需要 GLIBC_2.17、GLIBCXX_3.4.21。

#include "sony_camera.hpp"

// TODO(核实)：头文件路径和名字（记得在 SDK 的 app/CRSDK/ 下）
#include "CRSDK/CameraRemote_SDK.h"
#include "CRSDK/IDeviceCallback.h"

#include <atomic>
#include <chrono>
#include <cstdio>
#include <cstring>
#include <mutex>

namespace SDK = SCRSDK;

namespace {
using clk = std::chrono::steady_clock;

// 设备回调：只关心连上 / 断开 / 错误
class Callback : public SDK::IDeviceCallback {
public:
    std::atomic<bool> connected{false};
    std::atomic<bool> lost{false};
    bool verbose = true;

    // TODO(核实)：回调的名字和参数类型（DeviceConnectionVersioin 这个拼写错误记得是 SDK 原样的）
    void OnConnected(SDK::DeviceConnectionVersioin) override {
        connected = true; lost = false;
        if (verbose) std::fprintf(stderr, "[cam] 已连接\n");
    }
    void OnDisconnected(CrInt32u error) override {
        connected = false; lost = true;
        if (verbose) std::fprintf(stderr, "[cam] 断开 0x%X\n", error);
    }
    void OnPropertyChanged() override {}
    void OnLvPropertyChanged() override {}
    void OnCompleteDownload(CrChar*, CrInt32u) override {}
    void OnWarning(CrInt32u w) override {
        if (verbose) std::fprintf(stderr, "[cam] warning 0x%X\n", w);
    }
    void OnError(CrInt32u e) override {
        if (verbose) std::fprintf(stderr, "[cam] error 0x%X\n", e);
    }
    // TODO(核实)：新版 SDK 的 IDeviceCallback 还有若干纯虚函数（OnPropertyChangedCodes、
    // OnLvPropertyChangedCodes、OnNotifyContentsTransfer 等），按头文件补空实现。
};
}  // namespace

struct SonyCamera::Impl {
    Callback cb;
    SDK::CrDeviceHandle handle = 0;
    bool sdkInited = false;
    bool haveHandle = false;
    std::string model;
    std::vector<uint8_t> lvBuf;
    clk::time_point lastTry = clk::now() - std::chrono::hours(1);
    std::mutex mu;                       // SDK 调用串行化（主循环是单线程，这里只是保险）
};

SonyCamera::SonyCamera(const SonyCameraOptions& o) : impl(new Impl), opt(o) {
    impl->cb.verbose = opt.verbose;
}

SonyCamera::~SonyCamera() {
    disconnect();
    if (impl->sdkInited) SDK::Release();
}

bool SonyCamera::connected() const { return impl->haveHandle && impl->cb.connected; }
std::string SonyCamera::model() const { return impl->model; }

bool SonyCamera::connect() {
    std::lock_guard<std::mutex> lk(impl->mu);
    impl->lastTry = clk::now();
    if (!impl->sdkInited) {
        // TODO(核实)：Init 的参数（日志类型）和返回值类型（记得是 bool）
        if (!SDK::Init()) { std::fprintf(stderr, "[cam] SDK::Init 失败\n"); return false; }
        impl->sdkInited = true;
    }

    // TODO(核实)：EnumCameraObjects 的签名（第二个参数记得是等待秒数）
    SDK::ICrEnumCameraObjectInfo* list = nullptr;
    auto err = SDK::EnumCameraObjects(&list);
    if (err != SDK::CrError_None || !list || list->GetCount() == 0) {
        if (list) list->Release();
        if (opt.verbose) std::fprintf(stderr, "[cam] 没找到相机（PC 遥控模式？USB 被占用？）\n");
        return false;
    }
    // 取第一台 USB 连接的相机
    const SDK::ICrCameraObjectInfo* info = nullptr;
    for (CrInt32u i = 0; i < list->GetCount(); ++i) {
        auto* c = list->GetCameraObjectInfo(i);
        // TODO(核实)：GetConnectionTypeName() 返回 "USB" / "IP"，GetModel() 返回机型名（类型可能是 CrChar*）
        if (c && std::strcmp((const char*)c->GetConnectionTypeName(), "USB") == 0) { info = c; break; }
    }
    if (!info) info = list->GetCameraObjectInfo(0);
    impl->model = (const char*)info->GetModel();
    if (opt.verbose) std::fprintf(stderr, "[cam] 找到 %s\n", impl->model.c_str());

    impl->cb.connected = false; impl->cb.lost = false;
    // TODO(核实)：Connect 的签名。记得是
    //   Connect(ICrCameraObjectInfo*, IDeviceCallback*, CrDeviceHandle*, CrSdkControlMode, CrReconnectingSet, ...)
    // 用 Remote 模式（非 ContentsTransfer），并打开 SDK 自带的重连。
    err = SDK::Connect(const_cast<SDK::ICrCameraObjectInfo*>(info), &impl->cb, &impl->handle,
                       SDK::CrSdkControlMode_Remote, SDK::CrReconnecting_ON);
    list->Release();
    if (err != SDK::CrError_None) {
        std::fprintf(stderr, "[cam] Connect 失败 0x%X\n", (unsigned)err);
        return false;
    }
    impl->haveHandle = true;

    // 等 OnConnected 回调（最多 5 秒）
    for (int i = 0; i < 100 && !impl->cb.connected; ++i)
        std::this_thread::sleep_for(std::chrono::milliseconds(50));
    if (!impl->cb.connected) { std::fprintf(stderr, "[cam] 等待连接超时\n"); return false; }

    // TODO(核实)：许多属性要先把“优先设定”切到 PC 遥控才能由 SDK 修改：
    //   CrDeviceProperty_PriorityKeySettings = CrPriorityKey_PCRemote（UInt16）
    // RemoteCli 里是否这样做、A1 是否需要，对照确认。
    {
        SDK::CrDeviceProperty p;
        p.SetCode(SDK::CrDevicePropertyCode::CrDeviceProperty_PriorityKeySettings);
        p.SetCurrentValue(SDK::CrPriorityKeySettings::CrPriorityKey_PCRemote);
        p.SetValueType(SDK::CrDataType::CrDataType_UInt16);
        SDK::SetDeviceProperty(impl->handle, &p);
    }
    return true;
}

void SonyCamera::disconnect() {
    std::lock_guard<std::mutex> lk(impl->mu);
    if (!impl->haveHandle) return;
    SDK::Disconnect(impl->handle);
    // TODO(核实)：Disconnect 是异步的，ReleaseDevice 前是否要等 OnDisconnected
    for (int i = 0; i < 40 && impl->cb.connected; ++i)
        std::this_thread::sleep_for(std::chrono::milliseconds(50));
    SDK::ReleaseDevice(impl->handle);
    impl->haveHandle = false;
    impl->handle = 0;
}

bool SonyCamera::getLiveView(Frame& out) {
    // 断连处理：SDK 自带重连（CrReconnecting_ON）先等一会；超过 reconnectMs 仍未恢复就整个重连
    if (!connected()) {
        if (std::chrono::duration_cast<std::chrono::milliseconds>(clk::now() - impl->lastTry).count()
                < opt.reconnectMs) {
            std::this_thread::sleep_for(std::chrono::milliseconds(50));
            return false;
        }
        if (impl->haveHandle) disconnect();
        connect();
        return false;
    }

    std::lock_guard<std::mutex> lk(impl->mu);
    // TODO(核实)：GetLiveViewImageInfo / CrImageInfo::GetBufferSize / CrImageDataBlock 的用法
    SDK::CrImageInfo info;
    if (SDK::GetLiveViewImageInfo(impl->handle, &info) != SDK::CrError_None) return false;
    CrInt32u size = info.GetBufferSize();
    if (size == 0) return false;
    impl->lvBuf.resize(size);

    SDK::CrImageDataBlock block;
    block.SetSize(size);
    block.SetData(impl->lvBuf.data());
    auto err = SDK::GetLiveViewImage(impl->handle, &block);
    // TODO(核实)：没有新帧时返回的警告码（记得是 CrWarning_Frame_NotUpdate），此时不是错误
    if (err != SDK::CrError_None) return false;
    CrInt32u n = block.GetImageSize();
    const CrInt8u* p = block.GetImageData();
    if (!p || n < 4) return false;
    out.jpeg.assign(p, p + n);
    return true;
}

bool SonyCamera::setAfPoint(float nx, float ny) {
    if (!connected()) return false;
    nx = std::clamp(nx, opt.edgeMargin, 1.f - opt.edgeMargin);
    ny = std::clamp(ny, opt.edgeMargin, 1.f - opt.edgeMargin);
    // TODO(核实)：坐标系是否覆盖整个实时画面（3:2）而不是 4:3 区域；用 tools/af_poke 在四角确认
    CrInt32u x = (CrInt32u)std::lround(nx * opt.afMaxX);
    CrInt32u y = (CrInt32u)std::lround(ny * opt.afMaxY);
    CrInt64u v = ((CrInt64u)x << 16) | y;   // TODO(核实)：编码是否为 (x << 16) | y

    std::lock_guard<std::mutex> lk(impl->mu);
    SDK::CrDeviceProperty p;
    if (opt.useRemoteTouch) {
        // TODO(核实)：A1 是否支持遥控触摸；属性名记得是 CrDeviceProperty_RemoteTouchOperation，
        // 触摸功能（FunctionOfRemoteTouchOperation）要设成“跟踪 AF”才会启动跟踪
        p.SetCode(SDK::CrDevicePropertyCode::CrDeviceProperty_RemoteTouchOperation);
    } else {
        // 对焦区域须为“跟踪：定点”或“定点”，否则这个属性不可写
        p.SetCode(SDK::CrDevicePropertyCode::CrDeviceProperty_AF_Area_Position);
    }
    p.SetCurrentValue(v);
    p.SetValueType(SDK::CrDataType::CrDataType_UInt32);
    auto err = SDK::SetDeviceProperty(impl->handle, &p);
    if (err != SDK::CrError_None) {
        if (opt.verbose) std::fprintf(stderr, "[cam] 设对焦点失败 0x%X（对焦区域模式不对？）\n", (unsigned)err);
        return false;
    }
    return true;
}

bool SonyCamera::halfPress(bool down) {
    if (!connected()) return false;
    std::lock_guard<std::mutex> lk(impl->mu);
    // TODO(核实)：S1 记得是属性 CrDeviceProperty_S1，取值 CrLockIndicator_Locked / Unlocked（UInt16）
    SDK::CrDeviceProperty p;
    p.SetCode(SDK::CrDevicePropertyCode::CrDeviceProperty_S1);
    p.SetCurrentValue(down ? SDK::CrLockIndicator::CrLockIndicator_Locked
                           : SDK::CrLockIndicator::CrLockIndicator_Unlocked);
    p.SetValueType(SDK::CrDataType::CrDataType_UInt16);
    return SDK::SetDeviceProperty(impl->handle, &p) == SDK::CrError_None;
}
