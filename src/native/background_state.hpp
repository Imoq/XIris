#pragma once
#include <windows.h>
#include <cstring>

namespace xi12::native {
// D3DSBT_ALL only. This is owned by the token, never by a comparison
// window. No references to device memory and no process-wide cache.
// Keep the same key sets and apply order as the four original maps.
class BackgroundFullState {
    DWORD render_[174-7];
    DWORD stage_[8][28];
    float vs_[96][4], ps_[8][4];
public:
    void capture(const DWORD (&rs)[256], const DWORD (&tss)[8][32],
                 const float (&vs)[96][4], const float (&ps)[8][4]) {
        std::memcpy(render_,rs+7,sizeof render_);
        for (unsigned s=0; s<8; ++s)
            std::memcpy(stage_[s],tss[s]+1,sizeof stage_[s]);
        std::memcpy(vs_,vs,sizeof vs_);
        std::memcpy(ps_,ps,sizeof ps_);
    }
    template<class R,class T> void apply_states(R set_render,T set_stage) const {
        for (DWORD k=7;k<174;++k) set_render(k,render_[k-7]);
        for (DWORD s=0;s<8;++s)
            for (DWORD k=1;k<=28;++k) set_stage(s,k,stage_[s][k-1]);
    }
    template<class V,class P> void apply_constants(V set_vs,P set_ps) const {
        for (DWORD i=0;i<96;++i) set_vs(i,vs_[i]);
        for (DWORD i=0;i<8;++i) set_ps(i,ps_[i]);
    }
    template<class R,class T,class V,class P> void apply(R r,T t,V v,P p) const {
        apply_states(r,t);
        apply_constants(v,p);
    }
};
// If upstream extends either partial list outside the dense range,
// use the map path until this specialisation is reviewed.
template<class Keys> constexpr bool full_state_covers(const Keys &keys) {
    for (auto k : keys) if (k<7 || k>=174) return false;
    return true;
}
}
