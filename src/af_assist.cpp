// af_assist.cpp — 外挂识别辅助对焦：主程序
//
//   逻辑回归测试（不需要相机和模型）：
//     g++ -std=c++17 -DSTUB -Isrc src/af_assist.cpp -o af_assist_stub && ./af_assist_stub
//   实机：用 CMake 构建（-DSONY_SDK_DIR=...），需要 SonyCamera 实现（src/sony_camera.*）。
#include "af_core.hpp"

#ifdef STUB
// 假相机 + 假检测器：只用来验证逻辑能编译、能跑
struct StubCamera : ICamera {
    int sent = 0;
    bool getLiveView(Frame& out) override { out.jpeg.assign(4, 0); return true; }
    bool setAfPoint(float x, float y) override {
        std::printf("AF -> (%.3f, %.3f)\n", x, y); ++sent; return true;
    }
};
struct StubDetector : IDetector {
    int t = 0;
    std::vector<Box> detect(const Frame&) override {
        float x = 0.2f + 0.004f * t++;       // 一匹斑马从左往右走，旁边有只不动的鸟
        return { {x, 0.4f, x + 0.2f, 0.7f, 0.8f, 22},
                 {0.8f, 0.1f, 0.85f, 0.15f, 0.6f, 14} };
    }
};
int main() {
    StubCamera cam; StubDetector det; Config cfg; cfg.minSendMs = 0;
    run(cam, det, cfg, 100);
    std::printf("sent %d AF commands in 100 frames\n", cam.sent);
    return cam.sent > 0 ? 0 : 1;
}
#else
// ====================================================================
// 实机：CMake 给了 SONY_SDK_DIR 时定义 HAVE_SONY_CAMERA 并链接 src/sony_camera.cpp（见 HANDOFF.md 任务 6）。
#include "ncnn_detector.hpp"
#include <cstdlib>
#include <iostream>
#include <string>
#ifdef HAVE_SONY_CAMERA
#include "sony_camera.hpp"
#endif

int main(int argc, char** argv) {
    DetectorOptions dopt;
    for (int i = 1; i < argc; ++i) {
        std::string a = argv[i];
        if (a == "-t" && i + 1 < argc) dopt.threads = std::atoi(argv[++i]);
        else if (a == "-m" && i + 1 < argc) {
            std::string p = argv[++i]; dopt.param = p + ".param"; dopt.bin = p + ".bin";
        }
    }
    NcnnDetector det(dopt);
    if (!det.ok()) return 1;
#ifdef HAVE_SONY_CAMERA
    SonyCamera cam;
    if (!cam.connect()) { std::fprintf(stderr, "连接相机失败\n"); return 1; }
    Config cfg;
    // 最简单的开关（任务 10 的临时版）：终端里输入 p 回车 = 暂停/恢复，q 回车 = 退出
    std::atomic<bool> stop{false}, paused{false};
    std::thread keys([&] {
        std::string line;
        while (!stop && std::getline(std::cin, line)) {
            if (line == "q") stop = true;
            else if (line == "p") {
                paused = !paused;
                std::fprintf(stderr, paused ? "== 已暂停，对焦交还手动 ==\n" : "== 已恢复 ==\n");
            }
        }
    });
    std::fprintf(stderr, "运行中：p 回车 暂停/恢复，q 回车 退出\n");
    run(cam, det, cfg, -1, &stop, &paused);
    stop = true;
    keys.detach();
    return 0;
#else
    std::fprintf(stderr, "没有接入索尼 SDK：用 cmake -DSONY_SDK_DIR=... 重新配置（见 HANDOFF.md 任务 6）\n");
    return 1;
#endif
}
#endif
