// ncnn_detector.cpp — JPEG 解码 -> letterbox -> ncnn 推理 -> 解码 YOLO 输出 -> NMS
#include "ncnn_detector.hpp"

#include <datareader.h>
#include <net.h>          // ncnn
#if NCNN_VULKAN
#include <gpu.h>
#include <layer.h>
#include <pipelinecache.h>
#endif
#include <turbojpeg.h>

#include <chrono>
#include <cstdio>

namespace {
using clk = std::chrono::steady_clock;
double ms(clk::time_point a, clk::time_point b) {
    return std::chrono::duration<double, std::milli>(b - a).count();
}

struct Progress : ncnn::DataReader {
    FILE* fp;
    size_t total, done = 0;
    const DetectorOptions& opt;
    Progress(FILE* f, size_t size, const DetectorOptions& o) : fp(f), total(size), opt(o) {}
    size_t read(void* buf, size_t size) const override {
        if (opt.cancel && *opt.cancel) return 0;
        size_t n = std::fread(buf, 1, size, fp);
        const_cast<Progress*>(this)->done += n;
        if (opt.progress) opt.progress(3, done, total);
        return n;
    }
};

bool loadWeights(ncnn::Net& net, const DetectorOptions& opt, const std::string& path) {
    FILE* fp = std::fopen(path.c_str(), "rb");
    if (!fp) return false;
    std::fseek(fp, 0, SEEK_END);
    long size = std::ftell(fp);
    std::fseek(fp, 0, SEEK_SET);
    Progress reader(fp, size > 0 ? size_t(size) : 0, opt);
    int ret = net.load_model(reader);
    std::fclose(fp);
    return ret == 0 && size > 0 && reader.done == size_t(size);
}
}  // namespace

struct NcnnDetector::Impl {
#if NCNN_VULKAN
    std::unique_ptr<ncnn::PipelineCache> cache;
    bool cacheLoaded = false;
#endif
    ncnn::Net net;
    tjhandle tj = nullptr;
    std::vector<uint8_t> rgb;
    bool loaded = false;
    std::vector<float> bestScores;
    std::vector<int> bestClasses;
};

bool DetectorOptions::select(const std::string& id) {
    if (id == "yolo11") model = Model::Yolo11;
    else if (id == "yolo11s") model = Model::Yolo11s;
    else if (id == "oiv7") model = Model::OpenImages;
    else if (id == "mdv6") model = Model::MegaDetector;
    else return false;
    return true;
}

NcnnDetector::NcnnDetector(const DetectorOptions& o) : impl(new Impl), opt(o) {
    impl->net.opt.num_threads = opt.threads;
    auto report = [&](int stage) { if (opt.progress) opt.progress(stage, 0, 0); };
    if (opt.vulkan) {
#if NCNN_VULKAN
        report(1);
        if (ncnn::create_gpu_instance() != 0 || ncnn::get_gpu_count() < 1 ||
            ncnn::get_default_gpu_index() < 0 || ncnn::get_gpu_info().type() > 1) return;
        impl->net.set_vulkan_device(ncnn::get_default_gpu_index());
        if (!opt.pipelineCache.empty()) {
            impl->cache = std::make_unique<ncnn::PipelineCache>(impl->net.vulkan_device());
            FILE* fp = std::fopen(opt.pipelineCache.c_str(), "rb");
            if (fp) {
                impl->cacheLoaded = impl->cache->load_cache(fp) == 0;
                std::fclose(fp);
                if (!impl->cacheLoaded) impl->cache = std::make_unique<ncnn::PipelineCache>(impl->net.vulkan_device());
            }
            impl->net.opt.pipeline_cache = impl->cache.get();
        }
#else
        return;
#endif
    }
    impl->net.opt.use_vulkan_compute = opt.vulkan;
    impl->net.opt.lightmode = true;
    // ARM 上 ncnn 默认开 fp16 存储/计算（use_fp16_* 默认为 true），无需手动设置
    if (opt.prefix.empty()) {
        switch (opt.model) {
            case Model::Yolo11: opt.prefix = "models/yolo11n_416.ncnn"; break;
            case Model::Yolo11s: opt.prefix = "models/yolo11s_416.ncnn"; break;
            case Model::OpenImages: opt.prefix = "models/oiv7_416.ncnn"; break;
            case Model::MegaDetector: opt.prefix = "models/mdv6_416.ncnn"; break;
        }
    }
    if (opt.vulkan) report(2);
    if (impl->net.load_param((opt.prefix + ".param").c_str()) != 0 ||
        (opt.vulkan ? !loadWeights(impl->net, opt, opt.prefix + ".bin")
                    : impl->net.load_model((opt.prefix + ".bin").c_str()) != 0)) {
        std::fprintf(stderr, "NcnnDetector: 读取模型失败 %s\n", opt.prefix.c_str());
        return;
    }
#if NCNN_VULKAN
    if (opt.vulkan) {
        if (!impl->net.opt.use_vulkan_compute || !impl->net.vulkan_device()) return;
        int convolutions = 0;
        for (auto* layer : impl->net.layers()) {
            if (layer->type.find("Convolution") != 0) continue;
            if (!layer->support_vulkan) return;
            ++convolutions;
        }
        if (!convolutions) return;
    }
#endif
    impl->tj = tjInitDecompress();
    impl->loaded = impl->tj != nullptr;
}

