#include "frame_times.hpp"
#include "background_trace.hpp"
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <map>
#include <sstream>
#include <memory>
#include <vector>
static std::vector<std::string> split(const std::string &line) {
    std::vector<std::string> out;std::string field;std::stringstream s(line);
    while(std::getline(s,field,',')) out.push_back(field);
    if(!line.empty() && line.back()==',') out.push_back("");
    return out;
}
int main() {
    wchar_t temp[MAX_PATH],dir[MAX_PATH];GetTempPathW(MAX_PATH,temp);GetTempFileNameW(temp,L"xi12",0,dir);
    DeleteFileW(dir);CreateDirectoryW(dir,nullptr);
    auto ring=std::make_unique<xi12::native::FrameTimes>(dir);
    for(uint64_t n=0;n<ring->capacity+7;++n) ring->append({n,100,10,8,10000});
    if(!ring->dump()) return 1;
    const std::wstring csv=std::wstring(dir)+L"\\frame-times.csv";
    const std::string header="frame,qpc,qpc_frequency,interval_ms,frame_wall_ms,thread_cpu_ms,readback_waits,readback_wait_ms,gpu_shadow_ms,gpu_owned_color_ms,gpu_motion_ms,gpu_handoff_ms,"
        "light_x,light_y,light_z,light_r,light_g,light_b,ambient,light_samples,clock_in,clock_used,smooth,arc_calls,arc_smoothed,arc_passed,"
        "cpu_snapshot_ms,cpu_registry_ms,cpu_scenery_ms,cpu_present_ms,cpu_uploads_ms,cpu_wait_ms,cpu_throttle_ms,submits,"
        "gpu_frame_ms,gpu_precut_ms,gpu_cut_ms,gpu_wait_ms,gpu_post_ms,handoff_n,gpu_eye_scenery_ms,gpu_window_ms";
    std::ifstream f(csv);std::string line;std::getline(f,line);
    if(line!=header) return 2;
    const auto names=split(header);
    size_t count=0;uint64_t first=0,last=0;
    while(std::getline(f,line)) {
        const auto id=std::stoull(line);if(!count) first=id;last=id;++count;
        // A frame with no light and no arc call: its light and clock columns are empty, and the smoothing unavailable.
        const auto fields=split(line);
        // Nor our CPU scopes, GPU spans or a hand-off: those are empty too.
        if(fields.size()!=names.size() || !fields[12].empty() || fields[19]!="0" || !fields[20].empty() || fields[22]!="-1" || fields[23]!="0" ||
           !fields[26].empty() || fields[33]!="0" || !fields[34].empty() || !fields[39].empty()) return 5;
    }
    f.close();
    if(count!=ring->capacity || first!=7 || last!=ring->capacity+6) return 3;
    ring->start(5,100);ring->submitted(100000,7,350,10);ring->start(7,350);Sleep(2);
    // one row with this frame's light (two samples: the first is kept) and its arc calls.
    const float direction[3]{-0.828216057f,0.560409129f,1.0e-7f},diffuse[3]{1.13500011f,0.98f,0.75f},other[3]{0,1,0};
    ring->light(direction,diffuse,0xFF5A5A64u);ring->light(other,other,0);
    ring->clock({5182740,5183998,1,3,3,0});
    ring->handoff(42);   // this frame's hand-off, three submissions, then our CPU scopes after its Present
    ring->submitted(100001,7,350,13);
    ring->ours(100001,{1.5f,0.25f,2,3,0.5f,4,6,true});
    if(!ring->dump()) return 4;
    std::ifstream g(csv);std::getline(g,line);std::string row;
    while(std::getline(g,line)) row=line;   // the last row: frame 100001
    g.close();
    const auto fields=split(row);
    if(fields.size()!=names.size()) return 6;
    std::map<std::string,std::string> v;for(size_t i=0;i<names.size();++i) v[names[i]]=fields[i];
    if(v["frame"]!="100001" || v["light_samples"]!="2" || v["ambient"]!=std::to_string(0xFF5A5A64u)) return 7;
    // %.9g: every float reads back to the same bits.
    const char *axes[6]={"light_x","light_y","light_z","light_r","light_g","light_b"};
    const float *want[6]={&direction[0],&direction[1],&direction[2],&diffuse[0],&diffuse[1],&diffuse[2]};
    for(unsigned i=0;i<6;++i) { const float back=std::strtof(v[axes[i]].c_str(),nullptr); if(std::memcmp(&back,want[i],sizeof back)) return 8; }
    if(v["clock_in"]!="5182740" || v["clock_used"]!="5183998" || v["smooth"]!="1" || v["arc_calls"]!="3" || v["arc_smoothed"]!="3" ||
       v["arc_passed"]!="0") return 9;
    if(v["handoff_n"]!="42" || v["submits"]!="3" || v["cpu_snapshot_ms"]!="1.5000" || v["cpu_registry_ms"]!="0.2500" ||
       v["cpu_uploads_ms"]!="0.5000" || v["cpu_wait_ms"]!="4.0000" || v["cpu_throttle_ms"]!="6.0000" || !v["gpu_frame_ms"].empty() ||
       !v["gpu_window_ms"].empty()) return 10;
    // The per-process background recorder must not change the stock format,
    // include another player's sample, or label a row from another frame.
    ring.reset();
    const auto pid=GetCurrentProcessId();
    const auto folder=xi12::native::create_background_trace(dir);
    if(folder.empty() || !xi12::native::create_background_trace(dir).empty() ||
       !xi12::native::create_background_trace(L"").empty()) return 14;
    auto pilot=std::make_unique<xi12::native::FrameTimes>(folder,pid);
    pilot->append({1,10,1,1,0});
    pilot->mark_trial(1,{2,1,1,1,1,0,13,100,98,2,0,0});
    pilot->append({2,11,1,1,0});
    pilot->mark_trial(1,{3}); // stale frame
    const auto stem=folder+L"\\frame-times-bg-"+std::to_wstring(pid);
    const auto flag=stem+L".flag",pilot_csv=stem+L".csv";
    HANDLE trigger=CreateFileW(flag.c_str(),GENERIC_WRITE,0,nullptr,CREATE_NEW,FILE_ATTRIBUTE_NORMAL,nullptr);
    if(trigger==INVALID_HANDLE_VALUE) return 15;
    CloseHandle(trigger);
    pilot->poll(29);
    if(GetFileAttributesW(flag.c_str())==INVALID_FILE_ATTRIBUTES || GetFileAttributesW(pilot_csv.c_str())!=INVALID_FILE_ATTRIBUTES) return 16;
    pilot->poll(30);
    if(GetFileAttributesW(flag.c_str())!=INVALID_FILE_ATTRIBUTES || GetFileAttributesW(pilot_csv.c_str())==INVALID_FILE_ATTRIBUTES) return 11;
    std::ifstream pf(pilot_csv); std::string columns,data,extra_row;
    if(!std::getline(pf,columns) || !std::getline(pf,data) || std::getline(pf,extra_row)) return 12;
    const auto trial_names=split(columns), trial_data=split(data);
    if(trial_names.size()!=names.size()+32 || trial_data.size()!=trial_names.size() ||
       trial_names[names.size()]!="bg_mode" || trial_data[names.size()]!="2" ||
       trial_data[names.size()+8]!="98" || trial_data[names.size()+9]!="2" ||
       trial_names[names.size()+12]!="bg_early" || trial_names[names.size()+13]!="bg_model" ||
       trial_names[names.size()+14]!="bg_ui" || trial_names[names.size()+15]!="bg_query" ||
       trial_names[names.size()+16]!="bg_reused" || trial_names[names.size()+17]!="bg_native" ||
       trial_names[names.size()+18]!="bg_clears" || trial_names[names.size()+19]!="bg_scenes" ||
       trial_names[names.size()+20]!="bg_enabled" || trial_names[names.size()+21]!="bg_entered" ||
       trial_names[names.size()+22]!="bg_checks" || trial_names[names.size()+23]!="bg_begins" ||
       trial_names[names.size()+24]!="bg_before_device" || trial_names[names.size()+25]!="bg_alternate" ||
       trial_names[names.size()+26]!="bg_first_open" || trial_names[names.size()+27]!="bg_pending" ||
       trial_names[names.size()+28]!="bg_pre_submits" || trial_names[names.size()+29]!="bg_auto_depth" ||
       trial_names[names.size()+30]!="bg_window_copy" || trial_names[names.size()+31]!="bg_panel_skips") return 13;
    for (size_t k=names.size()+12;k<trial_names.size();++k) if(trial_data[k]!="0") return 18;
    pf.close();
    if(!DeleteFileW(pilot_csv.c_str()) || !RemoveDirectoryW(folder.c_str())) return 17;
    DeleteFileW(csv.c_str());RemoveDirectoryW(dir);
    puts("Frame recorder: CSV, wrap/order, live clocks, the light, the sun and moon's clock, our CPU scopes and hand-off columns passed");
}
