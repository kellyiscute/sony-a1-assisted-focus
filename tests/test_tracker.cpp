// test_tracker.cpp — 目标选择/保持逻辑的回归测试，对应 HANDOFF.md 验收标准里能离线检查的几条
//   g++ -std=c++17 -Isrc tests/test_tracker.cpp -o test_tracker && ./test_tracker
#include "af_core.hpp"

#include <cstdio>
#include <functional>

static int failures = 0;
#define CHECK(cond, msg) do { if (!(cond)) { std::printf("  FAIL: %s\n", msg); ++failures; } } while (0)

struct RecCamera : ICamera {
    std::vector<std::pair<float, float>> sent;
    bool getLiveView(Frame& out) override { out.jpeg.assign(1, 0); return true; }
    bool setAfPoint(float x, float y) override { sent.push_back({x, y}); return true; }
};
struct SeqDetector : IDetector {
    std::function<std::vector<Box>(int)> gen; int t = 0;
    std::vector<Box> detect(const Frame&) override { return gen(t++); }
};

static Box box(float cx, float cy, float w, float h, float s, int cls) {
    return {cx - w / 2, cy - h / 2, cx + w / 2, cy + h / 2, s, cls};
}

static std::vector<std::pair<float, float>> runSeq(int frames, std::function<std::vector<Box>(int)> g) {
    RecCamera cam; SeqDetector det; det.gen = std::move(g);
    Config cfg; cfg.minSendMs = 0;     // 测试里不按时间限频
    run(cam, det, cfg, frames);
    return cam.sent;
}

int main() {
    std::printf("1. 单只动物移动：对焦点跟随\n");
    {
        auto s = runSeq(60, [](int t) { return std::vector<Box>{box(0.2f + 0.01f * t, 0.5f, 0.2f, 0.3f, 0.8f, 22)}; });
        CHECK(!s.empty(), "应当发出指令");
        CHECK(!s.empty() && s.back().first > 0.7f, "最后的对焦点应在右侧");
        CHECK(!s.empty() && std::fabs(s.front().second - (0.35f + 0.3f * 0.3f)) < 1e-3f, "瞄准点在框顶往下 30%");
    }
    std::printf("2. 两只动物、分数交替领先：不来回跳\n");
    {
        auto s = runSeq(60, [](int t) {
            float a = (t % 2) ? 0.9f : 0.5f, b = (t % 2) ? 0.5f : 0.9f;
            return std::vector<Box>{box(0.3f, 0.5f, 0.2f, 0.3f, a, 20), box(0.7f, 0.5f, 0.2f, 0.3f, b, 20)};
        });
        bool jumped = false;
        for (auto& p : s) if (std::fabs(p.first - s.front().first) > 0.1f) jumped = true;
        CHECK(!s.empty(), "应当发出指令");
        CHECK(!jumped, "对焦点不应在两只之间跳");
    }
    std::printf("3. 遮挡约半秒（8 帧），期间只有背景里的另一只：不换目标\n");
    {
        auto s = runSeq(40, [](int t) {
            std::vector<Box> v{box(0.85f, 0.2f, 0.06f, 0.06f, 0.6f, 14)};    // 远处一只鸟
            if (t < 15 || t >= 23) v.push_back(box(0.4f, 0.55f, 0.25f, 0.35f, 0.85f, 15));
            return v;
        });
        bool toBird = false;
        for (auto& p : s) if (p.first > 0.75f) toBird = true;
        CHECK(!s.empty(), "应当发出指令");
        CHECK(!toBird, "遮挡期间不应跳到背景里的鸟");
    }
    std::printf("4. 没有动物（只有人、车、低分框、太小的框）：不发指令\n");
    {
        auto s = runSeq(30, [](int) {
            return std::vector<Box>{box(0.5f, 0.5f, 0.3f, 0.5f, 0.9f, 0),    // person
                                    box(0.2f, 0.6f, 0.3f, 0.2f, 0.9f, 2),    // car
                                    box(0.7f, 0.5f, 0.2f, 0.2f, 0.2f, 22),   // 分数太低
                                    box(0.3f, 0.3f, 0.02f, 0.02f, 0.9f, 14)}; // 太小
        });
        CHECK(s.empty(), "不应发出任何指令");
    }
    std::printf("5. 目标离开超过 lostFrames：换到另一只\n");
    {
        auto s = runSeq(60, [](int t) {
            std::vector<Box> v{box(0.8f, 0.5f, 0.15f, 0.2f, 0.7f, 19)};
            if (t < 10) v.push_back(box(0.3f, 0.5f, 0.3f, 0.4f, 0.9f, 19));
            return v;
        });
        CHECK(!s.empty() && s.front().first < 0.4f, "开始时对准大的那只");
        CHECK(!s.empty() && s.back().first > 0.7f, "丢失足够久后换到另一只");
    }
    std::printf("6. 暂停开关：暂停时不发指令\n");
    {
        RecCamera cam; SeqDetector det;
        det.gen = [](int) { return std::vector<Box>{box(0.5f, 0.5f, 0.3f, 0.3f, 0.9f, 22)}; };
        Config cfg; std::atomic<bool> paused{true};
        run(cam, det, cfg, 20, nullptr, &paused);
        CHECK(cam.sent.empty(), "暂停时不应发指令");
    }
    std::printf(failures ? "共 %d 项失败\n" : "全部通过\n", failures);
    return failures ? 1 : 0;
}
