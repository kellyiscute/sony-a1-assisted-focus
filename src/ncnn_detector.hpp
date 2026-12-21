#pragma once

#include "af_core.hpp"

#include <atomic>
#include <functional>
#include <memory>
#include <string>

struct DetectorOptions {
    Model model = Model::Yolo11;
    std::string prefix;
    bool vulkan = false;
    std::string pipelineCache;
    const std::atomic<bool>* cancel = nullptr;
    std::function<void(int stage, size_t done, size_t total)> progress;
    bool select(const std::string& id);
    int   inputSize   = 416;    // 必须与导出模型一致（导出的 yolo11n 里有写死形状的 Reshape）
    int   threads     = 4;      // 骁龙 8 Elite Gen 5：先试 4，再试 2/6 比较耗时和发热
    float preScore    = 0.25f;  // 输出前的置信度下限；TargetTracker 再用 Config::minScore 过滤
    float nmsIou      = 0.50f;  // 不分类别的 NMS：同一只狮子被同时认成 cat 和 dog 时只留一个框
};

struct DetectTiming { double decodeMs = 0, inferMs = 0, postMs = 0; };

class NcnnDetector : public IDetector {
public:
    explicit NcnnDetector(const DetectorOptions& o);
    ~NcnnDetector() override;
    bool ok() const;
    bool cacheLoaded() const;
    bool saveCache() const;

    std::vector<Box> detect(const Frame& f) override;
    // 已解码的 RGB 图（离线测试用）
    std::vector<Box> detectRgb(const uint8_t* rgb, int w, int h);

    const DetectTiming& lastTiming() const { return timing; }
    // 最近一帧 JPEG 解码后的尺寸（解码时可能已按 1/2、1/4 缩小）
    int lastDecodedW() const { return decW; }
    int lastDecodedH() const { return decH; }

private:
    struct Impl;
    std::unique_ptr<Impl> impl;
    DetectorOptions opt;
    DetectTiming timing;
    int decW = 0, decH = 0;
};
