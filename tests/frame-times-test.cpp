#include "frame_times.hpp"
#include "ui_surface.hpp"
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
    xi12::native::UiSurface ui;
    if(ui.matches(0)) return 45;
    ui.world_copy(1); ui.quad(1); ui.backbuffer_draw(2); ui.finish_picture();
    if(ui.confirmed) return 46;
    ui.world_copy(1); ui.backbuffer_draw(1); ui.quad(1); ui.finish_picture();
    if(ui.confirmed) return 47;
    ui.world_copy(1); ui.quad(1); ui.backbuffer_draw(1); ui.finish_picture();
    if(!ui.matches(1) || ui.matches(2)) return 48;
    ui.other_use(2);
    if(!ui.matches(1)) return 49;
    ui.other_use(1);
    if(ui.confirmed) return 50;
    ui.world_copy(1); ui.quad(1); ui.other_use(1); ui.backbuffer_draw(1); ui.finish_picture();
    if(ui.confirmed) return 51;
    ui.world_copy(1); ui.world_copy(2); ui.quad(2); ui.backbuffer_draw(2); ui.finish_picture();
    if(ui.confirmed) return 52;
    ui.world_copy(2); ui.quad(2); ui.backbuffer_draw(2); ui.finish_picture();
    if(!ui.matches(2)) return 53;
    ui.finish_picture();
    if(ui.confirmed) return 54;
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
    DeleteFileW(csv.c_str());RemoveDirectoryW(dir);
    puts("Frame recorder: CSV, wrap/order, live clocks, the light, the sun and moon's clock, our CPU scopes and hand-off columns passed");
}
