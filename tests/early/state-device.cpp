// Exercise the actual Device state-block code with no D3D device, renderer,
// game or process hooks. Compare every setter, in order, including resources.
#include "d3d8types.hpp"
#include "background_detail.hpp"
#include "background_state.hpp"
#include "background_replay.hpp"
#include <array>
#include <cstdio>
#include <cstdlib>
#include <map>
#include <memory>
#include <vector>

namespace {
using namespace xi12::native;
#define CHECK(x) do { if (!(x)) { std::fprintf(stderr,"FAIL line %d: %s\n",__LINE__,#x); std::exit(1); } } while (0)

// Each resource has one external reference for the lifetime of the test.
struct Resource {
    DWORD id;
    unsigned refs=1;
    void AddRef() { ++refs; }
    void Release() { CHECK(refs>1); --refs; }
};
struct IDirect3DBaseTexture8 : Resource {};
struct IDirect3DVertexBuffer8 : Resource {};
struct IDirect3DIndexBuffer8 : Resource {};
#include "state-block.inl"

using Trace=std::vector<std::vector<unsigned char>>;
struct Cycle { bool skip=false; };
struct Device {
    BackgroundDetail pilot_detail_{};
    struct { Cycle frame; } early_;
    Cycle *early_cycle=nullptr;
    DWORD rs_[256]{},tss_[8][32]{},vs_=0,ps_=0;
    float vsc_[96][4]{},psc_[8][4]{};
    D3DMATRIX xf_[14]{};
    D3DMATERIAL8 material_{};
    D3DVIEWPORT8 vp_{};
    struct Light { D3DLIGHT8 light; BOOL enabled; bool defined; };
    std::array<Light,3> lights_{};
    IDirect3DBaseTexture8 *tex_[8]{};
    struct { IDirect3DVertexBuffer8 *vb; UINT stride; } streams_[16]{};
    IDirect3DIndexBuffer8 *ib_=nullptr;
    UINT base_vertex_=0;
    DWORD next_block_=0;
    StateBlock *recording_=nullptr;
    std::map<DWORD,StateBlock *> blocks_;
    IDirect3DBaseTexture8 texture[2]{{{1}},{{2}}};
    IDirect3DVertexBuffer8 vertex[2]{{{3}},{{4}}};
    IDirect3DIndexBuffer8 index[2]{{{5}},{{6}}};
    Trace calls;

    void seed(unsigned which) {
        DWORD n=10000*(which+1);
        for (auto &v:rs_) v=++n;
        for (auto &row:tss_) for (auto &v:row) v=++n;
        for (auto &row:vsc_) for (auto &v:row) v=float(++n);
        for (auto &row:psc_) for (auto &v:row) v=float(++n);
        for (auto &m:xf_) m._11=float(++n);
        material_.Power=float(++n);
        vp_.Width=++n;
        for (unsigned i=0;i<lights_.size();++i) {
            lights_[i].defined=i!=1;
            lights_[i].light.Range=float(++n);
            lights_[i].enabled=(which+i/2)%2;
        }
        vs_=++n; ps_=++n;
        tex_[0]=tex_[7]=&texture[which];
        streams_[15]={&vertex[which],++n};
        ib_=&index[which]; base_vertex_=++n;
    }
    void refs(unsigned which,unsigned copies) const {
        CHECK(texture[which].refs==1+2*copies);
        CHECK(vertex[which].refs==1+copies && index[which].refs==1+copies);
    }
    void phase(int bin) {
        early_cycle=&early_.frame;
        early_.frame.skip=bin>=0;
        detail_active=bin>=0 ? &pilot_detail_.sample : nullptr;
        if (detail_active) detail_active->bin=unsigned(bin);
    }
    void flush_ui() {}
    template<class T> void emit(unsigned char op,DWORD key,const T &v) {
        calls.emplace_back(1+sizeof key+sizeof v);
        auto *p=calls.back().data();
        *p=op;
        std::memcpy(p+1,&key,sizeof key);
        std::memcpy(p+1+sizeof key,&v,sizeof v);
    }
    void SetRenderState(D3DRENDERSTATETYPE k,DWORD v) {
        if (recording_) recording_->rs[k]=v;
        else emit('R',k,v);
    }
    void SetTextureStageState(DWORD s,D3DTEXTURESTAGESTATETYPE k,DWORD v) { emit('T',(s<<8)|k,v); }
    void SetTransform(D3DTRANSFORMSTATETYPE k,const D3DMATRIX *v) { emit('X',k,*v); }
    void SetMaterial(const D3DMATERIAL8 *v) {
        if (recording_) { recording_->material=*v; recording_->has_material=true; }
        else emit('M',0,*v);
    }
    void SetLight(DWORD k,const D3DLIGHT8 *v) { emit('L',k,*v); }
    void LightEnable(DWORD k,BOOL v) { emit('E',k,v); }
    void SetViewport(const D3DVIEWPORT8 *v) { emit('V',0,*v); }
    void SetTexture(DWORD k,Resource *v) { emit('t',k,v?v->id:0); }
    void SetVertexShader(DWORD v) { emit('v',0,v); }
    void SetPixelShader(DWORD v) { emit('p',0,v); }
    void constant(unsigned char op,DWORD k,const void *p,DWORD count) {
        CHECK(count==1);
        std::array<DWORD,4> bits;
        std::memcpy(bits.data(),p,sizeof bits);
        emit(op,k,bits);
    }
    void SetVertexShaderConstant(DWORD k,const void *p,DWORD count) { constant('C',k,p,count); }
    void SetPixelShaderConstant(DWORD k,const void *p,DWORD count) { constant('c',k,p,count); }
    void SetStreamSource(UINT k,Resource *v,UINT stride) { emit('S',k,std::array<DWORD,2>{v?v->id:0,stride}); }
    void SetIndices(Resource *v,UINT base) { emit('I',base,v?v->id:0); }
#include "state-methods.inl"

