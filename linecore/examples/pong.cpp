#include "../games/pong.hpp"
#include <iostream>
using namespace lc;
int main(){static Engine engine;Pong pong(engine);for(unsigned i=0;i<20000&&!pong.finished();++i){pong.input(i>1000);engine.step();}std::array<Color,60> pixels{};pong.draw(pixels.data(),pixels.size());std::cout<<"Pong: hits="<<pong.hits()<<", health="<<pong.health(0)<<'/'<<pong.health(1)<<'\n';return pong.finished()&&pong.hits()>0?0:1;}
