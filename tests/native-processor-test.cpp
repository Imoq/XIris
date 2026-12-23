// Isolated native ABI checks. Maps an unpacked client as DATA, never runs its entry point,
// imports, factory, game loop or network. Executes only the verified arithmetic routines.
#include "client_discovery.hpp"
#include "render_skip_hooks.hpp"
#include "native_owned_memory.hpp"
#include "game_smooth.hpp"
#include "game_time.hpp"
#include "game_waits.hpp"
#include "game-copy.hpp"
#include <Windows.h>
#include <DirectXMath.h>
#include <fstream>
#include <string>
#include <vector>
#include <cstdio>
#include <cmath>
#include <cstring>
namespace xi12 { void log(const char *, ...) {} }
using namespace xi12::native;
using namespace DirectX;
#define CHECK(x) do { if(!(x)){printf("FAIL %u: %s\n",__LINE__,#x);return 1;}++checks; } while(0)
using Transpose=void(__thiscall *)(uintptr_t,float *,const float *);
using Multiply=void(__thiscall *)(uintptr_t,float *,const float *,const float *);
uintptr_t fault_pc=0;
int transpose_filter(EXCEPTION_POINTERS *e) {
 fault_pc=uintptr_t(e->ExceptionRecord->ExceptionAddress);
 return e->ExceptionRecord->ExceptionCode==EXCEPTION_ACCESS_VIOLATION?EXCEPTION_EXECUTE_HANDLER:EXCEPTION_CONTINUE_SEARCH;
}
// A separate destructor-free SEH boundary: intentional negative controls never crash a game/process or show a dialog.
bool matrix_faults(uintptr_t fn,uintptr_t processor,float *out,const float *in,const float *other=nullptr) {
 fault_pc=0;
 __try {
  if(other)reinterpret_cast<Multiply>(fn)(processor,out,in,other);
  else reinterpret_cast<Transpose>(fn)(processor,out,in);
  return false;
 }
 __except(transpose_filter(GetExceptionInformation())) {return true;}
}
// The game's calls of its tick function, answered as game_time.cpp's tick_stub answers them.
__declspec(naked) void answer_tick() {
 __asm {
  push esi
  push dword ptr [esp+4]
  call smooth_tick
  add esp,8
  ret
 }
}
void __fastcall shove_over(uintptr_t) {}
// The game's own knockback slide (or its push for a set time) run to its end on a made-up body, `s` 60ths a frame.
struct Shoved { float place=0;unsigned frames=0,still=0;float most=0; };
template<class Frame> Shoved shoved(uintptr_t routine,bool timed,Frame frame) {
 alignas(16) static uint8_t body[0x800];static uintptr_t methods[0x100];memset(body,0,sizeof body);
 methods[0x164/4]=uintptr_t(&shove_over);
 const auto put=[&](size_t at,auto v){memcpy(body+at,&v,sizeof v);};
 put(0,uintptr_t(methods));
 if(timed) {put(0x101,uint8_t(1));put(0x118,20.f);put(0x120,.1f);}
 else {put(0x102,uint8_t(1));put(0x130,.1667f);put(0x140,.1f);put(0x144,35.f);put(0x148,35.f);}
 Shoved r;float place[4]{};
 while(body[timed?0x101:0x102] && r.frames<2000) {
  const float was=place[0];frame();
  reinterpret_cast<void(__thiscall *)(uintptr_t,float *)>(routine)(uintptr_t(body),place);
  const float moved=place[0]-was;++r.frames;r.still+=moved==0;r.most=moved>r.most?moved:r.most;
 }
 r.place=place[0];return r;
}
int main(int argc,char **argv) {
 unsigned checks=0;
 if(argc==2 && !strcmp(argv[1],"--render-skip")) {
  // Synthetic x86 functions with observable side effects. No game or D3D device required.
  auto *code=static_cast<uint8_t *>(VirtualAlloc(nullptr,4096,MEM_RESERVE|MEM_COMMIT,PAGE_EXECUTE_READWRITE));
  CHECK(code);
  ClientText t{uintptr_t(code),4096};
  auto *scene=code+64,*model=code+256;
  const uint8_t caller[]={0xff,0x74,0x24,4,0xe8,55,0,0,0,0xc2,4,0};
  memcpy(code,caller,sizeof caller);
  const uint8_t head[]={0xf6,0x41,4,4,0x74,0x19,0x8b,0x44,0x24,4,0xc6,5,0,0,0,0,1,0x89,1};
  memset(scene,0x90,31);
  memcpy(scene,head,sizeof head);
  auto flag=uintptr_t(code+128);
  memcpy(scene+12,&flag,4);
  scene[31]=0xc2;scene[32]=4;
  const uint8_t body[]={0x83,0xec,0x50,0x53,0x55,0x56,0x57,0x8b,0xd9,0x6a,0,0x89,0x1c,0x24,
   0x8b,0x44,0x24,0x78,0xc7,0,0,0,0,0,0x8b,0x4c,0x24,0x7c,0xc7,1,0,0,0,0,
   0x83,0xc4,4,0xb8,7,0,0,0,0x5f,0x5e,0x5d,0x5b,0x83,0xc4,0x50,0xc2,0x18,0};
  memcpy(model,body,sizeof body);
  CHECK(discover_scene_draw(t).call==uintptr_t(code+4));
  CHECK(discover_model_draw(t)==uintptr_t(model));
  code[4]=0x90;CHECK(!discover_scene_draw(t).call);code[4]=0xe8;
  code[16]=0xe8;code[17]=43;CHECK(!discover_scene_draw(t).call);code[16]=0x90;
  scene[32]=8;CHECK(!discover_scene_draw(t).call);scene[32]=4;
  memcpy(code+512,head,sizeof head);CHECK(!discover_scene_draw(t).call);code[512]=0;
  memcpy(code+512,body,sizeof body);CHECK(!discover_model_draw(t));memset(code+512,0,sizeof body);
  model[30]=1;CHECK(!discover_model_draw(t));model[30]=0;
  model[sizeof body-2]=4;CHECK(!discover_model_draw(t));model[sizeof body-2]=0x18;
  // Synthetic interleaved output-zeroing entry and distant epilogue as data only.
  // The return must fit completely in the scan window.
  std::vector<uint8_t> observed(8193,0x90);
  const uint8_t prologue[]={0x83,0xec,0x50,0x53,0x55,0x56,0x57,0x8b,0xd9,0x6a,0,0x89};
  const uint8_t stores[]={
   0x8b,0x44,0x24,0x78,0x8a,0x91,0x21,9,0,0,0x8b,0x4c,0x24,0x7c,
   0xc7,0,0,0,0,0,0x88,0x54,0x24,0x17,0xc7,1,0,0,0,0};
  const uint8_t tail[]={0x5f,0x5e,0x5d,0x5b,0x83,0xc4,0x50,0xc2,0x18,0};
  constexpr size_t restore=0x14c0-7;
  memcpy(observed.data(),prologue,sizeof prologue);
  memcpy(observed.data()+0x24,stores,sizeof stores);
  memcpy(observed.data()+restore,tail,sizeof tail);
  ClientText sample{uintptr_t(observed.data()),observed.size()};
  CHECK(discover_model_draw(sample)==sample.start);
  for(size_t offset : {0x27,0x28,0x31,0x33,0x34,0x38,0x3d,0x3e,0x14b9,0x14ba,0x14bb,0x14bc,0x14c1}) {
   observed[offset]^=1;
   CHECK(!discover_model_draw(sample));
   observed[offset]^=1;
  }
  observed[restore]=0x90;
  CHECK(!discover_model_draw(sample));
  memset(observed.data()+restore,0x90,sizeof tail);
  memcpy(observed.data()+8192-sizeof tail,tail,sizeof tail);
  CHECK(discover_model_draw(sample)==sample.start);
  memset(observed.data()+8192-sizeof tail,0x90,sizeof tail);
  memcpy(observed.data()+8193-sizeof tail,tail,sizeof tail);
  CHECK(!discover_model_draw(sample));
  // A different return size and a raw C2 18 00 elsewhere must never enable the hook.
  model[sizeof body-2]=4;
  model[512]=0xc2;model[513]=0x18;model[514]=0;
  CHECK(!discover_model_draw(t));
  model[512]=model[513]=0;
  memcpy(model,body,sizeof body);
  // The signature can occupy the last twelve bytes of the text section.
  CHECK(!discover_model_draw(ClientText{uintptr_t(model),12}));
  CHECK(!memcmp(model,body,sizeof body));
  FlushInstructionCache(GetCurrentProcess(),code,4096);
  auto *device=reinterpret_cast<Device *>(code);
  auto draw=reinterpret_cast<void (__fastcall *)(void *,void *,int)>(code);
  auto mesh=reinterpret_cast<int (__fastcall *)(void *,void *,unsigned,unsigned,unsigned,unsigned,unsigned *,unsigned *)>(model);
  unsigned object[]={99,4},v=1,i=2;
  install_render_skip(device,t,true,true);
  render_skip_tick(device,false,false);
  draw(object,nullptr,3);CHECK(object[0]==3 && !scene_was_skipped(device));
  render_skip_tick(device,false,true);
  draw(object,nullptr,3);CHECK(object[0]==0 && scene_was_skipped(device));
  CHECK(mesh(object,nullptr,0,0,0,0,&v,&i)==0 && !v && !i);
  render_skip_tick(device,true,true);
  draw(object,nullptr,5);CHECK(object[0]==5 && !scene_was_skipped(device));
  CHECK(mesh(object,nullptr,0,0,0,0,&v,&i)==7);
  remove_render_skip(device);
  CHECK(!memcmp(code,caller,sizeof caller) && !memcmp(model,body,sizeof body));
  install_render_skip(device,t,false,true);
  render_skip_tick(device,false,true);
  draw(object,nullptr,6);CHECK(object[0]==6 && mesh(object,nullptr,0,0,0,0,&v,&i)==0);
  remove_render_skip(device);
  // An unsupported model must not disable the independently verified scene path.
  model[30]=1;
  install_render_skip(device,t,true,true);
  render_skip_tick(device,false,true);
  draw(object,nullptr,9);CHECK(object[0]==0 && scene_was_skipped(device));
  CHECK(mesh(object,nullptr,0,0,0,0,&v,&i)==7);
  remove_render_skip(device);
  CHECK(!memcmp(code,caller,sizeof caller) && model[30]==1);
  VirtualFree(code,0,MEM_RELEASE);
  printf("render skip: %u checks passed\n",checks);
  return 0;
 }
 CHECK(argc==2 || argc==3);
 const bool force_bad=argc==3 && !strcmp(argv[2],"--misaligned-halo");CHECK(argc==2 || force_bad);
 std::ifstream f(argv[1],std::ios::binary);CHECK(bool(f));
 std::vector<char> raw((std::istreambuf_iterator<char>(f)),{});
 auto dos=reinterpret_cast<const IMAGE_DOS_HEADER *>(raw.data());
 auto nt=reinterpret_cast<const IMAGE_NT_HEADERS32 *>(raw.data()+dos->e_lfanew);
 auto mem=static_cast<uint8_t *>(VirtualAlloc(reinterpret_cast<void *>(nt->OptionalHeader.ImageBase),nt->OptionalHeader.SizeOfImage,MEM_RESERVE|MEM_COMMIT,PAGE_READWRITE));
 CHECK(mem && uintptr_t(mem)==nt->OptionalHeader.ImageBase);
 memcpy(mem,raw.data(),nt->OptionalHeader.SizeOfHeaders);
 auto sec=IMAGE_FIRST_SECTION(nt);
 for(unsigned i=0;i<nt->FileHeader.NumberOfSections;++i)if(sec[i].SizeOfRawData)memcpy(mem+sec[i].VirtualAddress,raw.data()+sec[i].PointerToRawData,sec[i].SizeOfRawData);
 auto text=ClientText::loaded(uintptr_t(mem));
 const auto scene_site=discover_scene_draw(text);
 CHECK(scene_site.entry && text.branch(scene_site.call)==scene_site.entry);
 CHECK(discover_model_draw(text));
 uintptr_t scalar=0,simd=0;
 for(auto p=text.rdata_start;p+0x84<=text.rdata_start+text.rdata_size;p+=4) {
  const auto method=*reinterpret_cast<const uintptr_t *>(p+0x50);
  if(text.matches(method,"8B 44 24 0C 8B 4C 24 08 D9 00 D9 40 04 D9 40 08") && text.matches(method+0x5b,"C2 0C 00")) scalar=method;
  if(text.matches(method,"56 57 8B 74 24 10 8B 7C 24 14 0F 28 26 0F 28 6E 10 0F 28 76 20 0F 28 7E 30") &&
     text.matches(method+0x65,"C2 0C 00")) {CHECK(!simd);simd=method;}
 }
 const auto flare87=text.find("53 8B 5C 24 10 85 DB 0F 8E ?? ?? ?? ?? 8B 4C 24 14 8B 54 24 18 56 8B 74 24 0C 57 8B 7C 24 14 D9 01 D8 0E");
 const auto flareSSE=text.find("51 53 8B 5C 24 14 8D 91 A0 0B 00 00 85 DB 89 54 24 04 0F 8E ?? ?? ?? ?? 8B 4C 24 10 56 57 8B 74 24 20 0F 28 26");
 printf("discovered point=%x/%x flare=%x/%x rdata=%x:%x\n",unsigned(scalar),unsigned(simd),unsigned(flare87),unsigned(flareSSE),unsigned(text.rdata_start),unsigned(text.rdata_size));
 CHECK(scalar && simd && flare87 && flareSSE);
 DWORD prior;CHECK(VirtualProtect(reinterpret_cast<void *>(text.start),text.size,PAGE_EXECUTE_READ,&prior));
 alignas(16) uint8_t object[0xbb0]{};
 alignas(16) XMFLOAT4X4 view,projection;
 XMStoreFloat4x4(&view,XMMatrixIdentity());XMStoreFloat4x4(&projection,XMMatrixIdentity());
 using Point=XMFLOAT3 *(__thiscall *)(uintptr_t,XMFLOAT3 *,const XMFLOAT4X4 *,const XMFLOAT3 *);
 using Project=void(__thiscall *)(uintptr_t,const XMFLOAT4 *,XMFLOAT3 *,unsigned,const XMFLOAT4X4 *,const XMFLOAT4X4 *,float,float);
 uintptr_t tables[2]{};
 for(auto p=text.rdata_start;p+0xc0<=text.rdata_start+text.rdata_size;p+=4) {
  const auto method=*reinterpret_cast<const uintptr_t *>(p+0x80);
  if(method==flare87) {CHECK(!tables[0]);tables[0]=p;}
  if(method==flareSSE) {CHECK(!tables[1]);tables[1]=p;}
 }
 CHECK(tables[0] && tables[1]);
 {   // The gamepad search: found, its call leads into the game, the search is a routine of its own; a call someone else redirected is left alone
  PadSearchCall pad{};CHECK(!discover_pad_search(text,pad));
  CHECK(text.contains(pad.search) && pad.search!=pad.call && text.branch(pad.call)==pad.search && pad.enabled>=text.data_start && pad.enabled<text.data_start+text.data_size);
  DWORD was;CHECK(VirtualProtect(reinterpret_cast<void *>(pad.call+1),4,PAGE_READWRITE,&was));
  auto &relative=*reinterpret_cast<uint32_t *>(pad.call+1);const auto own=relative;relative=0x70000000u-uint32_t(pad.call);
  PadSearchCall taken{};CHECK(discover_pad_search(text,taken) && !taken.call);
  relative=own;CHECK(!discover_pad_search(text,taken) && taken.search==pad.search);
  CHECK(VirtualProtect(reinterpret_cast<void *>(pad.call+1),4,was,&was));
 }
 {   // A lit lantern's copied flame: the generators' own op stream (its first six bytes whole instructions, for the hook)
     // and the model drawer's view test, its one call leading to it; a call someone else redirected is not taken
  const auto run=discover_generator_run(text);CHECK(run && text.matches(run,"83 EC 4C 53 55 56"));
  uintptr_t site=0,test=0;CHECK(!discover_model_view(text,site,test) && site && text.branch(site)==test);
  DWORD was;CHECK(VirtualProtect(reinterpret_cast<void *>(site+1),4,PAGE_READWRITE,&was));
  auto &relative=*reinterpret_cast<uint32_t *>(site+1);const auto own=relative;relative=0x70000000u-uint32_t(site);
  uintptr_t taken_site=0,taken_test=0;CHECK(discover_model_view(text,taken_site,taken_test) && !taken_site);
  relative=own;CHECK(!discover_model_view(text,taken_site,taken_test) && taken_site==site && taken_test==test);
  CHECK(VirtualProtect(reinterpret_cast<void *>(site+1),4,was,&was));
  // The effect matrix builder's near push (the builder as discover_effect_element finds it): its cutoff, 0.2; elsewhere none
  const auto builder=text.find("83 EC 08 A1 ?? ?? ?? ?? 53 8B D9 55 8B 88 90 0A 00 00 56 57 8B BC 88 10 0A 00 00 41 89 88 90 0A 00 00 8A 83 0C 01 00 00 A8 01");
  CHECK(builder && discover_card_push(text,builder)==.2f && !discover_card_push(text,builder+1) && !discover_card_push(text,0));
  // The camera's widest view (VR zoom): 242, read through the camera's focal length (+0x2F4, which the game copies from
  // +0x2F8 each frame); not for another field or object, nor when what Page Down writes differs from what it compares with.
  const auto apply=text.find("A1 ?? ?? ?? ?? 85 C0 74 0C 8B 88 F8 02 00 00 89 88 F4 02 00 00");
  const auto camera=apply ? text.data_operand(apply+1) : 0;
  CHECK(camera && discover_widest_focal(text,camera,0x2f4)==242.f && !discover_widest_focal(text,camera,0x2f8) &&
      !discover_widest_focal(text,camera+4,0x2f4));
  const auto down=text.find("D8 1D ?? ?? ?? ?? DF E0 F6 C4 05 7A ?? C7 44 24 ?? 00 00 72 43 E8 ?? ?? ?? ?? 8B 54 24 ?? 52 E9");
  CHECK(down);
  DWORD wide_was=0;CHECK(VirtualProtect(reinterpret_cast<void *>(down+17),4,PAGE_EXECUTE_READWRITE,&wide_was));
  auto *wide=reinterpret_cast<float *>(down+17);*wide=243.f;CHECK(!discover_widest_focal(text,camera,0x2f4));*wide=242.f;
  CHECK(VirtualProtect(reinterpret_cast<void *>(down+17),4,wide_was,&wide_was));
 }
 {   // The game's clock: the two tick functions 0x30 apart, both and movement on the app object the divisor setter names, the
     // frame timing among the game's own code; a tick function already taken (another tool's jump in its padding) is left alone
  GameClockSites clock{};CHECK(!discover_game_clock(text,clock));
  CHECK(clock.tick[1]==clock.tick[0]+0x30 && clock.app_slot>=text.data_start && clock.app_slot<text.data_start+text.data_size);
  CHECK(text.contains(clock.move,5) && text.contains(clock.timing) && *reinterpret_cast<const uint8_t *>(clock.move)==0xA1);
  CHECK(*reinterpret_cast<const uint32_t *>(clock.tick[0]+2)==clock.app_slot && *reinterpret_cast<const uint32_t *>(clock.move+1)==clock.app_slot);
  DWORD was;CHECK(VirtualProtect(reinterpret_cast<void *>(clock.tick[1]+33),5,PAGE_READWRITE,&was));
  auto *pad=reinterpret_cast<uint8_t *>(clock.tick[1]+33);pad[0]=0xE9;
  GameClockSites taken{};CHECK(discover_game_clock(text,taken) && !taken.app_slot);
  pad[0]=0x90;CHECK(!discover_game_clock(text,taken) && taken.tick[0]==clock.tick[0]);
  CHECK(VirtualProtect(reinterpret_cast<void *>(clock.tick[1]+33),5,was,&was));
  // The searches that check a call into the tick (the characters' clock, head-look, the aura, the head fade) take the tick
  // function as the game has it, and the jump in its padding that the game's calls lead to under XIris's timing, each as the
  // function; nothing else (character shadows were once lost to XIris's own patch).
  CHECK(tick_function(text,clock.tick[0])==clock.tick[0] && tick_function(text,clock.tick[1])==clock.tick[1]);
  CHECK(!tick_function(text,clock.tick[0]+1) && !tick_function(text,0) && !tick_function(text,clock.tick[0]+33));
  CHECK(VirtualProtect(reinterpret_cast<void *>(clock.tick[0]+33),1,PAGE_READWRITE,&was));
  auto *entry=reinterpret_cast<uint8_t *>(clock.tick[0]+33);entry[0]=0xE9;
  CHECK(tick_function(text,clock.tick[0]+33)==clock.tick[0] && !tick_function(text,clock.tick[0]+34));
  entry[0]=0x90;CHECK(VirtualProtect(reinterpret_cast<void *>(clock.tick[0]+33),1,was,&was));
  // The game's calls into them: every one a `call` into one of the two (218 in the two builds checked, the game's only way in)
  auto calls=tick_calls(text,clock.tick);printf("tick calls: %zu\n",calls.size());
  CHECK(calls.size()>=200);
  for(const auto c:calls)CHECK(text.branch(c)==clock.tick[0] || text.branch(c)==clock.tick[1]);
  // Smooth motion: every routine this client has found, each site and each tick reader checked (nothing written)
  unsigned present=0;std::string left;const unsigned found=smooth_find(text,clock.tick,present,left);
  if(found!=present)printf("smooth motion: %u of %u (%s)\n",found,present,left.c_str());
  CHECK(present>=43 && found==present);
  // Cutscenes: the local event flag (reader and cleanup agree) and the focused menu, both in the game's data
  CutsceneSites cut{};CHECK(!discover_cutscene(text,cut));
  CHECK(cut.event_flag>=text.data_start && cut.event_flag<text.data_start+text.data_size && cut.menu_focus>=text.data_start &&
        cut.menu_focus<text.data_start+text.data_size && cut.event_flag!=cut.menu_focus);
  // The waits counted in frames: all eight, the timeout's limit 3600, every slot in the game's data, the cursors' classes apart
  GameWaitSites waits{};std::string waits_missing;discover_game_waits(text,clock.app_slot,waits,waits_missing);
  if(!waits_missing.empty())printf("waits not found: %s\n",waits_missing.c_str());
  CHECK(game_waits_found(waits)==8 && waits_missing.empty() && waits.watchdog_limit==3600 && waits.shutdown);
  const auto in_data=[&](uintptr_t v){return v>=text.data_start && v<text.data_start+text.data_size;};
  CHECK(in_data(waits.watchdog) && in_data(waits.camera_grace) && in_data(waits.caret_slot) && text.contains(waits.caret_timer));
  for(int i=0;i<4;++i)CHECK(in_data(waits.cursors[i].slot) && waits.cursors[i].vtable && (i==0 || waits.cursors[i].vtable!=waits.cursors[i-1].vtable));
  GameWaitSites none{};discover_game_waits(text,0,none,waits_missing);CHECK(!none.shutdown && game_waits_found(none)==7);
  // The knockback's two routines, run as the game has them (its tick from a made-up app object), then with smooth motion in:
  // at 30 and 60 frames a second the same to the bit, at others the same way gone, every frame a part of it and none still.
  DWORD ran;CHECK(VirtualProtect(reinterpret_cast<void *>(text.start),text.size,PAGE_EXECUTE_READWRITE,&ran));
  static uint8_t app[0x100];const auto app_was=*reinterpret_cast<uintptr_t *>(clock.app_slot);*reinterpret_cast<uintptr_t *>(clock.app_slot)=uintptr_t(app);
  const uintptr_t shoves[2]={text.find("83 EC 10 53 56 57 8B F1 E8 ?? ?? ?? ?? D9 86 44 01 00 00 8B 86 44 01 00 00"),text.find("51 56 57 8B F9 E8 ?? ?? ?? ?? D9 87 18 01 00 00 D8 E1")};
  CHECK(shoves[0] && shoves[1]);
  Shoved own_way[2][3];   // (by routine and 60ths a frame)
  for(int timed=0;timed<2;++timed)for(int step=1;step<3;++step)
   own_way[timed][step]=shoved(shoves[timed],timed,[&]{*reinterpret_cast<float *>(app+0x28)=float(step);});
  CHECK(smooth_install(text,clock.app_slot,clock.tick,present,left)==present);
  calls=tick_calls(text,clock.tick);   // (fewer: some now go to XIris's stubs)
  const uintptr_t answer=uintptr_t(&answer_tick);
  // XIris's change itself, on this copy: the game's calls sent to a jump in the padding after each tick function. The
  // functions' own 33 bytes stay as the game has them (Nameplate and TrueFPS find them by those bytes; XIris once wrote over
  // them), each call leads to the jump after the function it called, and the searches still take both as the tick function.
  // A second time finds no call left to move and changes nothing.
  uint8_t own[2][33];for(int i=0;i<2;++i)memcpy(own[i],reinterpret_cast<const void *>(clock.tick[i]),33);
  std::vector<uintptr_t> called;for(const auto c:calls)called.push_back(text.branch(c));
  CHECK(tick_calls_move(text,clock.tick,answer)==calls.size());
  for(int i=0;i<2;++i) {
   const auto *pad=reinterpret_cast<const uint8_t *>(clock.tick[i]+33);uint32_t to;memcpy(&to,pad+1,4);
   CHECK(!memcmp(own[i],reinterpret_cast<const void *>(clock.tick[i]),33) && pad[0]==0xE9 && uintptr_t(pad)+5+to==answer);
   CHECK(tick_function(text,clock.tick[i])==clock.tick[i] && tick_function(text,clock.tick[i]+33)==clock.tick[i]);
  }
  for(size_t i=0;i<calls.size();++i)CHECK(text.branch(calls[i])==called[i]+33);
  CHECK(tick_calls(text,clock.tick).empty());
  const std::vector<uint8_t> changed(reinterpret_cast<const uint8_t *>(text.start),reinterpret_cast<const uint8_t *>(text.start)+text.size);
  CHECK(!tick_calls_move(text,clock.tick,answer+0x100) && !memcmp(changed.data(),reinterpret_cast<const void *>(text.start),text.size));
  for(int timed=0;timed<2;++timed)for(const double rate:{30.,50.,60.,90.,120.,144.,240.}) {
   const double s=60/rate;double carry=0;
   const auto r=shoved(shoves[timed],timed,[&]{const double before=carry,whole=std::floor(before+s+1e-9);carry=before+s-whole;smooth_frame(s,whole,before,s,true,-1);});
   const auto &game=own_way[timed][rate==30?2:1];const float speed=timed?.1f:.1667f;
   printf("%s at %.0f: %.4f in %u frames, %u still, most %.4f (the game's: %.4f in %u)\n",timed?"timed push":"knockback",rate,r.place,r.frames,r.still,r.most,game.place,game.frames);
   if(rate==30 || rate==60)CHECK(r.place==game.place && r.frames==game.frames && r.still==game.still);
   CHECK(std::abs(r.place-game.place)<=2.01f*speed && r.still<=1 && r.most<=speed*s*1.06);   // (still: the push's last frame; 1.06: the slowing's curve starts -ln(0.9)/0.1 as steep)
  }
  smooth_frame(1,1,0,1,false,-1);   // smooth motion off: the game's own again
  for(int timed=0;timed<2;++timed)CHECK(shoved(shoves[timed],timed,[]{}).place==own_way[timed][1].place);
  *reinterpret_cast<uintptr_t *>(clock.app_slot)=app_was;
  CHECK(VirtualProtect(reinterpret_cast<void *>(text.start),text.size,ran,&ran));
 }
 EyeProcessor missing;
 CHECK(!discover_eye_processor(text,0,missing) && !missing.flare);
 CHECK(!discover_eye_processor(text,text.rdata_start+text.rdata_size-4,missing));
 alignas(16) float scalar_product[16]{};
 for(unsigned variant=0;variant<2;++variant) {
  EyeProcessor contract;CHECK(discover_eye_processor(text,tables[variant],contract));
  CHECK(contract.point==(variant?simd:scalar) && contract.flare==(variant?flareSSE:flare87) && contract.sse==bool(variant));
  *reinterpret_cast<uintptr_t *>(object)=tables[variant];
  auto point=reinterpret_cast<Point>(contract.point);
  auto project=reinterpret_cast<Project>(contract.flare);
  for(float z:{-4.f,0.f,4.f}) {
   alignas(16) XMFLOAT4 input{2,3,z,1},centre{},screen{};
   point(uintptr_t(object),reinterpret_cast<XMFLOAT3 *>(&centre),&view,reinterpret_cast<const XMFLOAT3 *>(&input));
   CHECK(centre.x==2 && centre.y==3 && centre.z==z);
   project(uintptr_t(object),&input,reinterpret_cast<XMFLOAT3 *>(&screen),1,&view,&projection,640,360);
   CHECK(screen.x==1920 && screen.y==-720 && screen.z==1);
  }
  // Run the actual bounds helper too: its pool and virtual matrix multiply
  // must use the selected cohort, not just a naked SSE point function.
  const auto slot=text.data_operand(contract.bounds+0x2f);CHECK(slot);
  *reinterpret_cast<uintptr_t *>(slot)=uintptr_t(object);
  for(unsigned i=0;i<32;++i)*reinterpret_cast<uintptr_t *>(object+0xa10+i*4)=uintptr_t(object+0x10+i*64);
  *reinterpret_cast<unsigned *>(object+0xa90)=0;
  alignas(16) XMFLOAT4 corners[8];
  for(unsigned i=0;i<8;++i)corners[i]={i&1?1.f:-1.f,i&2?1.f:-1.f,i&4?-3.f:-5.f,1};
  alignas(16) float rect[4]{};
  using Bounds=void(__thiscall *)(uintptr_t,float *,const XMFLOAT4 *,unsigned,const XMFLOAT4X4 *,const XMFLOAT4X4 *,float,float);
  reinterpret_cast<Bounds>(contract.bounds)(uintptr_t(object),rect,corners,8,&view,&projection,640,360);
  CHECK(rect[0]==0 && rect[1]==0 && rect[2]==1280 && rect[3]==720);
  CHECK(*reinterpret_cast<unsigned *>(object+0xa90)==0);
  // Consumer regression: production storage and vt+0x74 -> vt+0x20 thunk -> vt+0x24 -> vt+0xbc.
  // The shared rotation wrapper/thunk are NOT themselves the concrete selected matrix multiply.
  // Discover from the validated cohort table; RE numeric addresses are evidence, never lookup keys.
  const auto transpose=*reinterpret_cast<const uintptr_t *>(tables[variant]+0xbc),multiply=*reinterpret_cast<const uintptr_t *>(tables[variant]+0x20);
  const auto concrete=*reinterpret_cast<const uintptr_t *>(tables[variant]+0x24);
  CHECK(text.contains(transpose,16) && text.contains(concrete,16) && text.matches(multiply,"8B 01 FF 60 24"));
  if(variant)CHECK(text.matches(transpose,"8B 4C 24 08 8B 54 24 04 0F 28 39") && text.matches(concrete,"51 53 55 8B 6C 24 10 8B D9 56"));
  alignas(16) float input[16],output[16];for(unsigned k=0;k<16;++k)input[k]=float(k+1);
  CHECK(!matrix_faults(transpose,uintptr_t(object),output,input));
  bool equal=true;for(unsigned y=0;y<4;++y)for(unsigned x=0;x<4;++x)equal&=output[y*4+x]==input[x*4+y];CHECK(equal);
  alignas(16) uint8_t bad[16*sizeof(float)+16]{};memcpy(bad+8,input,sizeof input);
  const auto *unaligned=reinterpret_cast<const float *>(bad+8);
  CHECK(matrix_faults(transpose,uintptr_t(object),output,unaligned)==bool(variant));
  if(variant)CHECK(fault_pc==transpose+8); // actual MOVAPS at local +6f578
  // Transpose stores use MOVLPS/MOVHPS, not MOVAPS: its destination really CAN be unaligned.
  CHECK(!matrix_faults(transpose,uintptr_t(object),reinterpret_cast<float *>(bad+8),input));
  memcpy(bad+8,input,sizeof input);
  CHECK(!matrix_faults(multiply,uintptr_t(object),output,input,&view._11));
  if(!variant)memcpy(scalar_product,output,sizeof output);CHECK(!memcmp(output,scalar_product,sizeof output));
  CHECK(matrix_faults(multiply,uintptr_t(object),output,unaligned,&view._11)==bool(variant));
  if(variant)CHECK(fault_pc==transpose+8);
  CHECK(matrix_faults(multiply,uintptr_t(object),reinterpret_cast<float *>(bad+8),input,&view._11)==bool(variant));
  if(variant)CHECK(fault_pc>concrete && fault_pc<concrete+0x300);
  memcpy(bad+8,input,sizeof input);
  CHECK(!matrix_faults(multiply,uintptr_t(object),output,&view._11,unaligned));CHECK(!memcmp(output,scalar_product,sizeof output));
  printf("%s transpose +%x / multiply +%x: misaligned first source and multiply destination %s; transpose output/second multiply source accepted\n",variant?"SSE":"x87",unsigned(transpose-uintptr_t(mem)),unsigned(concrete-uintptr_t(mem)),variant?"caught (expected +6f578 / MOVAPS store)":"accepted (scalar)");
  // Allocate the EXACT production snapshot/container, cross many heap nodes and exercise its native matrices.
  EyeHaloQueue halos(257);
  for(auto &halo:halos) {
   CHECK((uintptr_t(halo.element)&15)==0 && (uintptr_t(halo.element+0x60)&15)==0 && (uintptr_t(halo.element+0xa0)&15)==0);
   auto *from=halo.element+0x60+(force_bad && variant?8:0);memcpy(from,input,sizeof input);
   const bool fault=matrix_faults(multiply,uintptr_t(object),reinterpret_cast<float *>(halo.element+0xa0),reinterpret_cast<float *>(from),&view._11);
   if(fault)printf("production halo multiply fault +%x (forced legacy layout=%u)\n",unsigned(fault_pc-uintptr_t(mem)),force_bad);
   CHECK(!fault); // --misaligned-halo MUST fail on real +6f578 through the native consumer's multiply chain
   CHECK(!memcmp(halo.element+0xa0,scalar_product,sizeof scalar_product));
  }
  NativeFloatVector palette;
  for(unsigned bones=1;bones<=128;++bones){palette.resize(bones*16);CHECK(!(uintptr_t(palette.data())&15));
   memcpy(palette.data(),input,sizeof input);CHECK(!matrix_faults(multiply,uintptr_t(object),output,palette.data(),&view._11));}
  // Contract failures must not select a partial cohort or an arbitrary method.
  auto &method=*reinterpret_cast<uintptr_t *>(tables[variant]+0x80);const auto saved=method;
  method=contract.point;CHECK(!discover_eye_processor(text,tables[variant],missing) && !missing.point);method=saved;
  printf("%s native point +%x, flare +%x and bounds +%x executed: aligned matrices, padded input, balanced pool and stack ABI OK\n",variant?"SSE":"x87",unsigned(uintptr_t(point)-uintptr_t(mem)),unsigned(uintptr_t(project)-uintptr_t(mem)),unsigned(contract.bounds-uintptr_t(mem)));
 }
 // The game started again from the PlayOnline viewer: its DLL loaded anew in the same process, first at another address, then at
 // the same one. Each copy gets the timing of its own, and nothing of the copy before is read (it is not there any more).
 {
  smooth_forget();
  const GameCopy game(raw);
  void *taken=nullptr;unsigned routines=0;
  for(int run=0;run<4;++run) {
   const HMODULE m=game.load();CHECK(m);
   const auto copy=ClientText::loaded(uintptr_t(m));GameClockSites at{};CHECK(!discover_game_clock(copy,at));
   for(int device=0;device<2;++device) {   // (a second device in the same game changes nothing)
    GameTime time;time.init();CHECK(!time.why());
    CHECK(*reinterpret_cast<const uint8_t *>(at.move)==0xB8 && *reinterpret_cast<const uint8_t *>(at.tick[0]+33)==0xE9 && tick_calls(copy,at.tick).empty());
    CHECK(GameTime::routines_present()>40 && (!routines || routines==GameTime::routines_present()));routines=GameTime::routines_present();
    FrameLimit limit{};for(int frame=0;frame<3;++frame){time.frame(limit,nullptr,-1,0,1);CHECK(!GameTime::in_event());}
    CHECK(GameTime::routines_on()>40);
   }
   FreeLibrary(m);CHECK(!GetModuleHandleW(L"FFXiMain.dll"));
   if(!run)CHECK((taken=VirtualAlloc(m,0x10000,MEM_RESERVE,PAGE_NOACCESS))!=nullptr);   // (its place taken: the next goes elsewhere)
  }
  VirtualFree(taken,0,MEM_RELEASE);
 }
 printf("PASS %u checks (isolated native arithmetic; NOT a game test)\n",checks);
}
