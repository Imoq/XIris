// Expanded Texture Memory (src/front/texture_memory.cpp): the game's routine found by what its code does, and its four
// numbers changed so that a block of 320 MB is asked for first and the game's own 192 MB second. Offline, on a made-up
// piece of code, and on the game's own (FFXiMain.dll as unpacked images) where any are given.
#include "../src/front/texture_memory.cpp"
#include "game-copy.hpp"
#include <cstdio>
#include <cstring>
#include <fstream>
#include <iterator>
#include <sstream>
#include <vector>

#define CHECK(x) do { if (!(x)) { printf("FAIL %u: %s\n", __LINE__, #x); return 1; } ++checks; } while (0)

namespace xi12 {
int cfg_int(const char *, int def) { return def; }
void log(const char *, ...) {}
}
using namespace xi12::texture_memory;

static void put(uintptr_t at, uint32_t v) { memcpy(reinterpret_cast<void *>(at), &v, 4); }
static uint32_t jump_to(uintptr_t call, uintptr_t to) { return uint32_t(to - (call + 5)); }
// The routine at `at` with the game's numbers, its block taken by `take` and laid out by `lay`, which keeps the bounds.
static void make(uintptr_t at, uintptr_t take, uintptr_t lay, uintptr_t bounds) {
    std::istringstream is(kRoutine);
    std::string tok;
    auto p = reinterpret_cast<uint8_t *>(at);
    while (is >> tok) *p++ = tok == "??" ? 0 : uint8_t(std::stoul(tok, nullptr, 16));
    for (int n : { 5, 60, 81 }) put(at + n, 0x05A02000);
    for (int n : { 21, 54, 86 }) put(at + n, 64 * MB);
    for (int n : { 28, 37 }) put(at + n, 256);
    for (int n : { 65, 90 }) put(at + n + 1, jump_to(at + n, take));
    put(at + 147, jump_to(at + 146, lay));
    const uint8_t code[] = { 0x8B, 0x44, 0x24, 0x08, 0x8B, 0x4C, 0x24, 0x04, 0x68, 0, 0, 0, 0, 0x68, 0, 0, 0, 0, 0x50 };
    memcpy(reinterpret_cast<void *>(lay), code, sizeof code);
    put(lay + 9, uint32_t(bounds + 4));
    put(lay + 14, uint32_t(bounds));
}

