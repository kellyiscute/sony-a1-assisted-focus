#pragma once

#include "af_core.hpp"

#include <memory>
#include <string>

struct SonyCameraOptions {
    // 对焦点坐标系（相机端）：记得是 x 0..639、y 0..479，覆盖整个画面。TODO(核实)
    int   afMaxX       = 639;
    int   afMaxY       = 479;
    float edgeMargin   = 0.03f;  // 归一化坐标夹到 [margin, 1-margin]，避开边缘不可用区域
    bool  useRemoteTouch = false; // true：用遥控触摸（相机自行在该点开始跟踪）；false：移动 AF 区域位置
    int   reconnectMs  = 2000;   // 断连后每隔多久尝试重连
    bool  verbose      = true;
    bool  singleSession = false;
    bool  network      = false;  // true：PTP-IP（Wi-Fi / 有线 LAN），先自动搜索，再按 ip 直连
    std::string ip, user, password, pinnedFingerprint;
    int   pairingWaitMs = 30000;   // 网络首次连接可能要在机身上确认配对
};

enum class ConnectFailure { None, NotFound, Fingerprint, NeedCredentials, Auth, Other };

class SonyCamera : public ICamera {
public:
    explicit SonyCamera(const SonyCameraOptions& o = {});
    ~SonyCamera() override;

    bool connect();                       // 初始化 SDK，找到第一台索尼相机并连接（USB 或 PTP-IP）
    void disconnect();
    bool connected() const;
    bool available() const override { return connected(); }
    std::string model() const;
    ConnectFailure failure() const;
    std::string fingerprint() const;      // 本次网络连接看到的 SSH 指纹（十六进制），USB 或未开认证时为空

    bool getLiveView(Frame& out) override;          // 失败或没有新帧时返回 false；断连时内部自动重连
    bool setAfPoint(float nx, float ny) override;   // 归一化坐标 -> 相机对焦点

    // 半按快门（S1）。如果实测发现移动对焦点后相机不在新位置启动跟踪，用它补一下。TODO(核实)
    bool halfPress(bool down);

private:
    struct Impl;
    std::unique_ptr<Impl> impl;
    SonyCameraOptions opt;
};
