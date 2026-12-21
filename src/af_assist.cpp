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
#include "mobile_session.hpp"
#include <cerrno>
#include <dirent.h>
#include <dlfcn.h>
#include <fstream>
#include <sys/socket.h>
#include <turbojpeg.h>
#include <unistd.h>

static char probeUsb() {
    const std::string base = "/sys/bus/usb/devices/";
    auto* devices = opendir(base.c_str());
    if (!devices) return 'N';
    char result = 'N';
    while (auto* entry = readdir(devices)) {
        std::string dir = base + entry->d_name;
        unsigned vendor, bus, dev;
        if (!(std::ifstream(dir + "/idVendor") >> std::hex >> vendor) || vendor != 0x054c) continue;
        result = 'D';
        if (!(std::ifstream(dir + "/busnum") >> bus) || !(std::ifstream(dir + "/devnum") >> dev)) continue;
        char path[64];
        std::snprintf(path, sizeof path, "/dev/bus/usb/%03u/%03u", bus, dev);
        if (access(path, R_OK | W_OK) == 0) { result = 'U'; break; }
    }
    closedir(devices);
    return result;
}

static std::string env(const char* name) {
    const char* value = std::getenv(name);
    return value ? value : "";
}

// 网络连接（搜索、配对）可能远超 USB 的几秒，期间积压的心跳先读掉；收到别的指令就不再继续
static int drainHeartbeats(int control) {
    char buf[256];
    for (;;) {
        auto n = recv(control, buf, sizeof buf, MSG_DONTWAIT);
        if (n < 0) return errno == EAGAIN || errno == EWOULDBLOCK ? -1 : 1;
        if (n == 0) return 0;
        for (ssize_t i = 0; i < n; ++i)
            if (buf[i] != 'H') return buf[i] == 'Q' ? 0 : 1;
    }
}

static bool selfTest(NcnnDetector& det) {
    for (const char* adapter : {"libCr_PTP_USB.so", "libCr_PTP_IP.so"}) {
        auto library = dlopen(adapter, RTLD_NOW | RTLD_LOCAL);
        if (!library) return false;
        dlclose(library);
    }
    auto encoder = tjInitCompress();
    if (!encoder) return false;
    std::vector<uint8_t> rgb(416 * 416 * 3, 114);
    unsigned char* jpeg = nullptr;
    unsigned long length = 0;
    int err = tjCompress2(encoder, rgb.data(), 416, 0, 416, TJPF_RGB, &jpeg, &length, TJSAMP_420, 80, 0);
    tjDestroy(encoder);
    Frame f;
    if (!err) f.jpeg.assign(jpeg, jpeg + length);
    tjFree(jpeg);
    det.detect(f);
    return det.lastDecodedW() == 416 && det.lastTiming().inferMs > 0;
}
#endif

int main(int argc, char** argv) {
    DetectorOptions dopt;
    const bool gpu = argc >= 2 && std::string(argv[1]) == "--mobile-gpu";
    const bool mobile = gpu || (argc >= 2 && std::string(argv[1]) == "--mobile");
    const bool check = argc >= 2 && std::string(argv[1]) == "--self-test";
    if (mobile || check) {
        if (argc > 3 || (argc == 3 && !dopt.select(argv[2]))) return 1;
    } else for (int i = 1; i < argc; ++i) {
        std::string a = argv[i];
        if (a == "-t" && i + 1 < argc) dopt.threads = std::atoi(argv[++i]);
        else if (a == "-m" && i + 1 < argc) dopt.prefix = argv[++i];
        else return 1;
    }
#ifdef HAVE_SONY_CAMERA
    if (mobile) {
        std::unique_ptr<NcnnDetector> local;
        if (!gpu) {
            local = std::make_unique<NcnnDetector>(dopt);
            if (!local->ok()) return 1;
        }
        SonyCameraOptions options;
        options.singleSession = true;
        options.network = env("AF_LINK") == "ip";
        if (options.network) {
            options.ip = env("AF_IP");
            options.user = env("AF_USER");
            options.password = env("AF_PASSWORD");
            options.pinnedFingerprint = env("AF_FINGERPRINT");
        }
        unsetenv("AF_PASSWORD");
        char usb = options.network ? 'W' : probeUsb();
        if (send(3, &usb, 1, MSG_DONTWAIT | MSG_NOSIGNAL) != 1) return 1;
        SonyCamera camera(options);
        if (!camera.connect()) {
            switch (camera.failure()) {
                case ConnectFailure::NotFound: return options.network ? 23 : 21;
                case ConnectFailure::Fingerprint: return 24;
                case ConnectFailure::NeedCredentials: return 25;
                case ConnectFailure::Auth: return 26;
                default: return options.network ? 27 : 21;
            }
        }
        std::string print = camera.fingerprint();
        if (!print.empty() && print.size() <= 2048) {
            std::string message = "K" + std::to_string(print.size()) + ":" + print;
            if (send(3, message.data(), message.size(), MSG_NOSIGNAL) != (ssize_t)message.size()) return 1;
        }
        if (int code = drainHeartbeats(3); code >= 0) return code;
        if (gpu) return runMobileGpu(camera, dopt.model, 3, 4, 5);
        return runMobile(camera, *local, local->lastTiming(), 3, 4);
    }
    NcnnDetector det(dopt);
    if (!det.ok()) return 1;
    if (check) return selfTest(det) ? 0 : 20;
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
