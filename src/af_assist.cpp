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
// 实机：SonyCamera 由手机端在核实 SDK 后实现（见 HANDOFF.md 任务 6）。
#include "ncnn_detector.hpp"
#include <cstdlib>
#include <string>
#if __has_include("sony_camera.hpp")
#include "sony_camera.hpp"
#define HAVE_SONY_CAMERA 1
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
    run(cam, det, cfg);
    return 0;
#else
    std::fprintf(stderr, "还没有 SonyCamera 实现（src/sony_camera.hpp），见 HANDOFF.md 任务 6\n");
    return 1;
#endif
}
#endif