int main(int argc, char **argv) {
    unsigned checks = 0;
    auto mem = static_cast<uint8_t *>(VirtualAlloc(nullptr, 0x4000, MEM_RESERVE | MEM_COMMIT, PAGE_READWRITE));
    const uintptr_t image = uintptr_t(mem), text = image + 0x1000, at = text + 0x123, take = text + 0x800, lay = text + 0x900, bounds = image + 0x3000;
    const auto look = [&] { return find(text, 0x1000, image, 0x4000); };
    CHECK(!look().found());
    make(at, take, lay, bounds);
    Routine r = look();
    CHECK(r.found() && r.bounds == bounds && r.limit[0] == at + 28 && r.limit[1] == at + 37 && r.retry_block == at + 86 && r.retry_total == at + 81);
    // 320 MB first, as 384 less 64; then 192 MB with the same smaller blocks behind it. Nothing else changes.
    std::vector<uint8_t> before(mem, mem + 0x4000);
    CHECK(enlarge(r));
    CHECK(word(r.limit[0]) == 384 && word(r.limit[1]) == 384 && word(r.retry_block) == 192 * MB && word(r.retry_total) == 0x0DA02000);
    unsigned changed = 0;
    for (size_t i = 0; i < before.size(); ++i)
        if (mem[i] != before[i]) ++changed, before[i] = mem[i];
    CHECK(changed == 4);   // (one byte of each number)
    CHECK(look().found() == false);   // (the sizes no longer agree three times over: never changed twice)
    CHECK(!enlarge(r) && !memcmp(mem, before.data(), before.size()));
    // Another tool's numbers stay: the same limit as ours (LimitBreak's), a larger one, two that differ.
    for (const auto &[a, b] : { std::pair<uint32_t, uint32_t>{ 384, 384 }, { 512, 512 }, { 256, 384 }, { 128, 128 } }) {
        make(at, take, lay, bounds), put(at + 28, a), put(at + 37, b);
        before.assign(mem, mem + 0x4000);
        r = look();
        CHECK(r.found() && !enlarge(r) && !memcmp(mem, before.data(), before.size()));
    }
    // A build that is not laid out so is left alone: two such routines, two ways to take memory, sizes that do not agree,
    // bounds outside the game, another laying out.
    make(at, take, lay, bounds), make(at + 0x200, take, lay, bounds);
    CHECK(!look().found());
    memset(mem, 0, 0x4000), make(at, take, lay, bounds), put(at + 91, jump_to(at + 90, take + 16));
    CHECK(!look().found());
    for (int n : { 5, 60, 81, 21, 54, 86 }) {
        make(at, take, lay, bounds), put(at + n, 0x05000000);
        CHECK(!look().found());
    }
    make(at, take, lay, image + 0x4000);
    CHECK(!look().found());
    make(at, take, lay, bounds), put(lay + 9, uint32_t(bounds + 8));
    CHECK(!look().found());
    make(at, take, lay, bounds), mem[lay - image] = 0x90;
    CHECK(!look().found());
    for (int i = 1; i < argc; ++i) {   // the game's own
        std::ifstream f(argv[i], std::ios::binary);
        CHECK(bool(f));
        std::vector<char> raw((std::istreambuf_iterator<char>(f)), {});
        const auto nt = reinterpret_cast<const IMAGE_NT_HEADERS32 *>(raw.data() + reinterpret_cast<const IMAGE_DOS_HEADER *>(raw.data())->e_lfanew);
        auto game = static_cast<uint8_t *>(VirtualAlloc(reinterpret_cast<void *>(nt->OptionalHeader.ImageBase), nt->OptionalHeader.SizeOfImage, MEM_RESERVE | MEM_COMMIT, PAGE_READWRITE));
        CHECK(game);
        memcpy(game, raw.data(), nt->OptionalHeader.SizeOfHeaders);
        auto sec = IMAGE_FIRST_SECTION(nt);
        for (unsigned n = 0; n < nt->FileHeader.NumberOfSections; ++n)
            if (sec[n].SizeOfRawData) memcpy(game + sec[n].VirtualAddress, raw.data() + sec[n].PointerToRawData, sec[n].SizeOfRawData);
        uintptr_t start = 0;
        size_t size = 0;
        CHECK(xi12::game::text_section(HMODULE(game), start, size));
        const Routine own = find(start, size, uintptr_t(game), nt->OptionalHeader.SizeOfImage);
        CHECK(own.found() && word(own.limit[0]) == 256 && enlarge(own));
        CHECK(word(own.limit[0]) == 384 && word(own.limit[1]) == 384 && word(own.retry_block) == 192 * MB && word(own.retry_total) == 0x0DA02000);
        VirtualFree(game, 0, MEM_RELEASE);
        // The game started again from the PlayOnline viewer: its DLL loaded anew in the same process, at another address and
        // then at the same one. What is remembered is always in the copy that is loaded now.
        const GameCopy copy(raw);
        void *taken = nullptr;
        for (int run = 0; run < 3; ++run) {
            const HMODULE m = copy.load();
            CHECK(m);
            xi12::texture_memory::start();
            const uintptr_t base = uintptr_t(m), had = g_bounds;
            CHECK(g_bounds > base && g_bounds < base + nt->OptionalHeader.SizeOfImage && g_limit > base && g_left == word(g_limit) && !megabytes());
            xi12::texture_memory::start();
            CHECK(g_bounds == had);
            FreeLibrary(m);
            CHECK(!GetModuleHandleW(L"FFXiMain.dll"));
            if (!run) CHECK((taken = VirtualAlloc(m, 0x10000, MEM_RESERVE, PAGE_NOACCESS)) != nullptr);   // (its place taken: the next goes elsewhere)
        }
        VirtualFree(taken, 0, MEM_RELEASE);
    }
    printf("texture memory: %u checks passed (%d of the game's builds)\n", checks, argc - 1);
    return 0;
}
