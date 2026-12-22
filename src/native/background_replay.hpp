#pragma once
#include <windows.h>
#include <cstdint>
#include <array>
#include <cstring>
#include <map>
#include <vector>

namespace xi12::native {
// A sparse read-only copy of scalar state. The maps remain authoritative.
// Never store resource pointers or invoke the setters in a different order.
// One lazy allocation per nonempty group, independent of the replay count.
class BackgroundReplay {
    struct Word { DWORD key,value; };
    struct Constant { DWORD key; float value[4]; };
    std::vector<Word> render_,stage_;
    std::vector<Constant> vs_,ps_;
    using Constants=std::map<DWORD,std::array<float,4>>;
    static void copy_constants(const Constants &src,std::vector<Constant> &out) {
        out.resize(src.size());
        size_t i=0;
        for (const auto &p:src) {
            out[i].key=p.first;
            std::memcpy(out[i++].value,p.second.data(),4*sizeof(float));
        }
    }
public:
    BackgroundReplay(const std::map<DWORD,DWORD> &rs,const std::map<uint32_t,DWORD> &tss,
                     const Constants &vs,const Constants &ps) {
        render_.reserve(rs.size());
        for (const auto &p:rs) render_.push_back({p.first,p.second});
        stage_.reserve(tss.size());
        for (const auto &p:tss) stage_.push_back({p.first,p.second});
        copy_constants(vs,vs_); copy_constants(ps,ps_);
    }
    unsigned size() const { return unsigned(render_.size()+stage_.size()+vs_.size()+ps_.size()); }
    template<class R,class T> void apply_states(R set_render,T set_stage) const {
        for (const auto &p:render_) set_render(p.key,p.value);
        for (const auto &p:stage_) set_stage(p.key>>8,p.key&255,p.value);
    }
    template<class V,class P> void apply_constants(V set_vs,P set_ps) const {
        for (const auto &p:vs_) set_vs(p.key,p.value);
        for (const auto &p:ps_) set_ps(p.key,p.value);
    }
};
}
