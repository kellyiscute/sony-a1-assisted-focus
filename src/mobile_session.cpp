#include "mobile_session.hpp"
#include "gpu_channel.hpp"

#include <arpa/inet.h>
#include <array>
#include <condition_variable>
#include <mutex>
#include <poll.h>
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

enum class Exchange { Ok, Stopped, Failed, Timeout };

template<class Pump>
Exchange transfer(int fd, int control, const Pump& pump, Clock::time_point deadline,
                  const void* src, void* dst, size_t bytes) {
    size_t offset = 0;
    while (offset < bytes) {
        auto ms = duration_cast<milliseconds>(deadline - Clock::now()).count();
        if (ms <= 0) return Exchange::Timeout;
        pollfd fds[] = {{control, POLLIN, 0}, {fd, short(src ? POLLOUT : POLLIN), 0}};
        int ready = poll(fds, 2, int(ms));
        if (ready < 0 && errno == EINTR) continue;
        if (ready < 0) return Exchange::Failed;
        if (!ready) return Exchange::Timeout;
        if (fds[0].revents && !pump()) return Exchange::Stopped;
        if (!fds[1].revents) continue;
        auto n = src ? send(fd, static_cast<const uint8_t*>(src) + offset, bytes - offset,
                            MSG_DONTWAIT | MSG_NOSIGNAL)
                     : recv(fd, static_cast<uint8_t*>(dst) + offset, bytes - offset, MSG_DONTWAIT);
        if (n < 0 && (errno == EINTR || errno == EAGAIN)) continue;
        if (n <= 0) return Exchange::Failed;
        offset += n;
    }
    return Exchange::Ok;
}

int session(ICamera& cam, IDetector* detector, const DetectTiming* timing, int control, int preview,
            int gpuFd, Model model) {
    Preview output(preview);
    Focus focus(Config{});
    bool active = false;
    uint32_t epoch = 0, seq = 0, frames = 0, fps = 0;
    uint32_t pending = 0;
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
            std::vector<Box> boxes;
            if (gpuFd >= 0) {
                auto deadline = start + 500ms;
                auto state = Exchange::Ok;
                gpu::Result r{};
                if (pending) {
                    state = transfer(gpuFd, control, pump, deadline, nullptr, &r, sizeof r);
                    if (state == Exchange::Ok && (r.seq != pending || r.model != uint32_t(model)))
                        state = Exchange::Failed;
                    if (state == Exchange::Timeout) state = Exchange::Failed;
                    if (state == Exchange::Ok) pending = 0;
                }
                gpu::Request req{seq, uint32_t(model), uint32_t(frame.jpeg.size())};
                if (state == Exchange::Ok)
                    state = transfer(gpuFd, control, pump, deadline, &req, nullptr, sizeof req);
                if (state == Exchange::Ok)
                    state = transfer(gpuFd, control, pump, deadline, frame.jpeg.data(), nullptr, frame.jpeg.size());
                if (state == Exchange::Timeout) state = Exchange::Failed;
                if (state == Exchange::Ok) {
                    state = transfer(gpuFd, control, pump, deadline, nullptr, &r, sizeof r);
                    if (state == Exchange::Ok && !r.valid(req)) state = Exchange::Failed;
                    if (state == Exchange::Timeout) pending = req.seq;
                }
                if (state == Exchange::Stopped) break;
                if (state == Exchange::Failed) {
                    char marker = 'X';
                    send(gpuFd, &marker, 1, MSG_DONTWAIT | MSG_NOSIGNAL);
                    return 22;
                }
                if (state == Exchange::Ok) {
                    boxes.assign(r.boxes, r.boxes + r.count);
                    h[6] = r.decodeMs * 1000;
                    h[7] = r.inferMs * 1000;
                }
            } else {
                boxes = detector->detect(frame);
                h[6] = timing->decodeMs * 1000;
                h[7] = timing->inferMs * 1000;
            }
            if (!pump()) break;
            auto now = Clock::now();
            if (!cam.available()) { reply('L'); return 2; }
            if (active && generation == epoch && (now - start >= 500ms || !h[7])) {
                active = false;
                focus = Focus(Config{});
                if (!reply('P')) break;
            }
            auto aim = active && generation == epoch ? focus.update(boxes) : Focus::Aim{};
            if (aim) {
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
}

int runMobile(ICamera& cam, IDetector& detector, const DetectTiming& timing, int control, int preview) {
    return session(cam, &detector, &timing, control, preview, -1, Model::Yolo11);
}

int runMobileGpu(ICamera& cam, Model model, int control, int preview, int gpu) {
    if (gpu < 0) return 22;
    return session(cam, nullptr, nullptr, control, preview, gpu, model);
}
