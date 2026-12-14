#include "console.hpp"

namespace lc {
namespace {
constexpr auto A = buttonMask(Button::A);
constexpr auto B = buttonMask(Button::B);
constexpr auto Left = buttonMask(Button::Left);
constexpr auto Right = buttonMask(Button::Right);
constexpr auto Start = buttonMask(Button::Start);
constexpr auto Select = buttonMask(Button::Select);
constexpr uint32_t Notes[] = {A, B, buttonMask(Button::X), buttonMask(Button::Y),
                             A | B, A, B | buttonMask(Button::Y), buttonMask(Button::X)};
constexpr Color GameColors[] = {Blue, Purple, Gold, Green, Red};
}

void Console::select(Game game) {
    if (game >= Game::Count) return;
    selected_ = game;
    menu_ = paused_ = won_ = holding_ = hasKey_ = false;
    tick_ = note_ = streak_ = effectCount_ = actionCount_ = 0;
    engine_.reset();
    pong_.reset();
    if (game == Game::Pong) pong_.emplace(engine_);
    if (game == Game::Labyrinth) createMaze();
    if (game == Game::Snake) {
        snakes_ = {};
        snakes_[0].body[0] = 2;
        snakes_[1].body[0] = Cells - 3;
        snakes_[1].direction = -1;
        food_ = Cells / 2;
        portal_ = 0;
    }
    if (game == Game::Board) {
        graph_ = {};
        for (unsigned i = 0; i < 10; ++i) graph_.add();
        for (uint8_t i = 0; i < 10; ++i) graph_.connect(i, (i + 1) % 10, false);
        graph_.connect(2, 6, false);
        graph_.connect(5, 9, false);
        seats_ = {};
        turn_ = moves_ = branch_ = 0;
    }
}

void Console::input(unsigned player, Pad pad) {
    if (player >= pads_.size()) return;
    if (sharedPad_) {
        if (player != 0) return;
        Pad second = pad;
        second.buttons = (pad.buttons & buttonMask(Button::RB)) ? A : 0;
        if (pad.rightX < -192) second.buttons |= Left;
        if (pad.rightX > 192) second.buttons |= Right;
        updatePad(1, second);
    }
    if (pad.x < -192) pad.buttons |= Left;
    if (pad.x > 192) pad.buttons |= Right;
    updatePad(player, pad);
}

void Console::updatePad(unsigned player, Pad pad) {
    if (((pads_[player].buttons ^ pad.buttons) & A) && actionCount_ < actions_.size())
        actions_[actionCount_++] = {pad.timestampUs, static_cast<uint8_t>(player), bool(pad.buttons & A)};
    pressed_[player] |= pad.buttons & ~pads_[player].buttons;
    released_[player] |= pads_[player].buttons & ~pad.buttons;
    pads_[player] = pad;
}

void Console::sound(audio::Effect effect) {
    if (effectCount_ < effects_.size()) effects_[effectCount_++] = effect;
}

bool Console::effect(audio::Effect& effect) {
    if (!effectCount_) return false;
    effect = effects_[0];
    for (unsigned i = 1; i < effectCount_; ++i) effects_[i - 1] = effects_[i];
    --effectCount_;
    return true;
}

void Console::pongInput(uint64_t tickEndUs) {
    const unsigned human = solo_ && !sharedPad_ ? 1u : 2u;
    if (human == 1) pong_->input(false, 1);
    float previous = 0;
    for (unsigned i = 0; i < actionCount_; ++i) {
        const auto& edge = actions_[i];
        if (edge.player >= human) continue;
        const auto age = tickEndUs > edge.timestamp ? tickEndUs - edge.timestamp : 0;
        const float fraction = tickEndUs && edge.timestamp ?
            1.f - float(std::min<uint64_t>(age, 8334)) * (120.f / 1000000.f) : 0.f;
        previous = std::max(previous, fraction);
        engine_.setButton(edge.player, Button::A, edge.down, previous);
    }
    for (unsigned p = 0; p < human; ++p) {
        const auto& pad = pads_[p];
        engine_.setButton(p, Button::A, bool(pad.buttons & A));
        engine_.setAxis(p, Axis::LeftX, pad.x / 512.f);
        engine_.setAxis(p, Axis::LeftY, pad.y / 512.f);
        engine_.setAxis(p, Axis::RightX, pad.rightX / 512.f);
        engine_.setAxis(p, Axis::RightY, pad.rightY / 512.f);
        engine_.setAxis(p, Axis::LeftTrigger, pad.leftTrigger / 1023.f);
        engine_.setAxis(p, Axis::RightTrigger, pad.rightTrigger / 1023.f);
    }
}

void Console::step(uint64_t tickEndUs) {
    const auto buttons = pressed_[0];
    if (buttons & Select) blackout_ = !blackout_;
    if (menu_) {
        if (buttons & buttonMask(Button::LB)) offsetTicks_ = std::max(-60, offsetTicks_ - 1);
        if (buttons & buttonMask(Button::RB)) offsetTicks_ = std::min(60, offsetTicks_ + 1);
        const auto count = static_cast<unsigned>(Game::Count);
        const auto index = static_cast<unsigned>(selected_);
        if (buttons & Left) selected_ = static_cast<Game>((index + count - 1) % count);
        if (buttons & Right) selected_ = static_cast<Game>((index + 1) % count);
        if (buttons & buttonMask(Button::Up)) brightness(brightness_ + 2);
        if ((buttons & buttonMask(Button::Down)) && brightness_ >= 2) brightness_ -= 2;
        if (buttons & buttonMask(Button::Y)) {
            sharedPad_ = !sharedPad_;
            pads_[1] = {};
        }
        if (buttons & buttonMask(Button::X)) solo_ = !solo_;
        if (buttons & A) select(selected_);
    } else if (buttons & B && paused_) {
        menu_ = true;
    } else if (buttons & Start) {
        paused_ = !paused_;
    } else if (paused_ && (buttons & A)) {
        select(selected_);
    } else if (!paused_ && !won_) {
        ++tick_;
        switch (selected_) {
        case Game::Pong: {
            const auto hits = pong_->hits();
            const auto health = pong_->health(0) + pong_->health(1);
            pongInput(tickEndUs);
            engine_.step();
            if (hits != pong_->hits()) sound(audio::Effect::Impact);
            if (health != pong_->health(0) + pong_->health(1)) sound(audio::Effect::Damage);
            won_ = pong_->finished();
            break;
        }
        case Game::Hero: hero(); break;
        case Game::Labyrinth: labyrinth(); break;
        case Game::Snake: snake(); break;
        case Game::Board: board(); break;
        case Game::Count: break;
        }
    }
    pressed_.fill(0);
    released_.fill(0);
    actionCount_ = 0;
}

void Console::hero() {
    if (tick_ >= 120 && tick_ <= 540 && (tick_ - 120) % 60 == 0) sound(audio::Effect::Beat);
    const auto now = static_cast<int64_t>(tick_) + offsetTicks_;
    const auto target = 120 + 60 * static_cast<int>(note_);
    const auto required = Notes[note_];
    const bool hold = note_ % 4 == 3;
    if (holding_) {
        if ((pads_[0].buttons & required) != required || (released_[0] & required)) {
            holding_ = false;
            streak_ = 0;
            ++note_;
            sound(audio::Effect::Damage);
        } else if (now >= target + 20) {
            holding_ = false;
            ++streak_;
            ++note_;
            sound(audio::Effect::Impact);
        }
    } else if (now > target + 8) {
        streak_ = 0;
        ++note_;
        sound(audio::Effect::Damage);
    } else if (now >= target - 8 && (pressed_[0] & required) &&
               (pads_[0].buttons & (A | B | buttonMask(Button::X) | buttonMask(Button::Y))) == required) {
        if (hold) holding_ = true;
        else {
            ++note_;
            ++streak_;
            sound(audio::Effect::Impact);
        }
    }
    won_ = note_ == std::size(Notes);
}

void Console::createMaze() {
    maze_ = {};
    for (unsigned i = 0; i < MazeCells; ++i) maze_.add();
    std::array<bool, MazeCells> visited{};
    std::array<uint8_t, MazeCells> path{};
    unsigned depth = 1;
    visited[0] = true;
    while (depth) {
        const auto cell = path[depth - 1];
        std::array<uint8_t, 4> choices{};
        unsigned count = 0;
        auto consider = [&](unsigned next) {
            if (!visited[next]) choices[count++] = next;
        };
        if (cell % MazeWidth) consider(cell - 1);
        if (cell % MazeWidth + 1 < MazeWidth) consider(cell + 1);
        if (cell >= MazeWidth) consider(cell - MazeWidth);
        if (cell + MazeWidth < MazeCells) consider(cell + MazeWidth);
        if (!count) {
            --depth;
            continue;
        }
        const auto next = choices[engine_.random() % count];
        maze_.connect(cell, next);
        visited[next] = true;
        path[depth++] = next;
    }
    location_ = 0;
    door_ = MazeCells - 1;
    const auto length = maze_.route(0, door_, path.data(), path.size());
    key_ = path[length / 2];
}

void Console::labyrinth() {
    const auto buttons = pressed_[0];
    int next = location_;
    if ((buttons & Left) && location_ % MazeWidth) --next;
    else if ((buttons & Right) && location_ % MazeWidth + 1 < MazeWidth) ++next;
    else if ((buttons & buttonMask(Button::Up)) && location_ >= MazeWidth) next -= MazeWidth;
    else if ((buttons & buttonMask(Button::Down)) && location_ + MazeWidth < MazeCells)
        next += MazeWidth;
    if (maze_.adjacent(location_, next) && (next != int(door_) || hasKey_)) location_ = next;
    if (location_ == key_ && !hasKey_) {
        hasKey_ = true;
        sound(audio::Effect::Treasure);
    }
    if (location_ == door_) {
        won_ = true;
        sound(audio::Effect::Victory);
    }
}

void Console::snake() {
    for (unsigned p = 0; p < 2; ++p) {
        if (pressed_[p] & Left) snakes_[p].direction = -1;
        if (pressed_[p] & Right) snakes_[p].direction = 1;
    }
    if (pressed_[0] & A) portal_ = 120;
    if (portal_) --portal_;
    if (tick_ % 16) return;
    unsigned next[2]{};
    bool grow[2]{};
    for (unsigned p = 0; p < 2; ++p) {
        constexpr unsigned span = Cells / 2;
        const auto head = snakes_[p].body[0];
        const auto space = head / span;
        next[p] = space * span + (head % span + span + snakes_[p].direction) % span;
        if (portal_ && next[p] == 5) next[p] = 18;
        else if (portal_ && next[p] == 18) next[p] = 5;
        grow[p] = next[p] == food_ && snakes_[p].size < Body;
    }
    won_ = next[0] == next[1] ||
        (next[0] == snakes_[1].body[0] && next[1] == snakes_[0].body[0]);
    for (unsigned p = 0; p < 2; ++p)
        for (unsigned q = 0; q < 2; ++q)
            for (unsigned j = 0; j < snakes_[q].size - !grow[q]; ++j)
                won_ |= next[p] == snakes_[q].body[j];
    if (won_) {
        sound(audio::Effect::Damage);
        return;
    }
    for (unsigned p = 0; p < 2; ++p) {
        auto& snake = snakes_[p];
        snake.size += grow[p];
        for (unsigned j = snake.size - 1; j > 0; --j) snake.body[j] = snake.body[j - 1];
        snake.body[0] = next[p];
    }
    if (next[0] == food_ || next[1] == food_) {
        std::array<bool, Cells> occupied{};
        for (const auto& snake : snakes_)
            for (unsigned j = 0; j < snake.size; ++j) occupied[snake.body[j]] = true;
        unsigned start = engine_.random() % Cells;
        unsigned tries = 0;
        while (tries++ < Cells && occupied[start]) start = (start + 1) % Cells;
        won_ = occupied[start];
        food_ = start;
        sound(audio::Effect::Treasure);
    }
}

void Console::board() {
    const auto buttons = pressed_[turn_];
    const auto* cell = graph_.get(seats_[turn_]);
    if (buttons & Right) branch_ = (branch_ + 1) % cell->count;
    if (!(buttons & A)) return;
    if (!moves_) {
        moves_ = 1 + engine_.random() % 6;
        return;
    }
    seats_[turn_] = cell->edges[branch_];
    branch_ = 0;
    if (!--moves_) turn_ = 1 - turn_;
    sound(audio::Effect::Impact);
}

void Console::draw(Color* pixels, unsigned count) const {
    if (!pixels || !count || count > MaxPixels) return;
    std::fill(pixels, pixels + count, Black);
    if (blackout_) return;
    auto mark = [&](unsigned index, unsigned length, Color color) {
        const auto first = index * count / length;
        auto end = std::max(first + 1, (index + 1) * count / length);
        std::fill(pixels + first, pixels + end, color);
    };
    if (menu_) {
        for (unsigned i = 0; i < static_cast<unsigned>(Game::Count); ++i) {
            auto color = GameColors[i];
            if (i != static_cast<unsigned>(selected_)) color = {uint8_t(color.r / 8),
                uint8_t(color.g / 8), uint8_t(color.b / 8)};
            mark(i, static_cast<unsigned>(Game::Count), color);
        }
    } else if (paused_) {
        mark(1, 3, Gold);
    } else if (won_ && selected_ != Game::Pong) {
        mark(1, 3, selected_ == Game::Snake ? Red : Green);
    } else switch (selected_) {
    case Game::Pong: pong_->draw(pixels, count); break;
    case Game::Hero: {
        constexpr Color lanes[] = {Green, Red, Blue, Gold};
        const auto target = 120 + 60 * static_cast<int>(note_);
        const auto distance = target - static_cast<int>(tick_) - offsetTicks_;
        const auto cursor = static_cast<unsigned>(std::clamp(7 - distance / 8, 0, 7));
        for (unsigned i = 0; i < 4; ++i) {
            mark(i * 8 + 7, 32, {20, 20, 20});
            if (Notes[note_] & (1u << i))
                mark(i * 8 + cursor, 32, holding_ ? White : lanes[i]);
        }
        break;
    }
    case Game::Labyrinth: {
        const unsigned start = location_ / MazeWidth * MazeWidth;
        for (unsigned i = 0; i < MazeWidth; ++i) {
            const auto cell = start + i;
            Color color{0, 0, 10};
            if (cell >= MazeWidth && maze_.adjacent(cell, cell - MazeWidth)) color.b = 160;
            if (cell + MazeWidth < MazeCells && maze_.adjacent(cell, cell + MazeWidth)) color.g = 160;
            if (cell == key_ && !hasKey_) color = Gold;
            if (cell == door_) color = hasKey_ ? Green : Red;
            if (cell == location_) color.r = 255;
            // Each cell has a distinct position and a separator for its right wall.
            mark(i * 2, MazeWidth * 2, color);
            if (i + 1 < MazeWidth && maze_.adjacent(cell, cell + 1))
                mark(i * 2 + 1, MazeWidth * 2, {28, 28, 28});
        }
        break;
    }
    case Game::Snake:
        mark(food_, Cells, Gold);
        if (portal_) { mark(5, Cells, Purple); mark(18, Cells, Purple); }
        for (unsigned p = 0; p < 2; ++p)
            for (unsigned j = 0; j < snakes_[p].size; ++j)
                mark(snakes_[p].body[j], Cells, p ? Blue : Green);
        break;
    case Game::Board: {
        constexpr unsigned physical[] = {0, 1, 4, 5, 8, 9, 2, 3, 6, 7};
        for (unsigned i = 0; i < 10; ++i) mark(i, 10, {10, 10, 10});
        if (moves_) mark(physical[graph_.get(seats_[turn_])->edges[branch_]], 10, Gold);
        mark(physical[seats_[0]], 10, Green);
        mark(physical[seats_[1]], 10, Blue);
        if (seats_[0] == seats_[1]) mark(physical[seats_[0]], 10, White);
        break;
    }
    case Game::Count: break;
    }
}

} // namespace lc
