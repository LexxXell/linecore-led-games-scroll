#pragma once
#include "linecore/core.hpp"
namespace lc {
// A small game defined entirely through the public SDK. This headless driver
// plays an idealized two-player match; physical input is an adapter concern.
class Pong {
    Engine& game_;
    SpaceId field_{}; EntityId ball_{}; ZoneId left_{},right_{};
    std::array<int,2> hp_{5,5}; unsigned hits_=0;
public:
    explicit Pong(Engine& game):game_(game){
        field_=game_.space(100);
        ball_=game_.point(field_,50,White,35);
        left_=game_.zone(Zone{field_,3,3});right_=game_.zone(Zone{field_,97,3});
        game_.get(left_)->color={0,220,220,230};game_.get(right_)->color={0,220,220,230};
        game_.get(ball_)->maxSpeed=90;
        game_.on(EventKind::Press,[this](Engine& g,const Event& event){
            if(event.button!=Button::A||event.player<0||event.player>1||finished())return;
            const unsigned player = event.player;
            Scalar position, velocity;
            SpaceId space;
            const bool hit = g.containsAt(player == 0 ? left_ : right_, ball_, event.fraction) &&
                g.positionAt(ball_, event.fraction, position, space) &&
                g.velocityAt(ball_, event.fraction, velocity) &&
                (player == 0 ? velocity < 0 : velocity > 0) &&
                g.travel(ball_, space, position);
            if (hit) {
                g.get(ball_)->velocity = -velocity * 1.08f;
                ++hits_;
            } else {
                --hp_[player];
            }
        });
        game_.on(EventKind::Boundary,ball_,[this](Engine& g,const Event& event){
            if(finished())return;
            const unsigned p=event.side<0?0:1;--hp_[p];auto* ball=g.get(ball_);ball->position=50;ball->velocity=p==0?35:-35;
        });
    }
    void input(bool miss=false, unsigned first=0){
        for(unsigned p=first;p<2;++p){auto* ball=game_.get(ball_);const bool near=game_.contains(p==0?left_:right_,ball_);const bool moving=p==0?ball->velocity<0:ball->velocity>0;
            game_.setButton(p,Button::A,near&&moving&&!(miss&&p==1));}
    }
    bool finished()const{return hp_[0]<=0||hp_[1]<=0;}
    unsigned hits()const{return hits_;}
    int health(unsigned p)const{return hp_[p];}
    void draw(Color* pixels, unsigned count) const {
        constexpr unsigned HealthPixels = 5;
        if (count < 2 * HealthPixels + 1) {
            render(game_, {field_, 0, 100}, pixels, count, count);
            return;
        }
        const unsigned fieldPixels = count - 2 * HealthPixels;
        render(game_, {field_, 0, 100}, pixels + HealthPixels, fieldPixels, fieldPixels);
        for (unsigned i = 0; i < HealthPixels; ++i) {
            pixels[i] = i < static_cast<unsigned>(std::max(0, hp_[0])) ? Green : Color{35, 0, 0};
            pixels[count - 1 - i] = i < static_cast<unsigned>(std::max(0, hp_[1])) ?
                Green : Color{35, 0, 0};
        }
    }
};
} // namespace lc
