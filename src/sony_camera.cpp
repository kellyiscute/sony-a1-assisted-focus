#include "sony_camera.hpp"

#include "CameraRemote_SDK.h"
#include "IDeviceCallback.h"

#include <arpa/inet.h>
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
    std::atomic<CrInt32u> error{0};
    bool verbose = true;

    void OnConnected(SDK::DeviceConnectionVersioin) override {
        connected = true; lost = false;
        if (verbose) std::fprintf(stderr, "[cam] 已连接\n");
    }
    void OnDisconnected(CrInt32u error) override {
        connected = false; lost = true;
        this->error = error;
        if (verbose) std::fprintf(stderr, "[cam] 断开 0x%X\n", error);
    }
    void OnPropertyChanged() override {}
    void OnLvPropertyChanged() override {}
    void OnCompleteDownload(CrChar*, CrInt32u) override {}
    void OnWarning(CrInt32u w) override {
        if (verbose) std::fprintf(stderr, "[cam] warning 0x%X\n", w);
    }
    void OnError(CrInt32u e) override {
        lost = true;
        error = e;
        if (verbose) std::fprintf(stderr, "[cam] error 0x%X\n", e);
    }
};
bool authError(CrInt32u e) {
    return e == SDK::CrError_Connect_SSH_ServerAuthenticationFailed ||
           e == SDK::CrError_Connect_SSH_UserAuthenticationFailed ||
           e == SDK::CrError_Connect_SSH_InvalidParameter;
}

std::string hex(const char* data, size_t size) {
    static const char digits[] = "0123456789abcdef";
    std::string out;
    for (size_t i = 0; i < size; ++i) {
        out += digits[(unsigned char)data[i] >> 4];
        out += digits[(unsigned char)data[i] & 15];
    }
    return out;
}
}  // namespace

