#include "gpu_channel.hpp"
#include <atomic>
#include <chrono>
#include <jni.h>

namespace {
struct Network {
    Model model;
    NcnnDetector detector;
    explicit Network(const DetectorOptions& options) : model(options.model), detector(options) {}
};

std::string text(JNIEnv* env, jstring value) {
    auto p = env->GetStringUTFChars(value, nullptr);
    if (!p) return {};
    std::string result(p);
    env->ReleaseStringUTFChars(value, p);
    return result;
}

std::atomic<bool> cancelled{false};
std::atomic<long long> stage{0}, done{0}, total{0}, work{0};
std::chrono::steady_clock::time_point began;
std::vector<std::pair<long long, long long>> profile;

void report(int s, long long d, long long t) {
    long long w = s == 3 && t > 0 ? 20 + 900 * d / t : s == 4 && t > 0 ? 920 + 60 * d / t :
                  s == 5 ? 990 : s >= 6 ? 1000 : s * 10;
    total = t;
    done = d;
    stage = s;
    work = w;
    auto ms = std::chrono::duration_cast<std::chrono::milliseconds>(
        std::chrono::steady_clock::now() - began).count();
    if (profile.empty() || w >= profile.back().second + 10 || (w > profile.back().second && s != 3))
        profile.emplace_back(ms, w);
}
}

extern "C" JNIEXPORT jlong JNICALL Java_app_alphafocus_Gpu_load(
        JNIEnv* env, jclass, jstring id, jstring prefix, jstring cache) {
    cancelled = false;
    began = std::chrono::steady_clock::now();
    profile.clear();
    report(1, 0, 0);
    DetectorOptions options;
    options.vulkan = true;
    options.cancel = &cancelled;
    options.progress = [](int s, size_t d, size_t t) { report(s, d, t); };
    if (!options.select(text(env, id))) return 0;
    options.prefix = text(env, prefix);
    options.pipelineCache = text(env, cache);
    if (options.prefix.empty()) return 0;
    auto net = std::make_unique<Network>(options);
    if (!net->detector.ok() || cancelled) return 0;
    std::vector<uint8_t> gray(416 * 416 * 3, 114);
    for (int i = 0; i < 3; ++i) {
        report(4, i, 3);
        net->detector.detectRgb(gray.data(), 416, 416);
        if (net->detector.lastTiming().inferMs <= 0 || cancelled) return 0;
    }
    report(4, 3, 3);
    if (!net->detector.cacheLoaded() && !options.pipelineCache.empty()) {
        report(5, 0, 0);
        net->detector.saveCache();
    }
    report(6, 0, 0);
    return reinterpret_cast<jlong>(net.release());
}

extern "C" JNIEXPORT void JNICALL Java_app_alphafocus_Gpu_progress(JNIEnv* env, jclass, jlongArray out) {
    jlong values[4] = {stage, done, total, work};
    env->SetLongArrayRegion(out, 0, 4, values);
}

extern "C" JNIEXPORT jlongArray JNICALL Java_app_alphafocus_Gpu_profile(JNIEnv* env, jclass) {
    std::vector<jlong> flat;
    for (auto& [ms, w] : profile) {
        flat.push_back(ms);
        flat.push_back(w);
    }
    jlongArray out = env->NewLongArray(flat.size());
    if (out) env->SetLongArrayRegion(out, 0, flat.size(), flat.data());
    return out;
}

extern "C" JNIEXPORT void JNICALL Java_app_alphafocus_Gpu_cancel(JNIEnv*, jclass) {
    cancelled = true;
}

extern "C" JNIEXPORT jboolean JNICALL Java_app_alphafocus_Gpu_serve(
        JNIEnv*, jclass, jlong handle, jint fd) {
    auto* net = reinterpret_cast<Network*>(handle);
    return net && gpu::serve(fd, net->model, net->detector, net->detector.lastTiming());
}

extern "C" JNIEXPORT void JNICALL Java_app_alphafocus_Gpu_release(JNIEnv*, jclass, jlong handle) {
    delete reinterpret_cast<Network*>(handle);
}
