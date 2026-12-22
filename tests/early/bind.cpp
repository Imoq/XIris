// Exact internal binding methods, exercised with counted references.
#include <cstdio>
using UINT = unsigned;
struct VertexBuffer8 {
    int refs = 1, adds = 0, drops = 0;
    void AddRef() { ++refs; ++adds; }
    void Release() { --refs; ++drops; }
};
struct IndexBuffer8 : VertexBuffer8 {};
struct TestDevice {
    struct Frame { bool skip = false, reuse_actor_work = false; unsigned saved_binds = 0; };
    struct { Frame frame; } early_;
    Frame *early_cycle = nullptr;
    enum { DIRTY_STREAMS=1, DIRTY_INDICES=2 };
    unsigned dirty_ = 0, flushed = 0, base_vertex_ = 0;
    struct Stream { VertexBuffer8 *vb=nullptr; UINT stride=0; } streams_[2]{};
    IndexBuffer8 *ib_ = nullptr;
    void flush_ui() { ++flushed; }
#include "background_bind.inl"
};
#define CHECK(x) do { if (!(x)) { std::printf("FAIL line %d %s\n",__LINE__,#x); return 1; } ++checks; } while (false)
int main() {
    int checks=0;
    for (unsigned mode=0;mode<8;++mode) {
        TestDevice d;
        TestDevice::Frame foreign{};
        auto &f=d.early_.frame;
        d.early_cycle=(mode&1) ? &f : &foreign;
        f.skip=(mode&2)!=0;
        f.reuse_actor_work=(mode&4)!=0;
        VertexBuffer8 a,b;
        IndexBuffer8 x,y;
        d.apply_stream_binding(1,&a,24);
        d.apply_index_binding(&x,2);
        CHECK(d.dirty_==3 && d.flushed==1 && a.refs==2 && x.refs==2);
        for (int i=0;i<29;++i) {
            d.dirty_=0;
            d.apply_stream_binding(1,&a,24);
            CHECK(d.dirty_==1);
            d.apply_index_binding(&x,2);
            CHECK(d.dirty_==3 && d.flushed==1 && a.refs==2 && x.refs==2);
        }
        const int repeats=mode==7 ? 0 : 29;
        CHECK(a.adds==1+repeats && a.drops==repeats && x.adds==1+repeats && x.drops==repeats);
        d.apply_stream_binding(1,&a,28);
        d.apply_index_binding(&x,5);
        CHECK(d.flushed==2 && d.streams_[1].stride==28 && d.base_vertex_==5);
        CHECK(a.adds==2+repeats && x.adds==2+repeats);
        d.apply_stream_binding(1,&b,28);
        d.apply_index_binding(&y,5);
        CHECK(d.flushed==3 && a.refs==1 && x.refs==1 && b.refs==2 && y.refs==2);
        for (int i=0;i<2;++i) {
            d.dirty_=0;
            d.apply_stream_binding(1,nullptr,0);
            d.apply_index_binding(nullptr,0);
            CHECK(d.flushed==4 && d.dirty_==3 && b.refs==1 && y.refs==1);
            CHECK(!d.streams_[1].vb && !d.ib_ && !d.base_vertex_ && !d.streams_[1].stride);
        }
        CHECK(f.saved_binds==(mode==7 ? 58u : 0u));
    }
    std::printf("PASS %d binding checks with counted buffers. Identical, changed, cleared, normal and retained cycles.\n",checks);
}
