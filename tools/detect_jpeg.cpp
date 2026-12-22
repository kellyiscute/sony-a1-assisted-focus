// detect_jpeg — 对 JPEG 文件离线跑检测：打印框和耗时，可选输出画了框的图片
//
//   detect_jpeg [-m 模型前缀] [-t 线程数] [-o 输出目录] a.jpg b.jpg ...
//   模型前缀默认 models/yolo11n_416.ncnn（自动拼 .param / .bin）
//
// 输出每行：文件  解码ms 推理ms 后处理ms  框数  [类别 分数 x0 y0 x1 y1 (归一化)]...
// 最后打印平均耗时。被 TargetTracker 选中的那个框用红色，其余动物框用绿色。
#include "ncnn_detector.hpp"

#include <turbojpeg.h>

#include <cstdlib>
#include <cstring>
#include <fstream>
#include <iterator>
#include <string>

static bool readFile(const std::string& p, std::vector<uint8_t>& out) {
    std::ifstream f(p, std::ios::binary);
    if (!f) return false;
    out.assign(std::istreambuf_iterator<char>(f), {});
    return true;
}

static void drawRect(std::vector<uint8_t>& img, int W, int H, const Box& b, uint8_t r, uint8_t g, uint8_t bl) {
    int x0 = (int)(b.x0 * (W - 1)), x1 = (int)(b.x1 * (W - 1));
    int y0 = (int)(b.y0 * (H - 1)), y1 = (int)(b.y1 * (H - 1));
    auto put = [&](int x, int y) {
        if (x < 0 || y < 0 || x >= W || y >= H) return;
        uint8_t* p = &img[((size_t)y * W + x) * 3]; p[0] = r; p[1] = g; p[2] = bl;
    };
    for (int t = 0; t < 3; ++t) {
        for (int x = x0; x <= x1; ++x) { put(x, y0 + t); put(x, y1 - t); }
        for (int y = y0; y <= y1; ++y) { put(x0 + t, y); put(x1 - t, y); }
    }
}

int main(int argc, char** argv) {
    DetectorOptions o;
    std::string outDir;
    std::vector<std::string> files;
    for (int i = 1; i < argc; ++i) {
        std::string a = argv[i];
        if (a == "--model") {
            if (i + 1 == argc || !o.select(argv[++i])) return 1;
        }
        else if (a == "-m" && i + 1 < argc) o.prefix = argv[++i];
        else if (a == "-t" && i + 1 < argc) o.threads = std::atoi(argv[++i]);
        else if (a == "-o" && i + 1 < argc) outDir = argv[++i];
        else files.push_back(a);
    }
    NcnnDetector det(o);
    if (!det.ok()) return 1;

    tjhandle dec = tjInitDecompress(), enc = tjInitCompress();
    double sumD = 0, sumI = 0, sumP = 0; int n = 0;
    for (const auto& path : files) {
        Frame f;
        if (!readFile(path, f.jpeg)) { std::fprintf(stderr, "读不到 %s\n", path.c_str()); continue; }
        det.detect(f);                      // 第一次调用含预热，不计时
        auto boxes = det.detect(f);
        const auto& t = det.lastTiming();
        if (t.inferMs <= 0) { std::fprintf(stderr, "推理失败 %s\n", path.c_str()); return 1; }
        if (n > 0 || files.size() == 1) { sumD += t.decodeMs; sumI += t.inferMs; sumP += t.postMs; }
        ++n;
        std::printf("%s  %.1f %.1f %.1f  %zu", path.c_str(), t.decodeMs, t.inferMs, t.postMs, boxes.size());
        for (const auto& b : boxes)
            std::printf("  [%s %.2f %.3f %.3f %.3f %.3f]", animalName(b.model, b.cls), b.score, b.x0, b.y0, b.x1, b.y1);
        std::printf("\n");

        if (!outDir.empty()) {
            int w, h, ss, cs;
            if (tjDecompressHeader3(dec, f.jpeg.data(), f.jpeg.size(), &w, &h, &ss, &cs) != 0) continue;
            std::vector<uint8_t> rgb((size_t)w * h * 3);
            tjDecompress2(dec, f.jpeg.data(), f.jpeg.size(), rgb.data(), w, 0, h, TJPF_RGB, 0);
            Config cfg; TargetTracker tr(cfg);
            tr.update(boxes);
            for (const auto& b : boxes) drawRect(rgb, w, h, b, 0, 220, 0);
            if (tr.target()) drawRect(rgb, w, h, *tr.target(), 255, 0, 0);
            unsigned char* jpg = nullptr; unsigned long sz = 0;
            tjCompress2(enc, rgb.data(), w, 0, h, TJPF_RGB, &jpg, &sz, TJSAMP_420, 85, 0);
            std::string name = path.substr(path.find_last_of('/') + 1);
            std::ofstream(outDir + "/" + name, std::ios::binary).write((const char*)jpg, sz);
            tjFree(jpg);
        }
    }
    int m = files.size() > 1 ? n - 1 : n;
    if (m > 0)
        std::printf("平均（%d 张）：解码 %.1f ms  推理 %.1f ms  后处理 %.1f ms  线程 %d\n",
                    m, sumD / m, sumI / m, sumP / m, o.threads);
    tjDestroy(dec); tjDestroy(enc);
    return 0;
}
