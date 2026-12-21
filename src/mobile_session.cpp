#include "mobile_session.hpp"

#include <arpa/inet.h>
#include <array>
#include <condition_variable>
#include <mutex>
#include <sys/socket.h>

namespace {
using Clock = Focus::Clock;
using namespace std::chrono;
using Header = std::array<uint32_t, 18>;

class Preview {
    struct Packet {
        Header header;
        Frame frame;
    };
    int fd;
    std::mutex mutex;
    std::condition_variable ready;
    std::optional<Packet> pending;
    bool done = false;
    uint32_t dropped = 0;
    std::thread writer;

    bool writeAll(const void* data, size_t size) {
        auto* p = static_cast<const uint8_t*>(data);
        while (size) {
            auto n = send(fd, p, size, MSG_NOSIGNAL);
            if (n < 0 && errno == EINTR) continue;
            if (n <= 0) return false;
            p += n;
            size -= n;
        }
        return true;
    }

    void sendLoop() {
        for (;;) {
            std::unique_lock<std::mutex> lock(mutex);
            ready.wait(lock, [&]{ return done || pending; });
            if (done) return;
            Packet packet = std::move(*pending);
            pending.reset();
            lock.unlock();
            if (!writeAll(packet.header.data(), sizeof(Header)) ||
                !writeAll(packet.frame.jpeg.data(), packet.frame.jpeg.size())) return;
        }
    }
public:
    explicit Preview(int socket) : fd(socket), writer([this]{ sendLoop(); }) {}
    ~Preview() {
        {
            std::lock_guard<std::mutex> lock(mutex);
            done = true;
        }
        ready.notify_one();
        shutdown(fd, SHUT_RDWR);
        writer.join();
    }
    void publish(Header header, Frame&& frame) {
        std::lock_guard<std::mutex> lock(mutex);
        if (pending) ++dropped;
        header.back() = dropped;
        for (auto& field : header) field = htonl(field);
        pending = Packet{header, std::move(frame)};
        ready.notify_one();
    }
};

uint32_t us(Clock::duration d) {
    return duration_cast<microseconds>(d).count();
}
}

int runMobile(ICamera& cam, IDetector& detector, const DetectTiming& timing, int control, int preview) {
    Preview output(preview);
    Focus focus(Config{});
    bool active = false;
    uint32_t epoch = 0, seq = 0, frames = 0, fps = 0;
    auto heartbeat = Clock::now(), lastFrame = heartbeat, window = heartbeat;
    auto reply = [&](char code) {
        return send(control, &code, 1, MSG_DONTWAIT | MSG_NOSIGNAL) == 1;
    };
    auto pump = [&] {
        if (Clock::now() - heartbeat > 1500ms) return false;
        char buf[64];
        auto n = recv(control, buf, sizeof(buf), MSG_DONTWAIT);
        if (n < 0) return errno == EAGAIN || errno == EINTR;
        if (!n || n == sizeof(buf)) return false;
        for (int i = 0; i < n; ++i) {
            char code = buf[i];
            if (code == 'H') heartbeat = Clock::now();
            else if (code == 'A' || code == 'P') {
                focus = Focus(Config{});
                ++epoch;
                active = code == 'A' && seq && Clock::now() - lastFrame < 500ms;
                if (!reply(active ? 'A' : 'P')) return false;
            } else return false;
        }
        return true;
    };
    if (!reply('C') || !reply('P')) return 1;
    while (pump()) {
        Frame frame;
        auto start = Clock::now();
        auto generation = epoch;
        if (!cam.available() || start - lastFrame > (seq ? 1500ms : 8s)) {
            reply('L');
            return 2;
        }
        if (!cam.getLiveView(frame)) {
            std::this_thread::sleep_for(5ms);
            continue;
        }
        auto captured = Clock::now();
        if (!pump()) break;
        if (!cam.available() || frame.jpeg.empty() || frame.jpeg.size() > 16 * 1024 * 1024) {
            reply('L');
            return 2;
        }
        if (active && captured - lastFrame >= 500ms) {
            active = false;
            focus = Focus(Config{});
            if (!reply('P')) break;
        }
        lastFrame = captured;
        auto stamp = duration_cast<milliseconds>(captured.time_since_epoch()).count();
        Header h{0x41463131, ++seq, uint32_t(stamp >> 32), uint32_t(stamp),
                 uint32_t(frame.jpeg.size()), us(captured - start)};
        if (active && generation == epoch) {
            auto aim = focus.update(detector.detect(frame));
            h[6] = timing.decodeMs * 1000;
            h[7] = timing.inferMs * 1000;
            if (!pump()) break;
            auto now = Clock::now();
            if (!cam.available()) { reply('L'); return 2; }
            if (generation == epoch && (now - start > 500ms || timing.inferMs <= 0)) {
                active = false;
                focus = Focus(Config{});
                if (!reply('P')) break;
            }
            if (active && generation == epoch && aim) {
                if (focus.due(aim, now)) {
                    if (!cam.setAfPoint(aim->first, aim->second)) {
                        active = false;
                        focus = Focus(Config{});
                        if (!reply('F')) break;
                    } else focus.sent(aim, now);
                    h[8] = us(Clock::now() - now);
                }
                if (active) {
                    auto b = *focus.target();
                    h[9] = 1;
                    h[10] = aim->first * 10000;
                    h[11] = aim->second * 10000;
                    h[12] = b.x0 * 10000;
                    h[13] = b.y0 * 10000;
                    h[14] = b.x1 * 10000;
                    h[15] = b.y1 * 10000;
                }
            }
        }
        ++frames;
        if (captured - window >= 1s) {
            fps = frames * 10000000ULL / us(captured - window);
            window = captured;
            frames = 0;
        }
        h[16] = fps;
        output.publish(h, std::move(frame));
    }
    return 0;
}
