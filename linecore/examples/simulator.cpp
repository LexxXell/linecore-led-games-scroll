#include "../games/console.hpp"
#include "../games/soundtrack.hpp"
#include "linecore/runtime.hpp"

#include <chrono>
#include <csignal>
#include <cstdio>
#include <cstring>
#include <thread>

#ifdef LINECORE_X11
#include <fcntl.h>
#include <unistd.h>
#include <cerrno>
#include <X11/Xlib.h>
#include <X11/keysym.h>
#endif

namespace {
using namespace lc;
constexpr unsigned Pixels = 120;
constexpr unsigned SampleRate = 48000;

#ifdef LINECORE_X11
class PipeOutput final : public audio::Output {
public:
    explicit PipeOutput(bool enabled) {
        if (enabled) {
            std::signal(SIGPIPE, SIG_IGN);
            pipe_ = popen("aplay -q -t raw -f S16_LE -c 2 -r 48000", "w");
            if (pipe_) {
                int fd = fileno(pipe_);
                const int flags = fcntl(fd, F_GETFL);
                if (flags != -1 && fcntl(fd, F_SETFL, flags | O_NONBLOCK) != -1) fd_ = fd;
            }
        }
    }
    ~PipeOutput() override { if (pipe_) pclose(pipe_); }
    bool write(const int16_t* stereo, unsigned frames) override {
        if (fd_ == -1) return false;
        const auto bytes = frames * sizeof(*stereo) * 2;
        const auto sent = ::write(fd_, stereo, bytes);
        return sent == static_cast<ssize_t>(bytes) || (sent == -1 && errno == EAGAIN);
    }
private:
    FILE* pipe_ = nullptr;
    int fd_ = -1;
};

#endif

int headless() {
    Console console;
    std::array<Color, Pixels> pixels{};
    uint32_t hash = 2166136261u;
    for (unsigned game = 0; game < static_cast<unsigned>(Console::Game::Count); ++game) {
        console.select(static_cast<Console::Game>(game));
        for (unsigned tick = 0; tick < 1400; ++tick) {
            const unsigned mask = tick % 3 ? 0 : buttonMask(Button::A) |
                                                      buttonMask(Button::Right);
            console.input(0, {tick * 8333ull, mask});
            console.input(1, {tick * 8333ull, mask});
            console.step();
            audio::Effect effect{};
            while (console.effect(effect)) {}
            console.draw(pixels.data(), pixels.size());
            for (const auto& c : pixels) {
                hash = (hash ^ c.r) * 16777619u;
                hash = (hash ^ c.g) * 16777619u;
                hash = (hash ^ c.b) * 16777619u;
            }
        }
        std::printf("Game %u, frame checksum %08x\n", game + 1, hash);
    }
    return 0;
}

#ifdef LINECORE_X11
uint32_t keyMask(KeySym key, unsigned& player) {
    player = 0;
    switch (key) {
    case XK_a: return buttonMask(Button::A);
    case XK_s: return buttonMask(Button::B);
    case XK_d: return buttonMask(Button::X);
    case XK_f: return buttonMask(Button::Y);
    case XK_Left: return buttonMask(Button::Left);
    case XK_Right: return buttonMask(Button::Right);
    case XK_Up: return buttonMask(Button::Up);
    case XK_Down: return buttonMask(Button::Down);
    case XK_Return: return buttonMask(Button::Start);
    case XK_bracketleft: return buttonMask(Button::LB);
    case XK_bracketright: return buttonMask(Button::RB);
    case XK_BackSpace: return buttonMask(Button::Select);
    case XK_j: player = 1; return buttonMask(Button::A);
    case XK_h: player = 1; return buttonMask(Button::Left);
    case XK_l: player = 1; return buttonMask(Button::Right);
    default: return 0;
    }
}

int graphical(bool sound) {
    Display* display = XOpenDisplay(nullptr);
    if (!display) {
        std::fputs("Could not open an X11 display. Use --headless for a display-free run.\n", stderr);
        return 1;
    }
    const int screen = DefaultScreen(display);
    constexpr int Pitch = 8, Width = Pixels * Pitch, Height = 96;
    auto window = XCreateSimpleWindow(display, RootWindow(display, screen), 0, 0,
        Width, Height, 0, BlackPixel(display, screen), BlackPixel(display, screen));
    auto close = XInternAtom(display, "WM_DELETE_WINDOW", False);
    XSetWMProtocols(display, window, &close, 1);
    XStoreName(display, window, "LineCore");
    XSelectInput(display, window, KeyPressMask | KeyReleaseMask | FocusChangeMask);
    XMapWindow(display, window);
    auto gc = XCreateGC(display, window, 0, nullptr);

    Console console;
    FixedClock clock;
    audio::Synth synth(SampleRate);
    audio::Sequencer sequence(synth);
    startSoundtrack(sequence);
    audio::NullOutput silent;
    PipeOutput pipe(sound);
    audio::Output* output = sound ? static_cast<audio::Output*>(&pipe) : &silent;
    std::array<int16_t, SampleRate / 120 * 2> pcm{};
    std::array<Pad, 2> pads{};
    std::array<Color, Pixels> pixels{};
    using Clock = std::chrono::steady_clock;
    const auto epoch = Clock::now();
    uint64_t lastFrame = 0;
    bool running = true;
    while (running) {
        const auto now = static_cast<uint64_t>(
            std::chrono::duration_cast<std::chrono::microseconds>(Clock::now() - epoch).count());
        while (XPending(display)) {
            XEvent event{};
            XNextEvent(display, &event);
            if (event.type == ClientMessage && event.xclient.data.l[0] == long(close))
                running = false;
            if (event.type == FocusOut) {
                pads = {};
                for (unsigned p = 0; p < pads.size(); ++p) console.input(p, pads[p]);
            }
            if (event.type != KeyPress && event.type != KeyRelease) continue;
            if (event.type == KeyRelease && XPending(display)) {
                XEvent next{};
                XPeekEvent(display, &next);
                if (next.type == KeyPress && next.xkey.time == event.xkey.time &&
                    next.xkey.keycode == event.xkey.keycode) {
                    XNextEvent(display, &next);
                    continue;
                }
            }
            const auto key = XLookupKeysym(&event.xkey, 0);
            if (key == XK_Escape) running = false;
            unsigned player = 0;
            const auto mask = keyMask(key, player);
            auto& pad = pads[player];
            if (event.type == KeyPress) pad.buttons |= mask;
            else pad.buttons &= ~mask;
            pad.timestampUs = now;
            console.input(player, pad);
        }
        clock.advance(now, [&] {
            console.step(clock.tickEndUs());
            audio::Effect effect{};
            while (console.effect(effect)) synth.play(effect);
            soundtrackEnabled(sequence, console.music());
            sequence.render(pcm.data(), SampleRate / 120);
            if (!output->write(pcm.data(), SampleRate / 120)) output = &silent;
        });
        if (now - lastFrame >= 16667) {
            console.draw(pixels.data(), pixels.size());
            for (unsigned i = 0; i < pixels.size(); ++i) {
                const auto c = pixels[i];
                XSetForeground(display, gc, (unsigned(c.r) << 16) | (unsigned(c.g) << 8) | c.b);
                XFillRectangle(display, window, gc, i * Pitch, 0, Pitch - 1, Height);
            }
            XFlush(display);
            lastFrame = now;
        }
        std::this_thread::sleep_for(std::chrono::milliseconds(1));
    }
    XFreeGC(display, gc);
    XCloseDisplay(display);
    return 0;
}
#endif
} // namespace

int main(int argc, char** argv) {
    if (argc == 2 && std::strcmp(argv[1], "--headless") == 0) return headless();
#ifdef LINECORE_X11
    if (argc == 1) return graphical(false);
    if (argc == 2 && std::strcmp(argv[1], "--audio") == 0) return graphical(true);
#endif
    std::fputs("Usage: linecore_sim --headless (X11 builds also accept --audio or no arguments)\n", stderr);
    return 1;
}
