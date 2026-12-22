#pragma once
#include <cstdint>

namespace xi12::native {
// Stable numeric labels in the private CSV. The first list opened in the
// logical frame matters, even if that list has already been submitted.
enum class BackgroundOpen : unsigned {
    None=0, Other=1, Transition=2, WindowClear=3, WorldClear=4, ExternalClear=5,
    Draw=6, WindowCopy=7, OtherCopy=8, TextureUpload=9, Readback=10,
    BufferUpload=11, Visibility=12, PreList=13, Present=14, Eye=15
};
struct BackgroundQueueTrace {
    unsigned first=0;
    void opened(BackgroundOpen reason) {
        if (!first) first=static_cast<unsigned>(reason);
    }
};

// Stored only after the real clear. Never postpone outstanding work.
struct BackgroundAutoDepth {
    bool known=false;
    unsigned mask=0, stencil=0;
    float depth=0;
    void invalidate() { known=false; }
    void record(unsigned bits,float z,unsigned value) {
        known=bits!=0 && z>=0.f && z<=1.f;
        mask=bits; depth=z; stencil=value;
    }
    bool same(unsigned bits,float z,unsigned value) const {
        return known && mask==bits && depth==z && stencil==value;
    }
};

// A single normalized D3D12 region. GPU resource identities are held
// separately by the device. A new command list or changed value forces a
// real clear. Integer coordinates are those after clipping to the viewport.
struct BackgroundWindowClear {
    unsigned flags=0, color=0, stencil=0;
    float z=0;
    int left=0, top=0, right=0, bottom=0;
    bool valid() const {
        return flags && z>=0.f && z<=1.f && left>=0 && top>=0 && right>left && bottom>top;
    }
    bool same(const BackgroundWindowClear &next) const {
        return valid() && flags==next.flags && color==next.color && stencil==next.stencil &&
            z==next.z && left==next.left && top==next.top && right==next.right && bottom==next.bottom;
    }
};
struct BackgroundClearProof {
    BackgroundWindowClear key{};
    uint64_t epoch=0;
    void invalidate() { key={}; }
    void record(const BackgroundWindowClear &k,uint64_t list) { key=k; epoch=list; }
    bool reuse(const BackgroundWindowClear &k,uint64_t list,bool same_resources) const {
        return same_resources && epoch==list && key.same(k);
    }
};

// Count potential full-size window copies. Keep them all because another
// surface can still read the window later in this update.
inline bool background_window_blit(bool hidden,bool known_pair,bool plain,bool entire,
                                   unsigned sourceLevel,unsigned targetLevel) {
    return hidden && known_pair && plain && entire && !sourceLevel && !targetLevel;
}
}
