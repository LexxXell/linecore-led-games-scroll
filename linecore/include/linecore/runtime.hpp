#pragma once
#include "linecore/core.hpp"

namespace lc {

// All times are elapsed microseconds from a monotonic platform clock.
class FixedClock {
public:
    template<class Step>
    unsigned advance(uint64_t now, Step step) {
        if (!started_) {
            started_ = true;
            previous_ = now;
            return 0;
        }
        if (now < previous_) return 0;
        const auto elapsed = now - previous_;
        previous_ = now;
        constexpr uint64_t maxElapsed = 100000;
        discardedUs_ += elapsed - std::min(elapsed, maxElapsed);
        phase_ += std::min(elapsed, maxElapsed) * 120;
        unsigned count = 0;
        while (phase_ >= 1000000 && count < 4) {
            phase_ -= 1000000;
            tickEndUs_ = now - phase_ / 120;
            step();
            ++count;
        }
        skippedTicks_ += phase_ / 1000000;
        phase_ %= 1000000;
        return count;
    }

    uint64_t tickEndUs() const { return tickEndUs_; }
    uint64_t skippedTicks() const { return skippedTicks_; }
    uint64_t discardedUs() const { return discardedUs_; }

private:
    uint64_t previous_ = 0, tickEndUs_ = 0, phase_ = 0, skippedTicks_ = 0, discardedUs_ = 0;
    bool started_ = false;
};

// Update the lookup table outside the render loop. Apply calibration before
// the electrical current estimate so it receives the actual output channels.
class ColorCalibration {
public:
    bool configure(float gamma, Color whiteBalance = White) {
        if (!std::isfinite(gamma) || gamma <= 0 || gamma > 5) return false;
        for (unsigned i = 0; i < curve_.size(); ++i)
            curve_[i] = static_cast<uint8_t>(std::lround(255 * std::pow(i / 255.f, gamma)));
        whiteBalance_ = whiteBalance;
        calibrated_ = true;
        return true;
    }

    void apply(Color* pixels, unsigned count) const {
        if (!calibrated_ || !pixels || count > MaxPixels) return;
        for (unsigned i = 0; i < count; ++i) {
            auto& p = pixels[i];
            p.r = static_cast<uint8_t>(curve_[p.r] * whiteBalance_.r / 255);
            p.g = static_cast<uint8_t>(curve_[p.g] * whiteBalance_.g / 255);
            p.b = static_cast<uint8_t>(curve_[p.b] * whiteBalance_.b / 255);
        }
    }

private:
    std::array<uint8_t, 256> curve_{};
    Color whiteBalance_ = White;
    bool calibrated_ = false;
};

// One caller-owned history color per physical pixel. Clear history on blackout
// and whenever the meaning of the physical mapping changes.
inline void compositeTrail(Color* pixels, Color* history, unsigned count, uint8_t retention) {
    if (!pixels || !history || count > MaxPixels) return;
    auto decay = [&](uint8_t channel) { return static_cast<uint8_t>(channel * retention / 255); };
    for (unsigned i = 0; i < count; ++i) {
        auto& current = pixels[i];
        auto& previous = history[i];
        current.r = std::max(current.r, decay(previous.r));
        current.g = std::max(current.g, decay(previous.g));
        current.b = std::max(current.b, decay(previous.b));
        previous = current;
    }
}

struct DisplayLimit {
    uint8_t brightness = 8;
    uint32_t budgetMilliAmps = 0;
    uint16_t idleMilliAmpsPerPixel = 0;
    uint16_t fullChannelMilliAmps = 0;
    bool blackout = true;
};

// Model each channel linearly and round down so the estimated load stays within budget.
// A black frame still draws the strip's idle current.
inline bool limitDisplay(Color* pixels, unsigned count, const DisplayLimit& limit) {
    if (!pixels || !count || count > MaxPixels) return false;
    const auto idle = uint64_t(count) * limit.idleMilliAmpsPerPixel;
    const bool valid = limit.fullChannelMilliAmps && limit.budgetMilliAmps > idle;
    unsigned level = valid && !limit.blackout ? limit.brightness : 0;
    uint32_t channelSum = 0;
    for (unsigned i = 0; i < count; ++i)
        channelSum += pixels[i].r + pixels[i].g + pixels[i].b;
    if (level && channelSum) {
        const auto available = (limit.budgetMilliAmps - idle) * uint64_t(255) * 255u;
        const auto demand = uint64_t(channelSum) * limit.fullChannelMilliAmps;
        level = static_cast<unsigned>(std::min<uint64_t>(level, available / demand));
    }
    for (unsigned i = 0; i < count; ++i) {
        auto& p = pixels[i];
        p = {uint8_t(p.r * level / 255), uint8_t(p.g * level / 255),
             uint8_t(p.b * level / 255)};
    }
    return valid;
}

} // namespace lc
