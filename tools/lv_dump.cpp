// lv_dump — 连接相机，存几帧实时画面并打印尺寸和取帧耗时（HANDOFF 任务 6 第一步）
//   lv_dump [张数=5] [输出目录=.]
#include "sony_camera.hpp"

#include <turbojpeg.h>

#include <cstdlib>
#include <fstream>
#include <string>

int main(int argc, char** argv) {
    int n = argc > 1 ? std::atoi(argv[1]) : 5;
    std::string dir = argc > 2 ? argv[2] : ".";
    SonyCamera cam;
    if (!cam.connect()) return 1;
    std::printf("相机：%s\n", cam.model().c_str());
    tjhandle tj = tjInitDecompress();
    int saved = 0, tries = 0;
    auto t0 = std::chrono::steady_clock::now();
    while (saved < n && tries < n * 200) {
        ++tries;
        Frame f;
        if (!cam.getLiveView(f)) { std::this_thread::sleep_for(std::chrono::milliseconds(10)); continue; }
        int w = 0, h = 0, ss = 0, cs = 0;
        int bad = tjDecompressHeader3(tj, f.jpeg.data(), f.jpeg.size(), &w, &h, &ss, &cs);
        std::string path = dir + "/lv_" + std::to_string(saved) + ".jpg";
        std::ofstream(path, std::ios::binary).write((const char*)f.jpeg.data(), f.jpeg.size());
        std::printf("%s  %zu 字节  %dx%d%s\n", path.c_str(), f.jpeg.size(), w, h,
                    bad ? "  （JPEG 头解析失败：数据前面可能有额外头部，需要找 FFD8 偏移）" : "");
        ++saved;
    }
    double s = std::chrono::duration<double>(std::chrono::steady_clock::now() - t0).count();
    std::printf("取到 %d 帧，用时 %.2f 秒（约 %.1f fps，含写文件）\n", saved, s, saved / s);
    tjDestroy(tj);
    return saved > 0 ? 0 : 1;
}
