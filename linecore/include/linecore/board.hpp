#pragma once
#include "linecore/core.hpp"
namespace lc {
// Logical graph; cell IDs are local to a board, independent of LED order.
class Board {
public:
    static constexpr unsigned Capacity=64, Neighbors=8;
    static constexpr uint8_t Invalid=255;
    struct Cell { std::array<uint8_t,Neighbors> edges{}; uint8_t count=0; uint16_t firstPixel=UINT16_MAX, pixelCount=0; };
    uint8_t add(uint16_t first=UINT16_MAX,uint16_t count=0) {
        if(size_==Capacity||(count&&(first==UINT16_MAX||static_cast<unsigned>(first)+count>MaxPixels)))return Invalid;
        auto id=size_++;cells_[id].firstPixel=first;cells_[id].pixelCount=count;return id;
    }
    bool connect(uint8_t a,uint8_t b,bool both=true) {
        if(a>=size_||b>=size_||a==b)return false;
        bool ab=adjacent(a,b),ba=adjacent(b,a);
        if((!ab&&cells_[a].count==Neighbors)||(both&&!ba&&cells_[b].count==Neighbors))return false;
        if(!ab)cells_[a].edges[cells_[a].count++]=b;
        if(both&&!ba)cells_[b].edges[cells_[b].count++]=a;
        return true;
    }
    bool disconnect(uint8_t a,uint8_t b,bool both=true) {
        if(a>=size_||b>=size_)return false;
        auto erase=[&](uint8_t from,uint8_t to){auto& c=cells_[from];for(unsigned i=0;i<c.count;++i)if(c.edges[i]==to){for(unsigned j=i+1;j<c.count;++j)c.edges[j-1]=c.edges[j];--c.count;return true;}return false;};
        bool ok=erase(a,b);if(both)ok=erase(b,a)||ok;return ok;
    }
    const Cell* get(uint8_t id)const{return id<size_?&cells_[id]:nullptr;}
    bool adjacent(uint8_t a,uint8_t b)const{auto* c=get(a);if(!c)return false;for(unsigned i=0;i<c->count;++i)if(c->edges[i]==b)return true;return false;}
    // Returns path length including start and finish; zero means unreachable or insufficient capacity.
    unsigned route(uint8_t start,uint8_t end,uint8_t* out,unsigned capacity)const{
        if(start>=size_||end>=size_||!out)return 0;
        std::array<uint8_t,Capacity> prev{},q{},reverse{};prev.fill(Invalid);prev[start]=start;q[0]=start;unsigned head=0,tail=1;
        while(head<tail&&prev[end]==Invalid){auto at=q[head++];const auto& c=cells_[at];for(unsigned i=0;i<c.count;++i){auto n=c.edges[i];if(prev[n]==Invalid){prev[n]=at;q[tail++]=n;}}}
        if(prev[end]==Invalid)return 0;
        unsigned length=0;for(auto n=end;;n=prev[n]){reverse[length++]=n;if(n==start)break;}
        if(length>capacity)return 0;
        for(unsigned i=0;i<length;++i)out[i]=reverse[length-1-i];
        return length;
    }
    bool paint(uint8_t id,Color c,Color* pixels,unsigned count)const{const auto* cell=get(id);if(!cell||!pixels||!cell->pixelCount||static_cast<unsigned>(cell->firstPixel)+cell->pixelCount>count)return false;for(unsigned i=0;i<cell->pixelCount;++i)pixels[cell->firstPixel+i]=c;return true;}
private:
    std::array<Cell,Capacity> cells_{};uint8_t size_=0;
};
} // namespace lc
