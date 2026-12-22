// af_poke — 把对焦点依次移到 中心 → 左上 → 右上 → 右下 → 左下 → 中心，每处停 3 秒，
// 让用户看相机屏幕确认对焦框确实移动、四角位置和预期一致（HANDOFF 任务 6 第二步）。
//   af_poke [touch]     加 touch 参数则用遥控触摸代替移动 AF 区域位置
#include "sony_camera.hpp"

#include <cstring>

int main(int argc, char** argv) {
    SonyCameraOptions o;
    o.useRemoteTouch = argc > 1 && std::strcmp(argv[1], "touch") == 0;
    SonyCamera cam(o);
    if (!cam.connect()) return 1;
    std::printf("相机：%s，方式：%s\n", cam.model().c_str(), o.useRemoteTouch ? "遥控触摸" : "AF 区域位置");
    std::printf("请先在相机上设好：AF-C，对焦区域 = 跟踪：定点（或 定点）\n");
    const struct { float x, y; const char* name; } pts[] = {
        {0.5f, 0.5f, "中心"}, {0.1f, 0.1f, "左上"}, {0.9f, 0.1f, "右上"},
        {0.9f, 0.9f, "右下"}, {0.1f, 0.9f, "左下"}, {0.5f, 0.5f, "中心"}};
    int ok = 0;
    for (auto& p : pts) {
        bool r = cam.setAfPoint(p.x, p.y);
        ok += r;
        std::printf("-> %s (%.1f, %.1f)  %s\n", p.name, p.x, p.y, r ? "已发送" : "失败");
        std::this_thread::sleep_for(std::chrono::seconds(3));
    }
    std::printf("成功 %d / 6。请告诉 Claude 相机屏幕上对焦框实际出现的位置。\n", ok);
    return ok == 6 ? 0 : 1;
}
