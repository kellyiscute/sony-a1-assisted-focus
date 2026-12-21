#include "gpu_channel.hpp"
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
}

extern "C" JNIEXPORT jlong JNICALL Java_app_alphafocus_Gpu_load(
        JNIEnv* env, jclass, jstring id, jstring prefix) {
    DetectorOptions options;
    options.vulkan = true;
    if (!options.select(text(env, id))) return 0;
    options.prefix = text(env, prefix);
    if (options.prefix.empty()) return 0;
    auto net = std::make_unique<Network>(options);
    if (!net->detector.ok()) return 0;
    std::vector<uint8_t> gray(416 * 416 * 3, 114);
    for (int i = 0; i < 3; ++i) {
        net->detector.detectRgb(gray.data(), 416, 416);
        if (net->detector.lastTiming().inferMs <= 0) return 0;
    }
    return reinterpret_cast<jlong>(net.release());
}

extern "C" JNIEXPORT jboolean JNICALL Java_app_alphafocus_Gpu_serve(
        JNIEnv*, jclass, jlong handle, jint fd) {
    auto* net = reinterpret_cast<Network*>(handle);
    return net && gpu::serve(fd, net->model, net->detector, net->detector.lastTiming());
}

extern "C" JNIEXPORT void JNICALL Java_app_alphafocus_Gpu_release(JNIEnv*, jclass, jlong handle) {
    delete reinterpret_cast<Network*>(handle);
}
