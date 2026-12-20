// The crash record, offline: the line's fault and its place as file+offset, and of the stack's words only the ones that
// follow a call (a data word and a code address with no call before it are left out); then a real crash in a copy of
// this program (run with --crash), whose handler must write the line before the process ends; and its own code compared
// with its file: the same at first, then with bytes written over it as an overlay's hook would.
#include "crash_record.hpp"
#include "game_fpu.hpp"
#include <intrin.h>
#include <cstdarg>
#include <cstdio>
#include <cstring>
#include <string>

namespace xi12 {   // the log goes to the console here
static void print(const char *fmt, va_list ap) { std::vprintf(fmt, ap); std::printf("\n"); std::fflush(stdout); }
void log(const char *fmt, ...) { va_list ap; va_start(ap, fmt); print(fmt, ap); va_end(ap); }
bool log_unless_busy(const char *fmt, ...) { va_list ap; va_start(ap, fmt); print(fmt, ap); va_end(ap); return true; }
}

static int failed = 0;
#define CHECK(c) do { if (!(c)) { std::printf("FAILED line %d: %s\n", __LINE__, #c); ++failed; } } while (0)

__declspec(noinline) static uintptr_t return_here() { return uintptr_t(_ReturnAddress()); }
__declspec(noinline) static int hooked_here(int a) { volatile int b = a; return b * 3 + 1; }   // (its code is written over)
// Where its code really starts (a debug link may put a jump to it in between).
static uint8_t *code_of(int (*f)(int)) {
    auto *p = reinterpret_cast<uint8_t *>(f);
    return *p == 0xE9 ? p + 5 + *reinterpret_cast<int32_t *>(p + 1) : p;
}
static void write_over(uint8_t *at, const void *bytes, size_t n) {
    DWORD old;
    VirtualProtect(at, n, PAGE_EXECUTE_READWRITE, &old);
    std::memcpy(at, bytes, n);
    VirtualProtect(at, n, old, &old);
    FlushInstructionCache(GetCurrentProcess(), at, n);
}
static DWORD WINAPI crash_here(void *) { volatile int *nowhere = nullptr; return *nowhere; }
static int(*volatile nowhere_to_go)(int) = reinterpret_cast<int(*)(int)>(uintptr_t(0x274));   // (as in issue 331)

// A copy of this program run with --crash (on the thread that installed the record) or --crash-thread (on another).
static std::string crash_copy(const char *how, int &code) {
    char self[MAX_PATH];
    GetModuleFileNameA(nullptr, self, MAX_PATH);
    const std::string command = std::string("\"\"") + self + "\" " + how + "\"";   // (cmd /c strips the outer quotes)
    std::string output;
    code = -1;
    if (FILE *child = _popen(command.c_str(), "r")) {
        char chunk[512];
        while (std::fgets(chunk, sizeof chunk, child)) output += chunk;
        code = _pclose(child);
    }
    std::printf("%s", output.c_str());
    return output;
}

// The game's thread stuck in a loop of its own for `ms` (no frame shown meanwhile).
__declspec(noinline) static void stuck_here(DWORD ms) {
    const ULONGLONG end = GetTickCount64() + ms;
    volatile unsigned spin = 0;
    while (GetTickCount64() < end) ++spin;
}