struct SonyCamera::Impl {
    Callback cb;
    SDK::CrDeviceHandle handle = 0;
    bool sdkInited = false;
    bool haveHandle = false;
    std::string model;
    std::string fingerprint;
    ConnectFailure failure = ConnectFailure::None;
    std::vector<uint8_t> lvBuf;
    std::vector<uint8_t> unnumbered;
    CrInt32u frameNo = 0;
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

bool SonyCamera::connected() const { return impl->haveHandle && impl->cb.connected && !impl->cb.lost; }
std::string SonyCamera::model() const { return impl->model; }
ConnectFailure SonyCamera::failure() const { return impl->failure; }
std::string SonyCamera::fingerprint() const { return impl->fingerprint; }

bool SonyCamera::connect() {
    std::lock_guard<std::mutex> lk(impl->mu);
    impl->lastTry = clk::now();
    impl->failure = ConnectFailure::Other;
    if (!impl->sdkInited) {
        if (!SDK::Init()) { std::fprintf(stderr, "[cam] SDK::Init 失败\n"); return false; }
        impl->sdkInited = true;
    }
    in_addr address{};
    if (opt.network && !opt.ip.empty() && inet_pton(AF_INET, opt.ip.c_str(), &address) != 1) {
        std::fprintf(stderr, "[cam] IP 地址无效\n");
        return false;
    }

    SDK::ICrEnumCameraObjectInfo* list = nullptr;
    auto err = SDK::EnumCameraObjects(&list);
    if (err != SDK::CrError_None || !list) {
        if (list) list->Release();
        list = nullptr;
    }
    // USB：取第一台 USB 连接的相机；网络：取 IP 连接的 ILCE-1，填了 IP 时须一致
    const SDK::ICrCameraObjectInfo* info = nullptr;
    for (CrInt32u i = 0; list && i < list->GetCount(); ++i) {
        auto* c = list->GetCameraObjectInfo(i);
        if (!c || !c->GetModel()) continue;
        if (c->GetIdType() != (opt.network ? SDK::CAMERAOBJECTID_TYPE_IP : SDK::CAMERAOBJECTID_TYPE_USB)) continue;
        if (opt.singleSession && std::strcmp((const char*)c->GetModel(), "ILCE-1") != 0) continue;
        if (opt.network && !opt.ip.empty() && c->GetIPAddress() != address.s_addr) continue;
        info = c;
        break;
    }
    SDK::ICrCameraObjectInfo* created = nullptr;
    if (!info && opt.network && !opt.ip.empty()) {
        CrInt8u mac[6] = {};
        if (SDK::CreateCameraObjectInfoEthernetConnection(&created, SDK::CrCameraDeviceModel_ILCE_1, address.s_addr,
                mac, opt.user.empty() ? SDK::CrSSHsupport_OFF : SDK::CrSSHsupport_ON) == SDK::CrError_None)
            info = created;
    }
    auto release = [&] {
        if (created) created->Release();
        if (list) list->Release();
        created = nullptr;
        list = nullptr;
    };
    if (!info) {
        release();
        impl->failure = ConnectFailure::NotFound;
        if (opt.verbose) std::fprintf(stderr, opt.network ? "[cam] 网络中没找到 ILCE-1\n" : "[cam] 没找到相机（PC 遥控模式？USB 被占用？）\n");
        return false;
    }
    impl->model = (const char*)info->GetModel();
    if (opt.verbose) std::fprintf(stderr, "[cam] 找到 %s\n", impl->model.c_str());

    impl->fingerprint.clear();
    bool ssh = opt.network && info->GetSSHsupport() == SDK::CrSSHsupport_ON;
    char print[1024] = {};
    CrInt32u printSize = 0;
    if (ssh) {
        if (opt.user.empty() || opt.password.empty()) {
            release();
            impl->failure = ConnectFailure::NeedCredentials;
            return false;
        }
        auto* target = const_cast<SDK::ICrCameraObjectInfo*>(info);
        err = SDK::GetFingerprint(target, print, &printSize);
        if (err != SDK::CrError_None || printSize == 0 || printSize > sizeof print) {
            release();
            std::fprintf(stderr, "[cam] 读取 SSH 指纹失败 0x%X\n", (unsigned)err);
            return false;
        }
        impl->fingerprint = hex(print, printSize);
        if (!opt.pinnedFingerprint.empty() && opt.pinnedFingerprint != impl->fingerprint) {
            release();
            impl->failure = ConnectFailure::Fingerprint;
            return false;
        }
    }

    impl->cb.connected = false; impl->cb.lost = false; impl->cb.error = 0;
    impl->frameNo = 0;
    impl->unnumbered.clear();
    err = SDK::Connect(const_cast<SDK::ICrCameraObjectInfo*>(info), &impl->cb, &impl->handle,
                       SDK::CrSdkControlMode_Remote, SDK::CrReconnecting_OFF,
                       ssh ? opt.user.c_str() : nullptr, ssh ? opt.password.c_str() : nullptr,
                       ssh ? print : nullptr, ssh ? printSize : 0);
    release();
    if (err != SDK::CrError_None) {
        if (authError(err)) impl->failure = ConnectFailure::Auth;
        std::fprintf(stderr, "[cam] Connect 失败 0x%X\n", (unsigned)err);
        return false;
    }
    impl->haveHandle = true;

    // 等 OnConnected 回调：USB 最多 5 秒；网络首次可能要在机身上确认配对
    int waitMs = opt.network ? opt.pairingWaitMs : 5000;
    for (int i = 0; i < waitMs / 50 && !impl->cb.connected && !impl->cb.lost; ++i)
        std::this_thread::sleep_for(std::chrono::milliseconds(50));
    if (!impl->cb.connected) {
        if (authError(impl->cb.error)) impl->failure = ConnectFailure::Auth;
        std::fprintf(stderr, "[cam] 等待连接超时\n");
        return false;
    }

    CrInt32u enabled = 0;
    auto key = SDK::Setting_Key_EnableLiveView;
    if (SDK::GetDeviceSetting(impl->handle, key, &enabled) == SDK::CrError_None &&
        enabled == SDK::CrDeviceSetting_Disable &&
        SDK::SetDeviceSetting(impl->handle, key, SDK::CrDeviceSetting_Enable) != SDK::CrError_None)
        std::fprintf(stderr, "[cam] 无法开启 SDK 实时取景\n");
    impl->failure = ConnectFailure::None;
    return connected();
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
    if (!connected()) {
        if (opt.singleSession) return false;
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
    SDK::CrImageInfo info;
    if (SDK::GetLiveViewImageInfo(impl->handle, &info) != SDK::CrError_None) return false;
    CrInt32u size = info.GetBufferSize();
    if (size == 0 || size > 16 * 1024 * 1024) return false;
    impl->lvBuf.resize(size);

    SDK::CrImageDataBlock block;
    block.SetSize(size);
    block.SetData(impl->lvBuf.data());
    auto err = SDK::GetLiveViewImage(impl->handle, &block);
    if (err == SDK::CrWarning_Frame_NotUpdated) return false;
    if (err != SDK::CrError_None) {
        if (opt.verbose) std::fprintf(stderr, "[cam] GetLiveViewImage 0x%X\n", (unsigned)err);
        return false;
    }
    CrInt32u n = block.GetImageSize();
    const CrInt8u* p = block.GetImageData();
    if (!connected() || !p || n < 4 || n > size || p[0] != 0xff || p[1] != 0xd8) return false;
    if (!block.GetFrameNo()) {
        if (impl->unnumbered.size() == n && std::equal(p, p + n, impl->unnumbered.begin())) return false;
        impl->unnumbered.assign(p, p + n);
    } else if (impl->frameNo == block.GetFrameNo()) return false;
    impl->frameNo = block.GetFrameNo();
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
