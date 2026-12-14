#pragma once
#include "pong.hpp"
#include "linecore/board.hpp"
#include "linecore/audio.hpp"
#include <optional>

namespace lc {

struct Pad {
    uint64_t timestampUs = 0;
    uint32_t buttons = 0;
    int16_t x = 0, y = 0, rightX = 0, rightY = 0; // -512 through 512
    uint16_t leftTrigger = 0, rightTrigger = 0; // 0 through 1023
};

class Console {
public:
    enum class Game : uint8_t { Pong, Hero, Labyrinth, Snake, Board, Count };
    void select(Game game);
    void input(unsigned player, Pad pad);
    void step(uint64_t tickEndUs = 0);
    void draw(Color* pixels, unsigned count) const;
    bool paused() const { return paused_; }
    bool music() const { return !menu_ && !paused_ && !won_ && selected_ != Game::Hero; }
    bool blackout() const { return blackout_; }
    uint8_t brightness() const { return brightness_; }
    void brightness(uint8_t value) { brightness_ = std::min<uint8_t>(value, 64); }
    void sharedPad(bool enabled) { sharedPad_ = enabled; }
    void solo(bool enabled) { solo_ = enabled; }
    void audioOffset(int milliseconds) { offsetTicks_ = std::clamp(milliseconds, -500, 500) * 120 / 1000; }
    bool effect(audio::Effect& effect);

private:
    static constexpr unsigned Cells = 24;
    static constexpr unsigned Body = 12;
    struct Snake {
        std::array<uint8_t, Body> body{};
        unsigned size = 1;
        int direction = 1;
    };

    Engine engine_;
    std::optional<Pong> pong_;
    Game selected_ = Game::Pong;
    bool menu_ = true, paused_ = false, blackout_ = false, sharedPad_ = false, solo_ = true;
    uint8_t brightness_ = 8;
    struct ActionEdge { uint64_t timestamp; uint8_t player; bool down; };
    std::array<Pad, 2> pads_{};
    std::array<ActionEdge, 48> actions_{};
    unsigned actionCount_ = 0;
    void updatePad(unsigned player, Pad pad);
    void pongInput(uint64_t tickEndUs);
    std::array<uint32_t, 2> pressed_{}, released_{};
    std::array<audio::Effect, 8> effects_{};
    unsigned effectCount_ = 0;
    void sound(audio::Effect effect);
    void hero();
    void createMaze();
    void labyrinth();
    void snake();
    void board();

    uint64_t tick_ = 0;
    int offsetTicks_ = 0;
    unsigned note_ = 0, streak_ = 0;
    bool holding_ = false;
    static constexpr unsigned MazeWidth = 8, MazeCells = 64;
    Board maze_;
    unsigned location_ = 0, key_ = 0, door_ = 0;
    bool hasKey_ = false, won_ = false;
    std::array<Snake, 2> snakes_{};
    unsigned food_ = 0, portal_ = 0;
    Board graph_;
    std::array<uint8_t, 2> seats_{};
    unsigned turn_ = 0, moves_ = 0, branch_ = 0;
};

} // namespace lc