NcnnDetector::~NcnnDetector() {
    if (impl && impl->tj) tjDestroy(impl->tj);
}

bool NcnnDetector::ok() const { return impl->loaded; }

bool NcnnDetector::cacheLoaded() const {
#if NCNN_VULKAN
    return impl->cacheLoaded;
#else
    return false;
#endif
}

bool NcnnDetector::saveCache() const {
#if NCNN_VULKAN
    if (!impl->loaded || !impl->cache || opt.pipelineCache.empty()) return false;
    std::string temp = opt.pipelineCache + ".tmp";
    FILE* fp = std::fopen(temp.c_str(), "wb");
    if (!fp) return false;
    bool ok = impl->cache->save_cache(fp) == 0;
    ok = std::fflush(fp) == 0 && ok;
    ok = std::fclose(fp) == 0 && ok;
    if (ok && std::rename(temp.c_str(), opt.pipelineCache.c_str()) == 0) return true;
    std::remove(temp.c_str());
    return false;
#else
    return false;
#endif
}

std::vector<Box> NcnnDetector::detect(const Frame& f) {
    timing = {};
    decW = decH = 0;
    if (!impl->loaded || f.jpeg.empty()) return {};
    auto t0 = clk::now();

    int w = 0, h = 0, subsamp = 0, cs = 0;
    if (tjDecompressHeader3(impl->tj, f.jpeg.data(), (unsigned long)f.jpeg.size(), &w, &h, &subsamp, &cs) != 0)
        return {};
    if (w <= 0 || h <= 0 || w > 8192 || h > 8192) return {};
    // 用 libjpeg-turbo 的 DCT 缩放直接解码成小图：长边不小于模型输入即可，省解码和缩放时间
    int nsf = 0;
    tjscalingfactor* sf = tjGetScalingFactors(&nsf);
    int bestW = w, bestH = h;
    for (int i = 0; i < nsf; ++i) {
        int sw = TJSCALED(w, sf[i]), sh = TJSCALED(h, sf[i]);
        if (std::max(sw, sh) >= opt.inputSize && sw * sh < bestW * bestH) { bestW = sw; bestH = sh; }
    }
    impl->rgb.resize((size_t)bestW * bestH * 3);
    if (tjDecompress2(impl->tj, f.jpeg.data(), (unsigned long)f.jpeg.size(), impl->rgb.data(),
                      bestW, 0, bestH, TJPF_RGB, TJFLAG_FASTDCT) != 0) {
        // 有些相机 JPEG 带尾部垃圾数据会报警告，tjGetErrorCode 为 TJERR_WARNING 时图像仍可用
        if (tjGetErrorCode(impl->tj) != TJERR_WARNING) return {};
    }
    decW = bestW; decH = bestH;
    auto t1 = clk::now();
    double decodeMs = ms(t0, t1);
    auto out = detectRgb(impl->rgb.data(), bestW, bestH);
    timing.decodeMs = decodeMs;
    return out;
}

