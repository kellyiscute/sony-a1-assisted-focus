// sony_camera.hpp — ICamera 的索尼 Camera Remote SDK 实现（草稿）
//
// 【草稿】SDK 头文件、主库 libCr_Core.so 和 RemoteCli 示例还没拿到，SDK 调用都是按记忆写的。
// 所有不确定处在 sony_camera.cpp 里标了 TODO(核实)；手机端拿到完整 SDK 后逐条对照修改。
// 本头文件不引用 SDK 头文件，这样不装 SDK 也能编译其余部分。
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
};

class SonyCamera : public ICamera {
public:
    explicit SonyCamera(const SonyCameraOptions& o = {});
    ~SonyCamera() override;

    bool connect();                       // 初始化 SDK，找到第一台索尼相机并连接（USB）
    void disconnect();
    bool connected() const;
    std::string model() const;

    bool getLiveView(Frame& out) override;          // 失败或没有新帧时返回 false；断连时内部自动重连
    bool setAfPoint(float nx, float ny) override;   // 归一化坐标 -> 相机对焦点

    // 半按快门（S1）。如果实测发现移动对焦点后相机不在新位置启动跟踪，用它补一下。TODO(核实)
    bool halfPress(bool down);

private:
    struct Impl;
    std::unique_ptr<Impl> impl;
    SonyCameraOptions opt;
};
