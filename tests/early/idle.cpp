// No PlayOnline or graphics cards required. Use Microsoft's software D3D12
// device and the same idle frame and timestamp implementations as XIris.
#include "frame_times.hpp"
#include "background_queue.hpp"
#include <dxgi1_6.h>
#include <vector>
#include <fstream>
#include <sstream>
#include <map>
using Microsoft::WRL::ComPtr;
using namespace xi12::native;
#define REQUIRE(x) do{ if(!(x)){std::printf("FAIL WARP line %d %s\n",__LINE__,#x); return 1;} }while(false)
struct TestQueue {
    std::unique_ptr<FrameTimes> frame_times;
    ComPtr<ID3D12Fence> fence_;
    ComPtr<ID3D12CommandQueue> queue;
    ComPtr<ID3D12CommandAllocator> allocator;
    ComPtr<ID3D12GraphicsCommandList> list;
    unsigned frame=1,stats_readback_waits=0,stats_readback_us=0,stats_submits=0;
    unsigned handoffs_=0,eye_commands=0,retired=0;
    bool open_=false,pre_open_=false,eye_open_=false,lost_=false;
    struct {bool enabled=false; bool timing(){return enabled;}} frame_cost;
    std::vector<int> pre_blocks_,signal_after_;
    void check_removed(HRESULT,const char*){lost_=true;}
    void retire(){++retired;}
    void frame_end(){frame_times->gpu_frame(++frame);}
    template<class T> void present_shown(T show){
        // Simulate one real transfer or visible submission, then wait only in this test.
        if(FAILED(allocator->Reset()) || FAILED(list->Reset(allocator.Get(),nullptr))) std::abort();
        frame_times->gpu_mark(list.Get(),FrameTimes::FrameBegin);
        frame_times->gpu_mark(list.Get(),FrameTimes::FrameEnd);
        frame_times->gpu_resolve(list.Get(),fence_->GetCompletedValue(),stats_submits+1);
        if(FAILED(list->Close())) std::abort();
        ID3D12CommandList *all[]={list.Get()};
        queue->ExecuteCommandLists(1,all);
        if(FAILED(queue->Signal(fence_.Get(),++stats_submits)) ||
           FAILED(fence_->SetEventOnCompletion(stats_submits,nullptr))) std::abort();
        show(stats_submits);
        frame_times->submitted(frame,0,0,stats_submits);
        frame_end();
    }
#include "background_present.inl"
};
#include "depth-check.inl"
int main(){
    ComPtr<IDXGIFactory4> factory;
    ComPtr<IDXGIAdapter> warp;
    ComPtr<ID3D12Device> dev;
    REQUIRE(SUCCEEDED(CreateDXGIFactory1(IID_PPV_ARGS(&factory))));
    REQUIRE(SUCCEEDED(factory->EnumWarpAdapter(IID_PPV_ARGS(&warp))));
    REQUIRE(SUCCEEDED(D3D12CreateDevice(warp.Get(),D3D_FEATURE_LEVEL_11_0,IID_PPV_ARGS(&dev))));
    TestQueue t;
    D3D12_COMMAND_QUEUE_DESC desc{};
    REQUIRE(SUCCEEDED(dev->CreateCommandQueue(&desc,IID_PPV_ARGS(&t.queue))));
    REQUIRE(SUCCEEDED(dev->CreateFence(0,D3D12_FENCE_FLAG_NONE,IID_PPV_ARGS(&t.fence_))));
    REQUIRE(SUCCEEDED(dev->CreateCommandAllocator(desc.Type,IID_PPV_ARGS(&t.allocator))));
    REQUIRE(SUCCEEDED(dev->CreateCommandList(0,desc.Type,t.allocator.Get(),nullptr,IID_PPV_ARGS(&t.list))));
    REQUIRE(SUCCEEDED(t.list->Close()));
    t.frame_times=std::make_unique<FrameTimes>(L".",301);
    auto &rec=*t.frame_times;
    rec.gpu_init(dev.Get(),t.queue.Get());
    REQUIRE(rec.gpu());
    rec.gpu_frame(1);
    rec.submitted(0);
    for(unsigned n=1;n<=90;++n) {
        rec.start();
        t.open_=n==9; // a real resource transfer in a hidden tick
        const bool full=(n-1)%30==0;
        if (full) t.present_shown([](uint64_t){});
        else REQUIRE(t.present_background()==unsigned(n==9));
        FrameTimes::Trial tag{};
        tag.mode=4; tag.active=1; tag.eligible=1; tag.early=tag.held=!full;
        tag.scenes=tag.enabled=1;
        tag.first_open=n==9 ? unsigned(BackgroundOpen::TextureUpload) : 0;
        tag.pending=unsigned(n==9); tag.pre_submits=0;
        tag.auto_depth=unsigned(!full); tag.window_copy=unsigned(n==8); tag.panel_skips=unsigned(n==10);
        rec.mark_trial(n,tag);
    }
    REQUIRE(t.stats_submits==4 && t.frame==91 && t.retired==86 && !t.lost_);
    REQUIRE(rec.dump());
    std::ifstream in("frame-times-bg-301.csv");
    std::string s,col; std::map<std::string,size_t> index;
    REQUIRE(std::getline(in,s));
    std::istringstream header(s);
    size_t k=0;
    while(std::getline(header,col,',')) index[col]=k++;
    REQUIRE(index.count("bg_early") && index.count("bg_enabled") && index.count("submits") && index.count("gpu_frame_ms"));
    for (auto name:{"bg_first_open","bg_pending","bg_pre_submits","bg_auto_depth","bg_window_copy","bg_panel_skips"})
        REQUIRE(index.count(name)==1);
    unsigned rows=0;
    while (std::getline(in,s)){
        std::istringstream line(s); std::vector<std::string> values;
        while(std::getline(line,col,',')) values.push_back(col);
        REQUIRE(values.size()==index.size());
        ++rows;
        bool submitted=rows==9 || (rows-1)%30==0;
        REQUIRE(values[index["submits"]]==(submitted?"1":"0"));
        REQUIRE(values[index["gpu_frame_ms"]].empty()!=submitted);
        REQUIRE(values[index["bg_early"]]==((rows-1)%30?"1":"0"));
        REQUIRE(values[index["bg_enabled"]]=="1");
        REQUIRE(values[index["bg_first_open"]]==(rows==9?"9":"0"));
        REQUIRE(values[index["bg_pending"]]==(rows==9?"1":"0"));
        REQUIRE(values[index["bg_pre_submits"]]=="0");
        REQUIRE(values[index["bg_auto_depth"]]==((rows-1)%30?"1":"0"));
        REQUIRE(values[index["bg_window_copy"]]==(rows==8?"1":"0"));
        REQUIRE(values[index["bg_panel_skips"]]==(rows==10?"1":"0"));
    }
    REQUIRE(rows==90);
    t.pre_open_=true; REQUIRE(t.present_background()==2u); t.pre_open_=false;
    t.eye_open_=true; REQUIRE(t.present_background()==4u); t.eye_open_=false;
    t.signal_after_.push_back(1); REQUIRE(t.present_background()==16u); t.signal_after_.clear();
    t.pre_blocks_.push_back(1); REQUIRE(t.present_background()==8u); t.pre_blocks_.clear();
    t.eye_commands=1; REQUIRE(t.present_background()==64u); t.eye_commands=0;
    t.handoffs_=1; REQUIRE(t.present_background()==32u); t.handoffs_=0;
    t.frame_cost.enabled=true; REQUIRE(t.present_background()==128u); t.frame_cost.enabled=false;
    REQUIRE(t.stats_submits==11 && t.frame==98 && t.retired==86);
    t.pre_blocks_.push_back(1); t.open_=true; t.pre_open_=true;
    REQUIRE(t.present_background()==11u);
    t.pre_blocks_.clear(); t.open_=false; t.pre_open_=false;
    // Second run with no GPU timestamps, as in the 03.2 private pilot.
    t.frame_times=std::make_unique<FrameTimes>(L".",302);
    auto &plain=*t.frame_times;
    REQUIRE(!plain.gpu());
    plain.gpu_frame(t.frame);
    plain.submitted(t.frame-1,0,0,t.stats_submits);
    const auto submits=t.stats_submits, retired=t.retired;
    BackgroundClearProof clear{};
    const BackgroundWindowClear request{3,0,0,1.f,0,0,1720,720};
    for (unsigned n=0;n<1800;++n) {
        const auto f=t.frame;
        plain.start();
        if (n%30==0) {
            clear.invalidate();
            t.present_shown([](uint64_t){});
        } else {
            // Paired repeated depth clear: one real clear per burst.
            const bool first=!clear.reuse(request,t.stats_submits,true);
            REQUIRE(first==(n%30==1));
            t.open_=first;
            REQUIRE(t.present_background()==unsigned(first));
            if(first) clear.record(request,t.stats_submits);
            t.open_=false;
        }
        FrameTimes::Trial tag{};
        tag.mode=4;
        tag.active=tag.eligible=tag.entered=1;
        tag.held=tag.early=unsigned(n%30!=0);
        tag.auto_depth=unsigned(n%30>1);
        tag.first_open=unsigned(n%30==1 ? BackgroundOpen::WindowClear : BackgroundOpen::None);
        tag.pending=unsigned(n%30==1);
        plain.mark_trial(f,tag);
        REQUIRE(t.frame==f+1);
    }
    REQUIRE(t.stats_submits-submits==120 && t.retired-retired==1680);
    REQUIRE(plain.dump());
    std::ifstream plain_in("frame-times-bg-302.csv");
    REQUIRE(std::getline(plain_in,s));
    rows=0;
    while(std::getline(plain_in,s)){
        std::istringstream line(s); std::vector<std::string> values;
        while(std::getline(line,col,',')) values.push_back(col);
        REQUIRE(values.size()==index.size() && values[index["gpu_frame_ms"]].empty());
        REQUIRE(values[index["submits"]]==(rows%30<2?"1":"0"));
        REQUIRE(values[index["bg_pending"]]==(rows%30==1?"1":"0"));
        REQUIRE(values[index["bg_auto_depth"]]==(rows%30>1?"1":"0"));
        ++rows;
    }
    REQUIRE(rows==1800);
    REQUIRE(check_depth(dev.Get(),t,false)==0);
    REQUIRE(check_depth(dev.Get(),t,true)==0);
    std::puts("PASS WARP: 90 timestamped cycles and CSV diagnostics. 1800 synthetic cycles without timestamps: 60 visible, 60 initial depth writes, 1680 empty. Pending guards preserved.");
}
