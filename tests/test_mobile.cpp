#include "mobile_session.hpp"

#include <arpa/inet.h>
#include <array>
#include <cstdlib>
#include <poll.h>
#include <sys/socket.h>
#include <unistd.h>

using namespace std::chrono_literals;

static void require(bool value, const char* message) {
    if (!value) {
        std::fprintf(stderr, "FAIL: %s\n", message);
        std::exit(1);
    }
}

struct Rig : ICamera, IDetector {
    std::atomic<int> sent{0}, captured{0}, detected{0};
    std::atomic<bool> connected{true}, reject{false}, hold{false};
    std::atomic<bool> inside{false};
    DetectTiming timing{1, 2, 3};
    bool available() const override { return connected; }
    bool getLiveView(Frame& frame) override {
        std::this_thread::sleep_for(5ms);
        frame.jpeg.assign(128 * 1024, uint8_t(++captured));
        return connected;
    }
    bool setAfPoint(float, float) override {
        ++sent;
        return !reject;
    }
    std::vector<Box> detect(const Frame&) override {
        ++detected;
        inside = true;
        while (hold) std::this_thread::sleep_for(1ms);
        inside = false;
        return {{.3f, .2f, .6f, .8f, .9f, 22}};
    }
};

struct Test {
    Rig rig;
    int control[2], preview[2];
    std::thread worker;
    int result = -1;
    Test() {
        require(!socketpair(AF_UNIX, SOCK_STREAM, 0, control) &&
                !socketpair(AF_UNIX, SOCK_STREAM, 0, preview), "socketpair");
        int size = 4096;
        setsockopt(preview[1], SOL_SOCKET, SO_SNDBUF, &size, sizeof(size));
        worker = std::thread([this]{
            result = runMobile(rig, rig, rig.timing, control[1], preview[1]);
        });
        expect('C');
        expect('P');
        until([&]{ return rig.captured >= 3; });
        require(!rig.sent && !rig.detected, "preview only by default");
    }
    ~Test() {
        shutdown(control[0], SHUT_RDWR);
        if (worker.joinable()) worker.join();
        for (int fd : {control[0], control[1], preview[0], preview[1]}) close(fd);
    }
    template <class F> void until(F condition) {
        for (int i = 0; i < 500 && !condition(); ++i) std::this_thread::sleep_for(2ms);
        require(condition(), "timed out");
    }
    void sendCode(char code) {
        require(send(control[0], &code, 1, MSG_NOSIGNAL) == 1, "control write");
    }
    void expect(char code) {
        pollfd p{control[0], POLLIN, 0};
        char reply;
        require(poll(&p, 1, 800) == 1 && read(control[0], &reply, 1) == 1 && code == reply, "ack");
    }
    uint32_t readFrame() {
        std::array<uint32_t, 18> h{};
        require(recv(preview[0], h.data(), sizeof h, MSG_WAITALL) == sizeof h, "preview header");
        for (auto& field : h) field = ntohl(field);
        require(h[0] == 0x41463131 && h[4] == 128 * 1024, "wire format");
        std::vector<unsigned char> data(h[4]);
        require(recv(preview[0], data.data(), data.size(), MSG_WAITALL) == ssize_t(data.size()) &&
                data.front() == uint8_t(h[1]) && data.back() == data.front(), "frame pairing");
        return h[17];
    }
};

int main() {
    alarm(15);
    {
        Config cfg;
        Focus f(cfg);
        auto start = Focus::Clock::now();
        auto one = f.update({{.3f, .2f, .6f, .8f, .9f, 22}});
        require(f.due(one, start), "initial detection");
        f.sent(one, start);
        auto moved = f.update({{.4f, .2f, .7f, .8f, .9f, 22}});
        require(!f.due(moved, start + 20ms), "throttled");
        require(!f.due(f.update({}), start + 120ms) && f.target(), "memory without stale AF");
    }
    {
        Test test;
        test.rig.hold = true;
        test.sendCode('A');
        test.expect('A');
        test.until([&]{ return test.rig.inside.load(); });
        test.sendCode('P');
        test.rig.hold = false;
        test.expect('P');
        require(!test.rig.sent, "pause during inference");
        for (int n : {1, 2}) {
            test.sendCode('A');
            test.expect('A');
            test.until([&]{ return test.rig.sent == n; });
            test.sendCode('P');
            test.expect('P');
        }
        require(test.readFrame() == 0 && test.readFrame() > 0, "blocked preview dropped frames");
        test.rig.reject = true;
        test.sendCode('A');
        test.expect('A');
        test.expect('F');
        std::this_thread::sleep_for(120ms);
        require(test.rig.sent == 3, "AF rejection pauses");
        test.sendCode('Q');
        test.worker.join();
        require(test.result == 0, "stop with blocked preview");
    }
    {
        Test test;
        test.rig.hold = true;
        test.sendCode('A');
        test.expect('A');
        test.until([&]{ return test.rig.inside.load(); });
        test.rig.connected = false;
        test.rig.hold = false;
        test.expect('L');
        test.worker.join();
        require(!test.rig.sent && test.result == 2, "disconnect during inference");
    }
    {
        Test test;
        test.rig.hold = true;
        test.sendCode('A');
        test.expect('A');
        test.until([&]{ return test.rig.inside.load(); });
        std::this_thread::sleep_for(520ms);
        test.rig.hold = false;
        test.expect('P');
        test.worker.join();
        require(!test.rig.sent && !test.result, "stale frame, then heartbeat timeout");
    }
    std::puts("mobile session checks passed");
}