std::vector<Box> NcnnDetector::detectRgb(const uint8_t* rgb, int w, int h) {
    timing = {};
    if (!impl->loaded || w <= 0 || h <= 0) return {};
    auto t0 = clk::now();

    // letterbox：等比缩放到 inputSize 以内，四周补灰（114），与 Ultralytics 训练时一致
    const int S = opt.inputSize;
    float scale = std::min((float)S / w, (float)S / h);
    int rw = std::max(1, (int)std::lround(w * scale)), rh = std::max(1, (int)std::lround(h * scale));
    int padL = (S - rw) / 2, padT = (S - rh) / 2;
    ncnn::Mat small = ncnn::Mat::from_pixels_resize(rgb, ncnn::Mat::PIXEL_RGB, w, h, rw, rh);
    ncnn::Mat in;
    ncnn::copy_make_border(small, in, padT, S - rh - padT, padL, S - rw - padL,
                           ncnn::BORDER_CONSTANT, 114.f);
    const float norm[3] = {1 / 255.f, 1 / 255.f, 1 / 255.f};
    in.substract_mean_normalize(nullptr, norm);

    ncnn::Extractor ex = impl->net.create_extractor();
    if (ex.input("in0", in) != 0) return {};
    ncnn::Mat out;
    if (ex.extract("out0", out) != 0 || out.empty()) return {};
    auto t1 = clk::now();

    const bool coco = opt.model == Model::Yolo11 || opt.model == Model::Yolo11s;
    const int nc = coco ? 80 : opt.model == Model::OpenImages ? 601 : 3;
    if (out.dims != 2 || out.w != 3549 || out.h != 4 + nc || out.elempack != 1 ||
        out.elemsize != sizeof(float)) return {};
    std::vector<Box> cand;
    impl->bestScores.assign(out.w, opt.preScore);
    impl->bestClasses.assign(out.w, -1);
    for (int c = 0; c < nc; ++c) {
        if (coco && !animalName(opt.model, c)) continue;
        const float* scores = out.row(4 + c);
        for (int i = 0; i < out.w; ++i) {
            if (scores[i] > impl->bestScores[i]) {
                impl->bestScores[i] = scores[i];
                impl->bestClasses[i] = c;
            }
        }
    }
    for (int i = 0; i < out.w; ++i) {
        int bestC = impl->bestClasses[i];
        float bestS = impl->bestScores[i];
        if (!animalName(opt.model, bestC) || bestS > 1) continue;
        float cx = out.row(0)[i], cy = out.row(1)[i], bw = out.row(2)[i], bh = out.row(3)[i];
        if (!std::isfinite(cx + cy + bw + bh) || bw <= 0 || bh <= 0) continue;
        // 去掉 letterbox，换算到原图归一化坐标
        auto nx = [&](float x) { return std::clamp((x - padL) / scale / w, 0.f, 1.f); };
        auto ny = [&](float y) { return std::clamp((y - padT) / scale / h, 0.f, 1.f); };
        cand.push_back({nx(cx - bw / 2), ny(cy - bh / 2), nx(cx + bw / 2), ny(cy + bh / 2),
                        bestS, bestC, opt.model});
    }

    // 不分类别的 NMS（IoU 对 x、y 分别缩放不变，所以在归一化坐标下算即可）
    std::sort(cand.begin(), cand.end(), [](const Box& a, const Box& b) { return a.score > b.score; });
    std::vector<Box> keep;
    for (const auto& c : cand) {
        bool dup = false;
        for (const auto& k : keep)
            if (iou(c, k) > opt.nmsIou) { dup = true; break; }
        if (!dup) keep.push_back(c);
        if (keep.size() >= 50) break;
    }
    auto t2 = clk::now();
    timing.inferMs = ms(t0, t1);
    timing.postMs = ms(t1, t2);
    return keep;
}
