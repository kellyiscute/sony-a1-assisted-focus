#include "ncnn_detector.hpp"

#include <cstdio>
#include <string>

static bool tracks(Model model, int cls) {
    TargetTracker tracker(Config{});
    return tracker.update({{.2f, .2f, .8f, .8f, .9f, cls, model}}).has_value();
}

int main() {
    DetectorOptions options;
    if (options.model != Model::Yolo11 || options.select("../bad")) return 1;
    if (!tracks(Model::Yolo11, 14) || tracks(Model::OpenImages, 14) ||
        tracks(Model::Yolo11, 0) || !tracks(Model::Yolo11s, 22) || tracks(Model::Yolo11s, 0) ||
        !tracks(Model::MegaDetector, 0) ||
        tracks(Model::MegaDetector, 1) || tracks(Model::MegaDetector, 2) ||
        tracks(Model::OpenImages, 381) || tracks(Model::OpenImages, 567) ||
        tracks(Model::OpenImages, -1) || tracks(Model::OpenImages, 601)) return 2;
    for (auto [id, name] : std::vector<std::pair<int, std::string>>{
            {106, "Cheetah"}, {307, "Leopard"}, {313, "Lion"}, {599, "Zebra"}, {9, "Antelope"}}) {
        if (!tracks(Model::OpenImages, id) || animalName(Model::OpenImages, id) != name) return 3;
    }
    int labels = 0;
    for (int i = 0; i < 601; ++i) labels += animalName(Model::OpenImages, i) != nullptr;
    if (labels != 109) return 4;
    std::vector<uint8_t> gray(416 * 416 * 3, 114);
    for (auto id : {"yolo11", "yolo11s", "oiv7", "mdv6"}) {
        if (!options.select(id)) return 5;
        NcnnDetector detector(options);
        if (!detector.ok() || !detector.detectRgb(gray.data(), 416, 416).empty() ||
            detector.lastTiming().inferMs <= 0) return 6;
    }
    options.prefix = "models/yolo11n_416.ncnn";
    NcnnDetector mismatch(options);
    if (!mismatch.ok() || !mismatch.detectRgb(gray.data(), 416, 416).empty() ||
        mismatch.lastTiming().inferMs != 0) return 7;
    std::puts("Model labels, tracker, blank frames and shape rejection passed");
}