    Trace apply(DWORD token) {
        calls.clear();
        CHECK(ApplyStateBlock(token)==D3D_OK);
        return calls;
    }
};

std::array<Trace,2> exercise(D3DSTATEBLOCKTYPE type,int bin) {
    Device d;
    d.phase(bin);
    d.seed(0);
    DWORD token=0;
    CHECK(d.CreateStateBlock(type,&token)==D3D_OK && token!=0);
    const bool all=type==D3DSBT_ALL, dense=all && bin==5;
    const auto &block=*d.blocks_.at(token);
    CHECK(bool(block.full)==dense);
    const auto &s=d.pilot_detail_.sample;
    CHECK(s.created==unsigned(bin>=0) && s.all==unsigned(all && bin>=0) && s.dense==unsigned(dense));
    d.refs(0,all);
    d.seed(1);
    // A token must keep its representation across both a bin and phase change.
    d.phase(bin<0 ? -1 : bin==5 ? 4 : 5);
    const auto initial=d.apply(token);
    CHECK(!initial.empty() && s.applied==unsigned(bin>=0) && s.dense_applied==unsigned(dense));
    if (all) CHECK(initial.size()==542);
    CHECK(d.CaptureStateBlock(token)==D3D_OK && s.captured==unsigned(bin>=0));
    d.refs(0,0); d.refs(1,all);
    d.seed(0);
    d.phase(-1);
    const auto captured=d.apply(token);
    CHECK(initial!=captured && d.apply(token)==captured && s.applied==unsigned(bin>=0));
    CHECK(d.CaptureStateBlock(token)==D3D_OK && d.apply(token)==initial);
    d.refs(0,all); d.refs(1,0);
    CHECK(d.DeleteStateBlock(token)==D3D_OK && d.blocks_.empty());
    CHECK(d.ApplyStateBlock(token)==D3DERR_INVALIDCALL);
    CHECK(d.CaptureStateBlock(token)==D3DERR_INVALIDCALL);
    CHECK(d.DeleteStateBlock(token)==D3DERR_INVALIDCALL);
    d.refs(0,0); d.refs(1,0);
    return {initial,captured};
}

// In Rabao, the held cycles applied tokens made before the trial. All five
// tokens coexist. The last one has material but none of the four cached maps.
void preloaded() {
    Device d;
    d.phase(-1);
    d.seed(0);
    std::array<DWORD,5> tokens{};
    CHECK(d.CreateStateBlock(D3DSBT_ALL,&tokens[0])==D3D_OK);
    CHECK(d.CreateStateBlock(D3DSBT_PIXELSTATE,&tokens[1])==D3D_OK);
    CHECK(d.CreateStateBlock(D3DSBT_VERTEXSTATE,&tokens[2])==D3D_OK);
    for (unsigned i:{3u,4u}) {
        CHECK(d.BeginStateBlock()==D3D_OK);
        d.SetMaterial(&d.material_);
        if (i==3) {
            d.SetRenderState(D3DRS_BLENDOP,17);
            d.SetRenderState(D3DRS_ZENABLE,42);
        }
        CHECK(d.EndStateBlock(&tokens[i])==D3D_OK);
    }
    const auto &s=d.pilot_detail_.sample;
    std::array<Trace,5> old;
    for (unsigned seed:{0u,1u}) {
        // Change the device after creation/capture so replay must read the token.
        d.seed(1-seed);
        d.refs(seed,1); d.refs(1-seed,0);
        for (unsigned i=0;i<tokens.size();++i) {
            const DWORD token=tokens[i];
            auto &b=*d.blocks_.at(token);
            CHECK(!b.full && !b.replay);
            d.phase(-1);
            const auto expected=d.apply(token);
            CHECK(!expected.empty() && (!seed || old[i]!=expected));
            if (i==3 || i==4) CHECK(expected.size()==(i==3 ? 3u : 1u));
            old[i]=expected;
            d.phase(4);
            CHECK(d.apply(token)==expected && !b.replay);
            d.phase(5);
            CHECK(d.apply(token)==expected);
            CHECK(bool(b.replay)==(i!=4) && b.replay_empty==(i==4));
            const auto *cached=b.replay.get();
            CHECK(d.apply(token)==expected && b.replay.get()==cached);
            if (i!=4) {
                // Test-only sentinel: distinguish the map path from a cached
                // replay, even when both normally give identical output.
                CHECK(!b.rs.empty());
                auto &word=b.rs.begin()->second;
                word^=1u;
                CHECK(d.apply(token)==expected && b.replay.get()==cached);
                d.phase(4);
                const auto changed=d.apply(token);
                CHECK(changed!=expected);
                d.phase(-1);
                CHECK(d.apply(token)==changed);
                word^=1u;
            }
            d.phase(-1);
            CHECK(d.apply(token)==expected);
            d.refs(seed,1); d.refs(1-seed,0);
        }
        if (!seed) {
            d.phase(4);
            for (auto token:tokens) {
                CHECK(d.CaptureStateBlock(token)==D3D_OK);
                CHECK(!d.blocks_.at(token)->replay);
            }
        }
    }
    CHECK(!s.created && !s.recorded && !s.dense && !s.dense_applied && s.captured==tokens.size());
    for (auto token:tokens) CHECK(d.DeleteStateBlock(token)==D3D_OK);
    CHECK(d.blocks_.empty());
    d.refs(0,0); d.refs(1,0);
    d.phase(-1);
}

void bounded() {
    Device d;
    d.seed(0);
    d.phase(-1);
    DWORD token=0,other=0;
    CHECK(d.CreateStateBlock(D3DSBT_PIXELSTATE,&token)==D3D_OK);
    CHECK(d.CreateStateBlock(D3DSBT_PIXELSTATE,&other)==D3D_OK);
    const auto expected=d.apply(token);
    d.phase(0);
    d.pilot_detail_.replay_allocations=255;
    CHECK(d.apply(token)==expected && d.blocks_.at(token)->replay);
    CHECK(d.apply(other)==expected && !d.blocks_.at(other)->replay);
    CHECK(d.apply(token)==expected && d.pilot_detail_.replay_allocations==256);
    CHECK(detail_active->replayed==2 && detail_active->builds==1 && detail_active->missed==1);
    CHECK(d.CaptureStateBlock(token)==D3D_OK && !d.blocks_.at(token)->replay);
    CHECK(d.apply(token)==expected && !d.blocks_.at(token)->replay);
    CHECK(d.DeleteStateBlock(other)==D3D_OK && d.DeleteStateBlock(token)==D3D_OK);
    d.phase(-1);
}

void recorded() {
    Device d;
    d.seed(0);
    d.phase(5);
    DWORD full=0,token=0;
    CHECK(d.CreateStateBlock(D3DSBT_ALL,&full)==D3D_OK);
    CHECK(d.BeginStateBlock()==D3D_OK && d.BeginStateBlock()==D3DERR_INVALIDCALL);
    CHECK(d.ApplyStateBlock(full)==D3DERR_INVALIDCALL && d.CaptureStateBlock(full)==D3DERR_INVALIDCALL);
    CHECK(d.CreateStateBlock(D3DSBT_ALL,&token)==D3DERR_INVALIDCALL);
    d.SetRenderState(D3DRS_ZENABLE,42);
    CHECK(d.EndStateBlock(nullptr)==D3DERR_INVALIDCALL && d.EndStateBlock(&token)==D3D_OK);
    CHECK(token!=full && !d.blocks_.at(token)->full && d.blocks_.at(full)->full);
    CHECK(d.apply(token).size()==1 && detail_active->recorded==1 && !detail_active->dense_applied);
    CHECK(d.apply(full).size()==542 && !d.blocks_.at(full)->replay && detail_active->dense_applied==1);
    CHECK(d.DeleteStateBlock(token)==D3D_OK && d.DeleteStateBlock(full)==D3D_OK);
    d.refs(0,0);
    d.phase(-1);
}
} // namespace

int main() {
    for (auto type:{D3DSBT_ALL,D3DSBT_VERTEXSTATE,D3DSBT_PIXELSTATE}) {
        const auto reference=exercise(type,-1);
        CHECK(exercise(type,4)==reference);
        CHECK(exercise(type,5)==reference);
    }
    preloaded();
    bounded();
    recorded();
    std::puts("PASS Device state blocks: creation, preloaded replay, recapture, bin changes, resource references and recording.");
}
