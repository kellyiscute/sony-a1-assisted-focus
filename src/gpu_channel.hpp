#pragma once

#include "ncnn_detector.hpp"

#include <cerrno>
#include <sys/socket.h>

namespace gpu {

struct Request {
    uint32_t seq, model, bytes;
};

struct Result {
    uint32_t seq, model, count;
    float decodeMs, inferMs;
    Box boxes[50];

    bool valid(const Request& request) const {
        if (seq != request.seq || model != request.model || count > 50 ||
            !(decodeMs >= 0 && decodeMs <= 500 && inferMs > 0 && inferMs <= 500)) return false;
        for (uint32_t i = 0; i < count; ++i) {
            auto& b = boxes[i];
            if (uint32_t(b.model) != model || !animalName(b.model, b.cls) ||
                !(b.x0 >= 0 && b.x0 <= b.x1 && b.x1 <= 1 &&
                  b.y0 >= 0 && b.y0 <= b.y1 && b.y1 <= 1 &&
                  b.score > 0 && b.score <= 1)) return false;
        }
        return true;
    }
};

static_assert(sizeof(Request) == 12 && sizeof(Result) == 1420);

inline bool serve(int fd, Model model, IDetector& detector, const DetectTiming& timing) {
    Frame frame;
    for (;;) {
        Request request{};
        auto n = recv(fd, &request, sizeof request, MSG_WAITALL);
        if (n < 0 && errno == EINTR) continue;
        if (n == 0) return true;
        if (n != sizeof request || request.model != uint32_t(model) ||
            request.bytes == 0 || request.bytes > 16 * 1024 * 1024) return false;
        frame.jpeg.resize(request.bytes);
        if (recv(fd, frame.jpeg.data(), request.bytes, MSG_WAITALL) != request.bytes) return false;
        auto boxes = detector.detect(frame);
        if (timing.inferMs <= 0 || boxes.size() > 50) return false;
        Result r{};
        r.seq = request.seq;
        r.model = request.model;
        r.count = boxes.size();
        r.decodeMs = timing.decodeMs;
        r.inferMs = timing.inferMs;
        std::copy(boxes.begin(), boxes.end(), r.boxes);
        if (send(fd, &r, sizeof r, MSG_NOSIGNAL) != sizeof r) return false;
    }
}

}
