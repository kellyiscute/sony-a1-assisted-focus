// af_core.hpp — 外挂识别辅助对焦：与相机 SDK、推理框架无关的逻辑部分
//
// 思路：实时画面 -> 检测动物 -> 锁定一个目标 -> 把对焦点移到它身上
//       合焦与眼部识别仍由相机完成（相机设为 AF-C + "跟踪：定点" + 动物眼部对焦）
//
// ICamera / IDetector 是两个接口；TargetTracker 和 run() 只依赖这两个接口。
#pragma once

#include <algorithm>
#include <atomic>
#include <chrono>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <optional>
#include <thread>
#include <utility>
#include <vector>

// ---------- 数据结构 ----------
struct Box {            // 归一化坐标，0..1，相对实时画面
    float x0, y0, x1, y1;
    float score;
    int   cls;
    float cx() const { return (x0 + x1) * 0.5f; }
    float cy() const { return (y0 + y1) * 0.5f; }
    float area() const { return std::max(0.f, x1 - x0) * std::max(0.f, y1 - y0); }
};

struct Frame { std::vector<uint8_t> jpeg; };

// ---------- 接口 ----------
struct ICamera {
    virtual ~ICamera() = default;
    virtual bool available() const { return true; }
    virtual bool getLiveView(Frame& out) = 0;          // 取一帧实时画面（JPEG）
    virtual bool setAfPoint(float nx, float ny) = 0;   // 归一化坐标 -> 相机对焦点
};

struct IDetector {
    virtual ~IDetector() = default;
    virtual std::vector<Box> detect(const Frame& f) = 0;
};

// ---------- 可调参数 ----------
struct Config {
    float minScore      = 0.35f;  // 检测置信度下限
    float minArea       = 0.003f; // 太小的目标忽略（占画面比例）
    float keepIou       = 0.25f;  // 与上一帧目标 IoU 超过此值视为同一只
    int   lostFrames    = 15;     // 连续丢失这么多帧才换目标
    float smooth        = 0.5f;   // 坐标平滑系数，越大越跟手、越抖
    float deadband      = 0.02f;  // 移动小于画面 2% 不发指令
    int   minSendMs     = 100;    // 指令最小间隔（约 10Hz）
    float headBias      = 0.30f;  // 瞄准点在框内的高度：0=顶，0.5=中心。偏上更容易落在头部
};

// COCO 里的动物类别：bird cat dog horse sheep cow elephant bear zebra giraffe
// 注意：COCO 没有狮子、豹、羚羊、水牛、犀牛等，会被认成 cat/dog/cow/elephant 之类，
// 所以这里把所有动物类一视同仁。
inline bool isAnimal(int cls) { return cls >= 14 && cls <= 23; }

inline const char* cocoName(int cls) {
    static const char* n[80] = {
        "person","bicycle","car","motorcycle","airplane","bus","train","truck","boat","traffic light",
        "fire hydrant","stop sign","parking meter","bench","bird","cat","dog","horse","sheep","cow",
        "elephant","bear","zebra","giraffe","backpack","umbrella","handbag","tie","suitcase","frisbee",
        "skis","snowboard","sports ball","kite","baseball bat","baseball glove","skateboard","surfboard","tennis racket","bottle",
        "wine glass","cup","fork","knife","spoon","bowl","banana","apple","sandwich","orange",
        "broccoli","carrot","hot dog","pizza","donut","cake","chair","couch","potted plant","bed",
        "dining table","toilet","tv","laptop","mouse","remote","keyboard","cell phone","microwave","oven",
        "toaster","sink","refrigerator","book","clock","vase","scissors","teddy bear","hair drier","toothbrush"};
    return (cls >= 0 && cls < 80) ? n[cls] : "?";
}

inline float iou(const Box& a, const Box& b) {
    float ix = std::max(0.f, std::min(a.x1, b.x1) - std::max(a.x0, b.x0));
    float iy = std::max(0.f, std::min(a.y1, b.y1) - std::max(a.y0, b.y0));
    float inter = ix * iy, uni = a.area() + b.area() - inter;
    return uni > 0 ? inter / uni : 0.f;
}