int main(int argc, char **argv) {
    using xi12::native::crash_record::describe;
    if (argc > 1 && (!std::strcmp(argv[1], "--freeze") || !std::strcmp(argv[1], "--freeze-wait"))) {
        // The freeze record in a copy: frames for 1.5 s, a freeze of 3.5 s (the watcher at 1 s must name this program, then
        // look again a second later), frames again. The freeze a loop, or with --freeze-wait a wait. The game's thread at 24
        // bits, as the game runs, for the line to read off it.
        xi12::native::game_fpu_like_d3d8(0x40);
        xi12::native::crash_record::install();
        xi12::native::crash_record::watch_frames(1);
        for (int i = 0; i < 15; ++i) { xi12::native::crash_record::frame_shown(); Sleep(100); }   // (the watcher sees frames come)
        if (!std::strcmp(argv[1], "--freeze-wait")) Sleep(3500); else stuck_here(3500);
        for (int i = 0; i < 25; ++i) { xi12::native::crash_record::frame_shown(); Sleep(100); }
        return 0;
    }
    if (argc > 1 && (!std::strcmp(argv[1], "--crash") || !std::strcmp(argv[1], "--crash-thread"))) {
        SetErrorMode(SEM_FAILCRITICALERRORS | SEM_NOGPFAULTERRORBOX);   // no Windows crash window for the copy
        xi12::native::crash_record::install();
        if (!std::strcmp(argv[1], "--crash-thread")) {
            const HANDLE other = CreateThread(nullptr, 0, crash_here, nullptr, 0, nullptr);
            WaitForSingleObject(other, INFINITE);
        }
        return int(crash_here(nullptr));
    }
    if (argc > 1 && !std::strcmp(argv[1], "--crash-changed")) {   // a breakpoint written into this program's code, as in issue 283
        SetErrorMode(SEM_FAILCRITICALERRORS | SEM_NOGPFAULTERRORBOX);
        xi12::native::crash_record::install();
        write_over(code_of(&hooked_here), "\xCC", 1);
        return hooked_here(argc);
    }
    if (argc > 1 && !std::strcmp(argv[1], "--crash-jump")) {   // a call to where no code is
        SetErrorMode(SEM_FAILCRITICALERRORS | SEM_NOGPFAULTERRORBOX);
        xi12::native::crash_record::install();
        return nowhere_to_go(argc) + 1;
    }
    const uintptr_t back = return_here();   // a real return address in this program, right after a call
    const uintptr_t base = uintptr_t(GetModuleHandleW(nullptr));
    const uintptr_t code_start = base + 0x1000;   // the code section's first byte: the headers' zeros before it, no call
    char expected[64];
    std::snprintf(expected, sizeof expected, "crash-record-tests.exe+0x%llx", static_cast<unsigned long long>(back - base));

    EXCEPTION_RECORD r{};
    r.ExceptionCode = EXCEPTION_ACCESS_VIOLATION;
    r.ExceptionAddress = reinterpret_cast<void *>(back);
    r.NumberParameters = 2;
    r.ExceptionInformation[0] = 0;
    r.ExceptionInformation[1] = 0x10;
    uintptr_t stack[] = {0x1234, code_start, back, 0};
    char line[2048];
    describe(r, uintptr_t(stack), uintptr_t(stack + 4), line, sizeof line);
    std::printf("%s\n", line);
    CHECK(std::strstr(line, "access violation (c0000005) reading "));
    const char *in = std::strstr(line, " in ");
    CHECK(in && std::strncmp(in + 4, expected, std::strlen(expected)) == 0);
    const char *calls = std::strstr(line, "nearest first: ");
    CHECK(calls && std::strcmp(calls + std::strlen("nearest first: "), expected) == 0);   // the one call, nothing else

    uintptr_t empty[4] = {};
    describe(r, uintptr_t(empty), uintptr_t(empty + 4), line, sizeof line);
    CHECK(std::strstr(line, "nearest first: none found"));

    r.ExceptionCode = EXCEPTION_STACK_OVERFLOW;
    r.NumberParameters = 0;
    r.ExceptionAddress = reinterpret_cast<void *>(0x10);   // outside every file: the bare address
    describe(r, uintptr_t(empty), uintptr_t(empty + 4), line, sizeof line);
    std::printf("%s\n", line);
    CHECK(std::strstr(line, "stack overflow (c00000fd) in ") && !std::strstr(line, ".exe+"));

    char cut[24];   // a short buffer is cut, never overrun
    describe(r, uintptr_t(stack), uintptr_t(stack + 4), cut, sizeof cut);
    CHECK(std::strlen(cut) == sizeof cut - 1);

    // A real crash: the copy's console output must end with the line, and the process with the fault's code.
    int code = -1;
    std::string output = crash_copy("--crash", code);
    CHECK(output.find("native: crash record ready") != std::string::npos);
    CHECK(output.find("native: CRASH on thread ") != std::string::npos && output.find("(the game's thread): ") != std::string::npos);
    CHECK(output.find("access violation (c0000005) reading 00000000 in crash-record-tests.exe+0x") != std::string::npos);
    CHECK(unsigned(code) == 0xC0000005u);
    // On a thread of its own: named by where it started (here crash_here, in this program).
    output = crash_copy("--crash-thread", code);
    CHECK(output.find("(a thread that started in crash-record-tests.exe+0x") != std::string::npos);
    CHECK(output.find("access violation (c0000005) reading 00000000 in crash-record-tests.exe+0x") != std::string::npos);
    CHECK(unsigned(code) == 0xC0000005u);

    CHECK(output.find("native: XIris's own code is as its file has it") != std::string::npos);

#if defined(_M_IX86)
    CHECK(output.find("native: at the crash: the code there: ") != std::string::npos);
    // A jump to nowhere: the line names the call that made it.
    output = crash_copy("--crash-jump", code);
    CHECK(output.find(" running 00000274 in 00000274") != std::string::npos);
    CHECK(output.find("native: at the crash: called just before crash-record-tests.exe+0x") != std::string::npos);
    CHECK(unsigned(code) == 0xC0000005u);
    // The registers: a place in a file by its name, a number as it is, and what could be typed text never shown.
    {
        static char more[2048];
        uintptr_t top[] = {back};
        CONTEXT c{};
        c.Eip = 0x274; c.Esp = DWORD(uintptr_t(top)); c.Eax = DWORD(back); c.Ebx = 0x274; c.Ecx = 0x7e7e7e7e; c.Edx = 0x6261;
        xi12::native::crash_record::describe_processor(c, more, sizeof more);
        std::printf("%s\n", more);
        CHECK(std::strstr(more, (std::string("; eax ") + expected + ", ebx 00000274, ecx text, edx text, esi 00000000,").c_str()));
        CHECK(std::strstr(more, (std::string("called just before ") + expected + ", by the end of:").c_str()));
        c.Esp = 0x10;   // a stack that cannot be read
        xi12::native::crash_record::describe_processor(c, more, sizeof more);
        CHECK(std::strstr(more, "(could not be read); eax "));
        xi12::native::crash_record::describe_processor(c, cut, sizeof cut);
        CHECK(std::strlen(cut) < sizeof cut);
    }
#endif

    // This program's code against its file: the same wherever Windows loaded it, then a jump written over it, then put back.
    using xi12::native::crash_record::describe_code;
    describe_code(line, sizeof line);
    std::printf("own code: %s\n", line);
    CHECK(!std::strcmp(line, "as its file has it"));
    uint8_t *const hooked = code_of(&hooked_here), was[5];
    std::memcpy(was, hooked, 5);
    uint8_t jump[5] = {0xE9};
    const int32_t far_off = int32_t(uintptr_t(&Sleep) - (uintptr_t(hooked) + 5));   // (a place in another file)
    std::memcpy(jump + 1, &far_off, 4);
    write_over(hooked, jump, 5);
    describe_code(line, sizeof line);
    write_over(hooked, was, 5);
    std::printf("own code: %s\n", line);
    char change[96];
    std::snprintf(change, sizeof change, "in 1 place: crash-record-tests.exe+0x%llx now e9 ", static_cast<unsigned long long>(uintptr_t(hooked) - base));
    CHECK(std::strstr(line, "CHANGED in memory") && std::strstr(line, change) && std::strstr(line, ", in the file "));
    CHECK(sizeof(void *) == 8 || std::strstr(line, "(goes to KERNEL32.DLL+0x"));   // (a jump of 32 bits reaches it only in a 32-bit program)
    describe_code(line, sizeof line);
    CHECK(!std::strcmp(line, "as its file has it"));
    // A call of its own sent elsewhere (the one to return_here, before `back`): only its distance changes, and the line
    // still names where it goes now. Ashita or a plugin does so with the jump to Direct3DCreate8.
    uint8_t *const call = reinterpret_cast<uint8_t *>(back) - 5;
    std::memcpy(was, call, 5);
    const int32_t sent_off = int32_t(uintptr_t(&Sleep) - back);
    write_over(call + 1, &sent_off, 4);
    describe_code(line, sizeof line);
    write_over(call, was, 5);
    std::printf("own code: %s\n", line);
    std::snprintf(change, sizeof change, "in 1 place: crash-record-tests.exe+0x%llx now e8 ", static_cast<unsigned long long>(uintptr_t(call) - base));
    CHECK(was[0] == 0xE8 && std::strstr(line, change) && std::strstr(line, ", in the file e8 "));
    CHECK(sizeof(void *) == 8 || std::strstr(line, "(goes to KERNEL32.DLL+0x"));
    // ... and to a place whose distance ends in the same byte, so the first byte that differs is not the one after the E8.
    int32_t same_end;
    std::memcpy(&same_end, call + 1, 4);
    same_end += 0x100;
    write_over(call + 1, &same_end, 4);
    describe_code(line, sizeof line);
    write_over(call, was, 5);
    std::printf("own code: %s\n", line);
    CHECK(std::strstr(line, change) && std::strstr(line, ", in the file e8 ") && std::strstr(line, "(goes to crash-record-tests.exe+0x"));
    describe_code(cut, sizeof cut);   // a short buffer is cut, never overrun
    CHECK(std::strlen(cut) < sizeof cut);
    // A crash on a breakpoint someone wrote into the code: named as such, and the files loaded, by name only.
    output = crash_copy("--crash-changed", code);
    CHECK(output.find("breakpoint (80000003) in crash-record-tests.exe+0x") != std::string::npos);
    CHECK(output.find("native: XIris's own code is CHANGED in memory since it was loaded, in 1 place: crash-record-tests.exe+0x") != std::string::npos);
    const size_t outside = output.find("from outside Windows' folder:"), inside = output.find("from Windows' folder:");
    CHECK(outside != std::string::npos && output.find(" crash-record-tests.exe", outside) < output.find('\n', outside));
    CHECK(inside != std::string::npos && output.find(" ntdll.dll", inside) < output.find('\n', inside));
    CHECK(outside != std::string::npos && output.find('\\', outside) == std::string::npos);

    // The freeze line (KraturLabs/XIris#237): the place, then the one call among the copied words.
    xi12::native::crash_record::describe_stop(back, stack, 4, line, sizeof line);
    std::printf("%s\n", line);
    CHECK(std::strncmp(line, "in ", 3) == 0 && std::strncmp(line + 3, expected, std::strlen(expected)) == 0);
    calls = std::strstr(line, "nearest first: ");
    CHECK(calls && std::strcmp(calls + std::strlen("nearest first: "), expected) == 0);
    xi12::native::crash_record::describe_stop(back, empty, 4, line, sizeof line);
    CHECK(std::strstr(line, "nearest first: none found"));
    // A real freeze in a copy: the line names this program as where the game's thread stands, and the end of the freeze.
    output = crash_copy("--freeze", code);
    CHECK(output.find("native: freeze record ready: 1 s") != std::string::npos);
    CHECK(output.find("native: FROZEN: no frame for ") != std::string::npos);
    // (in this program, or in the clock's call it makes, with this program among the calls on the stack)
    const size_t frozen = output.find("native: FROZEN");
    CHECK(frozen != std::string::npos && output.find(" stands in ", frozen) != std::string::npos &&
          output.find("crash-record-tests.exe+0x", frozen) < output.find('\n', frozen));
    // Its x87 precision read off the frozen thread, and its processor time: a loop, so most of the clock's.
    const std::string first = frozen != std::string::npos ? output.substr(frozen, output.find('\n', frozen) - frozen) : "";
    CHECK(first.find(", x87 precision 24 bits; it stands in ") != std::string::npos);
    double used = 0, over = 0;
    const size_t at = first.find(" used ");
    CHECK(at != std::string::npos && std::sscanf(first.c_str() + at, " used %lf s of processor time in the last %lf s", &used, &over) == 2);
    CHECK(over >= 0.5 && used >= 0.2 * over && used <= over + 0.1);
    // The second look, once: the same facts again, and whether it stands where the first look found it.
    const size_t again = output.find("native: still FROZEN after ");
    CHECK(again != std::string::npos && again > frozen && output.find("native: still FROZEN") == output.rfind("native: still FROZEN"));
    CHECK(again != std::string::npos && output.find(", x87 precision 24 bits; it stands ", again) < output.find('\n', again) &&
          output.find(" at first, in ", again) < output.find('\n', again));
    CHECK(output.find("native: frames again after about ") != std::string::npos);
    CHECK(output.find("native: FROZEN") == output.rfind("native: FROZEN"));   // once per freeze
    CHECK(code == 0);
    // A freeze that waits: next to no processor time, and the second look finds it where the first did.
    output = crash_copy("--freeze-wait", code);
    const size_t waited = output.find("native: FROZEN");
    const std::string wait = waited != std::string::npos ? output.substr(waited, output.find('\n', waited) - waited) : "";
    const size_t used_at = wait.find(" used ");
    CHECK(used_at != std::string::npos && std::sscanf(wait.c_str() + used_at, " used %lf s of processor time in the last %lf s", &used, &over) == 2);
    CHECK(over >= 0.5 && used <= 0.2 * over);
    const size_t still = output.find("native: still FROZEN after ");
    CHECK(still != std::string::npos && output.find("at the same place as at first, in ", still) < output.find('\n', still));
    CHECK(code == 0);

    std::printf(failed ? "%d failed\n" : "crash record: all passed\n", failed);
    return failed;
}