// ---------- 目标选择与跟踪 ----------
class TargetTracker {
public:
    explicit TargetTracker(const Config& c) : cfg(c) {}

    // 返回应当对焦的归一化坐标；没有目标时返回空
    std::optional<std::pair<float, float>> update(const std::vector<Box>& dets) {
        std::vector<Box> cands;
        for (const auto& d : dets)
            if (isAnimal(d.cls) && d.score >= cfg.minScore && d.area() >= cfg.minArea)
                cands.push_back(d);

        const Box* pick = nullptr;
        if (current) {                       // 优先跟住上一帧的那只
            float best = cfg.keepIou;
            for (const auto& c : cands) {
                float v = iou(*current, c);
                if (v > best) { best = v; pick = &c; }
            }
        }
        if (!pick) {
            if (current && ++missed < cfg.lostFrames) return std::nullopt;
            // 重新选：面积大且靠近画面中心的优先
            float best = -1;
            for (const auto& c : cands) {
                float dx = c.cx() - 0.5f, dy = c.cy() - 0.5f;
                float s = c.area() * c.score / (0.05f + dx * dx + dy * dy);
                if (s > best) { best = s; pick = &c; }
            }
            if (!pick) { current.reset(); aim.reset(); return std::nullopt; }
            aim.reset();                     // 换了目标，不做平滑，直接跳过去
        }
        missed = 0;
        current = *pick;

        float tx = pick->cx();
        float ty = pick->y0 + (pick->y1 - pick->y0) * cfg.headBias;
        if (aim) {
            tx = aim->first  + (tx - aim->first)  * cfg.smooth;
            ty = aim->second + (ty - aim->second) * cfg.smooth;
        }
        aim = std::make_pair(tx, ty);
        return aim;
    }

    const std::optional<Box>& target() const { return current; }

private:
    Config cfg;
    std::optional<Box> current;
    std::optional<std::pair<float, float>> aim;
    int missed = 0;
};

class Focus {
public:
    using Clock = std::chrono::steady_clock;
    using Aim = std::optional<std::pair<float, float>>;
    explicit Focus(const Config& c) : cfg(c), tracker(c) {}

    Aim update(const std::vector<Box>& boxes) {
        auto aim = tracker.update(boxes);
        if (!tracker.target()) last.reset();
        return aim;
    }
    const std::optional<Box>& target() const { return tracker.target(); }
    bool due(const Aim& aim, Clock::time_point now) const {
        return aim && now >= next &&
            (!last || std::hypot(aim->first - last->first, aim->second - last->second) >= cfg.deadband);
    }
    void sent(const Aim& aim, Clock::time_point now) {
        last = aim;
        next = now + std::chrono::milliseconds(cfg.minSendMs);
    }
private:
    Config cfg;
    TargetTracker tracker;
    Aim last;
    Clock::time_point next{};
};

// ---------- 主循环 ----------
// stop 为 true 时退出；paused 为 true 时照常取帧但不发指令（交还手动控制）
inline void run(ICamera& cam, IDetector& det, const Config& cfg, int maxFrames = -1,
                const std::atomic<bool>* stop = nullptr,
                const std::atomic<bool>* paused = nullptr) {
    using clock = std::chrono::steady_clock;
    Focus focus(cfg);

    for (int n = 0; maxFrames < 0 || n < maxFrames; ++n) {
        if (stop && *stop) break;
        Frame f;
        bool active = !paused || !*paused;
        auto start = clock::now();
        if (!cam.getLiveView(f)) {
            if (!active || !cam.available()) focus = Focus(cfg);
            std::this_thread::sleep_for(std::chrono::milliseconds(5));
            continue;
        }
        auto target = focus.update(det.detect(f));
        auto now = clock::now();
        if (!active || (paused && *paused) || now - start > std::chrono::milliseconds(500)) {
            focus = Focus(cfg);
            continue;
        }
        if (focus.due(target, now) && !(stop && *stop) && cam.setAfPoint(target->first, target->second))
            focus.sent(target, now);
    }
}
