// The crash record. A crash during play used to end xiris.log without a word, so a report could not say whether the game,
// XIris or another program crashed. Now the last line names the fault and the file it happened in, and lists the return
// addresses a scan finds on that thread's stack, with their offsets (XIris's own resolve with its .pdb). A scan, not a
// walk: 32-bit code without frame pointers cannot be walked without symbols, so words left in unused stack space by
// earlier calls show up too; the line says so. No dump file: a dump holds the game's memory, the player's login among
// it, and reports are often posted on public pages. The freeze record (watch_frames, below) writes the same kind of line
// for a game that stops showing frames without crashing. The lines after it help tell another program's part in a crash
// (KraturLabs/XIris#283: a breakpoint where this file has none): whether XIris's own code still reads as its file has it,
// and the names of the files loaded in the game.
#include "crash_record.hpp"
#include "game_fpu.hpp"
#include <psapi.h>
#include <algorithm>
#include <cstdarg>
#include <cstdio>
#include <cstring>

namespace xi12 {
void log(const char *fmt, ...);
bool log_unless_busy(const char *fmt, ...);   // (src/front/host.cpp: never waits long for the log's lock)
}

namespace xi12::native::crash_record {
namespace {
LPTOP_LEVEL_EXCEPTION_FILTER previous = nullptr;
volatile LONG entered = 0;
DWORD game_thread = 0;   // the thread that installed the record: the game's own, which makes the device

void append(char *out, size_t size, size_t &used, const char *fmt, ...) {
    if (used + 1 >= size) return;
    va_list ap;
    va_start(ap, fmt);
    const int n = vsnprintf(out + used, size - used, fmt, ap);
    va_end(ap);
    if (n > 0) used = (std::min)(size - 1, used + size_t(n));
}
// "FFXiMain.dll+0x1a2b", or the bare address outside every file the process loaded.
void place(char *out, size_t size, uintptr_t address) {
    // The wide call: the narrow one takes memory from the heap to convert the name, and a crash inside a damaged or
    // locked heap would then fault or hang here, with nothing written for the very crashes that most need a record.
    HMODULE module = nullptr;
    wchar_t path[MAX_PATH];
    if (GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,
            reinterpret_cast<LPCWSTR>(address), &module) && GetModuleFileNameW(module, path, MAX_PATH)) {
        const wchar_t *name = wcsrchr(path, L'\\');
        snprintf(out, size, "%ls+0x%llx", name ? name + 1 : path, static_cast<unsigned long long>(address - uintptr_t(module)));
    } else snprintf(out, size, "%p", reinterpret_cast<void *>(address));
}
bool in_code(uintptr_t address) {
    MEMORY_BASIC_INFORMATION m{};
    return VirtualQuery(reinterpret_cast<const void *>(address), &m, sizeof m) && m.State == MEM_COMMIT && m.Type == MEM_IMAGE &&
        (m.Protect & (PAGE_EXECUTE | PAGE_EXECUTE_READ | PAGE_EXECUTE_READWRITE | PAGE_EXECUTE_WRITECOPY));
}
// A stack word is taken for a call's return address only when a call instruction ends right before it: E8 and four bytes,
// or FF /2 (through a register or memory) two, three, six or seven bytes long. Other code addresses on the stack are not.
bool after_call(uintptr_t address) {
    static const int lengths[] = {2, 3, 6, 7};
    __try {
        const auto *p = reinterpret_cast<const unsigned char *>(address);
        if (p[-5] == 0xE8) return true;
        for (const int n : lengths)
            if (p[-n] == 0xFF && ((p[-n + 1] >> 3) & 7) == 2) return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {}
    return false;
}
const char *name_of(DWORD code) {
    switch (code) {
    case EXCEPTION_ACCESS_VIOLATION: return "access violation";
    case EXCEPTION_STACK_OVERFLOW: return "stack overflow";
    case EXCEPTION_ILLEGAL_INSTRUCTION: return "illegal instruction";
    case EXCEPTION_INT_DIVIDE_BY_ZERO: return "division by zero";
    case EXCEPTION_IN_PAGE_ERROR: return "page read error";
    case EXCEPTION_BREAKPOINT: return "breakpoint";
    case 0xC0000374: return "heap damage";
    case 0xE06D7363: return "C++ exception";
    default: return "exception";
    }
}

// XIris's own code in memory against its file on disk: an overlay or another hook that wrote over it shows here. The
// file's code is laid out in memory of its own and moved to where Windows loaded XIris (its relocations), so whatever
// still differs was changed after loading. No heap and no loader call but the file's name: the crash may have damaged
// the one or hold the other.
bool apply_relocations(uint8_t *image, size_t size, const IMAGE_DATA_DIRECTORY &dir, uintptr_t delta) {
    if (dir.VirtualAddress > size || dir.Size > size - dir.VirtualAddress) return false;
    for (size_t at = dir.VirtualAddress, end = at + dir.Size; at + sizeof(IMAGE_BASE_RELOCATION) <= end;) {
        const auto *block = reinterpret_cast<const IMAGE_BASE_RELOCATION *>(image + at);
        if (block->SizeOfBlock < sizeof *block || block->SizeOfBlock > end - at) return false;
        const auto *entry = reinterpret_cast<const WORD *>(block + 1);
        for (size_t n = (block->SizeOfBlock - sizeof *block) / sizeof(WORD); n--; ++entry) {
            const size_t place = size_t(block->VirtualAddress) + (*entry & 0xFFF);
            if (place + sizeof(uint64_t) > size) return false;
            if (*entry >> 12 == IMAGE_REL_BASED_HIGHLOW) *reinterpret_cast<uint32_t UNALIGNED *>(image + place) += uint32_t(delta);
            else if (*entry >> 12 == IMAGE_REL_BASED_DIR64) *reinterpret_cast<uint64_t UNALIGNED *>(image + place) += delta;
        }
        at += block->SizeOfBlock;
    }
    return true;
}
// False when the file does not fit what is loaded (replaced since) or is not whole.
bool lay_out(const uint8_t *file, size_t file_size, uintptr_t module, uint8_t *image, size_t size) {
    const auto *dos = reinterpret_cast<const IMAGE_DOS_HEADER *>(file);
    if (file_size < sizeof *dos || dos->e_lfanew < 0 || size_t(dos->e_lfanew) + sizeof(IMAGE_NT_HEADERS) > file_size) return false;
    const auto *nt = reinterpret_cast<const IMAGE_NT_HEADERS *>(file + dos->e_lfanew);
    const auto *loaded = reinterpret_cast<const IMAGE_NT_HEADERS *>(module + reinterpret_cast<const IMAGE_DOS_HEADER *>(module)->e_lfanew);
    if (nt->Signature != IMAGE_NT_SIGNATURE || nt->FileHeader.TimeDateStamp != loaded->FileHeader.TimeDateStamp ||
        nt->OptionalHeader.SizeOfImage != size) return false;
    const auto *s = IMAGE_FIRST_SECTION(nt);
    if (reinterpret_cast<const uint8_t *>(s + nt->FileHeader.NumberOfSections) > file + file_size) return false;
    for (unsigned n = nt->FileHeader.NumberOfSections; n--; ++s) {
        const size_t bytes = (std::min)(s->SizeOfRawData, s->Misc.VirtualSize);
        if (size_t(s->PointerToRawData) + bytes > file_size || size_t(s->VirtualAddress) + bytes > size) return false;
        memcpy(image + s->VirtualAddress, file + s->PointerToRawData, bytes);
    }
    return apply_relocations(image, size, nt->OptionalHeader.DataDirectory[IMAGE_DIRECTORY_ENTRY_BASERELOC], module - nt->OptionalHeader.ImageBase);
}
void compare_code(uintptr_t module, const uint8_t *image, char *out, size_t size) {
    const auto *nt = reinterpret_cast<const IMAGE_NT_HEADERS *>(module + reinterpret_cast<const IMAGE_DOS_HEADER *>(module)->e_lfanew);
    const auto *live = reinterpret_cast<const uint8_t *>(module);
    const auto *s = IMAGE_FIRST_SECTION(nt);
    constexpr size_t apart = 8;   // (changed bytes nearer than this are one change: a jump can share a byte with what it replaced)
    size_t used = 0;
    unsigned places = 0;
    char where[MAX_PATH + 32];
    out[0] = 0;
    for (unsigned n = nt->FileHeader.NumberOfSections; n--; ++s) {
        if (!(s->Characteristics & IMAGE_SCN_MEM_EXECUTE)) continue;
        const size_t end = size_t(s->VirtualAddress) + (std::min)(s->SizeOfRawData, s->Misc.VirtualSize);
        for (size_t at = s->VirtualAddress; at < end; ++at) {
            if (live[at] == image[at]) continue;
            size_t last = at;
            // (a jump or call of ours sent elsewhere: only its distance changed, so it is shown from its first byte)
            // Its distance's first bytes can be the same as before: then up to four back, if it leads to code from there.
            const size_t first = at;
            for (size_t back = 1; back <= 4 && first >= s->VirtualAddress + back; ++back) {
                const uint8_t *call = live + first - back;
                if (*call != 0xE9 && *call != 0xE8) continue;
                if (back > 1 && (first - back + 5 > end || !in_code(module + first - back + 5 + intptr_t(*reinterpret_cast<const int32_t UNALIGNED *>(call + 1))))) continue;
                at = first - back;
                break;
            }
            for (size_t i = last + 1; i < end && i <= last + apart; ++i)
                if (live[i] != image[i]) last = i;
            if (++places <= 8) {
                place(where, sizeof where, module + at);
                append(out, size, used, "%s %s now", places > 1 ? ";" : "", where);
                const size_t shown = (std::min)(last + 1, at + 16);
                for (size_t i = at; i < shown; ++i) append(out, size, used, " %02x", live[i]);
                append(out, size, used, ", in the file");
                for (size_t i = at; i < shown; ++i) append(out, size, used, " %02x", image[i]);
                if ((live[at] == 0xE9 || live[at] == 0xE8) && at + 5 <= end) {   // a jump or call: to whom
                    place(where, sizeof where, module + at + 5 + intptr_t(*reinterpret_cast<const int32_t UNALIGNED *>(live + at + 1)));
                    append(out, size, used, " (goes to %s)", where);
                }
            }
            at = last;
        }
    }
    char text[96];
    if (!places) snprintf(text, sizeof text, "as its file has it");
    else snprintf(text, sizeof text, "CHANGED in memory since it was loaded, in %u place%s:", places, places > 1 ? "s" : "");
    // (the count goes in front of the places found)
    const size_t head = strlen(text);
    if (head + 1 >= size) return;
    const size_t tail = (std::min)(used, size - 1 - head);
    memmove(out + head, out, tail);
    memcpy(out, text, head);
    out[head + tail] = 0;
}

// The names of the files loaded in the game, those outside Windows' own folder or those in it (overlays and drivers live
// in both). Names only: a path can hold the player's name, and reports are public.
void loaded_files(bool windows, char *out, size_t size) {
    static HMODULE modules[1024];
    wchar_t path[MAX_PATH], folder[MAX_PATH];
    size_t used = 0;
    out[0] = 0;
    DWORD bytes = 0;
    const UINT length = GetWindowsDirectoryW(folder, MAX_PATH);
    if (!length || length >= MAX_PATH || !K32EnumProcessModules(GetCurrentProcess(), modules, sizeof modules, &bytes)) {
        snprintf(out, size, " could not be listed");
        return;
    }
    const size_t count = (std::min)(size_t(bytes) / sizeof(HMODULE), _countof(modules));
    for (size_t i = 0; i < count; ++i) {
        if (!GetModuleFileNameW(modules[i], path, MAX_PATH)) continue;
        if ((!_wcsnicmp(path, folder, length) && path[length] == L'\\') != windows) continue;
        const wchar_t *name = wcsrchr(path, L'\\');
        append(out, size, used, "%s %ls", used ? "," : "", name ? name + 1 : path);
    }
}

LONG WINAPI filter(EXCEPTION_POINTERS *e) {
    if (e && e->ExceptionRecord && e->ContextRecord && !InterlockedExchange(&entered, 1)) {
        static char line[2048];   // (static: after a stack overflow little stack is left)
#if defined(_M_IX86)
        const uintptr_t stack = e->ContextRecord->Esp;
#else
        const uintptr_t stack = e->ContextRecord->Rsp;
#endif
        const auto *tib = reinterpret_cast<const NT_TIB *>(NtCurrentTeb());
        describe(*e->ExceptionRecord, stack, uintptr_t(tib->StackBase), line, sizeof line);
        // Which thread: the game's, or where another one started (a driver's or an add-on's own thread, say).
        static char thread[MAX_PATH + 64];
        uintptr_t start = 0;
        using Query = LONG(NTAPI *)(HANDLE, int, void *, ULONG, ULONG *);
        const auto query = reinterpret_cast<Query>(GetProcAddress(GetModuleHandleW(L"ntdll.dll"), "NtQueryInformationThread"));
        if (GetCurrentThreadId() == game_thread)
            strcpy_s(thread, "the game's thread");
        else if (query && query(GetCurrentThread(), 9 /* ThreadQuerySetWin32StartAddress */, &start, sizeof start, nullptr) >= 0 && start) {
            strcpy_s(thread, "a thread that started in ");
            place(thread + strlen(thread), sizeof thread - strlen(thread), start);
        } else
            strcpy_s(thread, "a thread of unknown start");
        log_unless_busy("native: CRASH on thread %lu (%s): %s", GetCurrentThreadId(), thread, line);
        // (each after the line before it is written: a second fault in here must not cost the first line)
        static char more[8192];
#if defined(_M_IX86)
        describe_processor(*e->ContextRecord, more, sizeof more);
        log_unless_busy("native: at the crash: %s", more);
#endif
        describe_code(more, sizeof more);
        log_unless_busy("native: XIris's own code is %s", more);
        log_loaded_files();
    }
    return previous ? previous(e) : EXCEPTION_CONTINUE_SEARCH;   // the game's own crash handling goes on as before
}

// The first 8 KB of a stack, at most 32 addresses: enough to see which program called into the fault, past another
// program's own calls (16 were all Windower's and a driver's in KraturLabs/XIris#9).
constexpr size_t scan_bytes = 8192;
void scan(char *out, size_t size, size_t &used, uintptr_t stack, uintptr_t stack_end) {
    char where[MAX_PATH + 32];
    unsigned found = 0;
    for (uintptr_t p = stack; found < 32 && p < stack + scan_bytes && p + sizeof(uintptr_t) <= stack_end; p += sizeof(uintptr_t)) {
        uintptr_t value = 0;
        __try { value = *reinterpret_cast<const uintptr_t *>(p); } __except (EXCEPTION_EXECUTE_HANDLER) { break; }
        if (!in_code(value) || !after_call(value)) continue;
        place(where, sizeof where, value);
        append(out, size, used, "%s %s", found ? "," : "", where);
        ++found;
    }
    if (!found) append(out, size, used, " none found");
}

// The freeze record's state: when the game last showed a frame (GetTickCount64, 0 before the first), and its watcher.
volatile LONG64 last_frame_ms = 0;
unsigned freeze_seconds = 0;
HANDLE game_handle = nullptr;
uintptr_t frozen_words[scan_bytes / sizeof(uintptr_t)];   // (the watcher's own: one watcher)

// The game's thread's processor time against the clock, both in ms: over a freeze, nearly all of it means a loop that
// never ends, nearly none a wait for something that never comes.
struct Clock { ULONGLONG at = 0, cpu = 0; };
Clock clock_now() {
    Clock now{GetTickCount64(), 0};
    FILETIME made, ended, kernel, user;
    if (GetThreadTimes(game_handle, &made, &ended, &kernel, &user))
        now.cpu = ((ULONGLONG(kernel.dwHighDateTime) << 32 | kernel.dwLowDateTime) + (ULONGLONG(user.dwHighDateTime) << 32 | user.dwLowDateTime)) / 10000;
    return now;
}

// Stops the game's thread just long enough to copy where it stands, its x87 control word and the top of its stack, then
// lets it go on. Nothing that can take a lock runs while it is stopped (it may hold the heap's, the loader's or the
// log's); the line is made from the copy afterwards. Returns where it stood (0: not read); `x87` its precision in bits
// (0: not read).
uintptr_t freeze_line(char *line, size_t size, unsigned &x87) {
    x87 = 0;
    using Query = LONG(NTAPI *)(HANDLE, int, void *, ULONG, ULONG *);
    struct Basic { LONG status; void *teb; uintptr_t process, thread; uintptr_t affinity; LONG priority, base; } basic{};
    const auto query = reinterpret_cast<Query>(GetProcAddress(GetModuleHandleW(L"ntdll.dll"), "NtQueryInformationThread"));
    if (!query || query(game_handle, 0 /* ThreadBasicInformation */, &basic, sizeof basic, nullptr) < 0 || !basic.teb) {
        snprintf(line, size, "its stack could not be found");
        return 0;
    }
    const auto *tib = static_cast<const NT_TIB *>(basic.teb);
    CONTEXT c{};
    c.ContextFlags = CONTEXT_CONTROL | CONTEXT_FLOATING_POINT;
    if (SuspendThread(game_handle) == DWORD(-1)) { snprintf(line, size, "it could not be stopped to look (%lu)", GetLastError()); return 0; }
    size_t count = 0;
    uintptr_t at = 0;
    if (GetThreadContext(game_handle, &c)) {
#if defined(_M_IX86)
        const uintptr_t stack = c.Esp; at = c.Eip;
        x87 = x87_precision_of_word(c.FloatSave.ControlWord);
#else
        const uintptr_t stack = c.Rsp; at = c.Rip;
        x87 = x87_precision_of_word(c.FltSave.ControlWord);
#endif
        const uintptr_t end = uintptr_t(tib->StackBase);
        for (uintptr_t p = stack; count < _countof(frozen_words) && p + sizeof(uintptr_t) <= end; p += sizeof(uintptr_t)) {
            __try { frozen_words[count] = *reinterpret_cast<const uintptr_t *>(p); } __except (EXCEPTION_EXECUTE_HANDLER) { break; }
            ++count;
        }
    }
    ResumeThread(game_handle);
    if (!at) { snprintf(line, size, "its place could not be read (%lu)", GetLastError()); return 0; }
    describe_stop(at, frozen_words, count, line, size);
    return at;
}
// Two looks a freeze: the first once no frame has come for freeze_seconds, the second as long again later, so a loop
// (another place each look) shows apart from a wait (the same place). Each says the thread's processor time since the
// one before (the first: since its last frame) and its x87 precision (issue 245's Tab froze at 53 bits, not at 24).
DWORD WINAPI watcher(void *) {
    static char line[2048];
    LONG64 frozen_since = 0;   // the last frame before the freeze reported, 0 while none is
    Clock base, first;         // the last look while frames came (within a second); the first look of the freeze
    uintptr_t first_at = 0;
    bool second = false;
    for (;;) {
        Sleep(1000);
        const LONG64 last = InterlockedCompareExchange64(&last_frame_ms, 0, 0);
        if (!last) { base = Clock{}; continue; }
        const Clock now = clock_now();
        const ULONGLONG gap = now.at - ULONGLONG(last);
        unsigned x87 = 0;
        if (frozen_since) {
            if (last != frozen_since) {
                if (log_unless_busy("native: frames again after about %.0f s without one (the freeze above)", double(last - frozen_since) / 1000.0))
                    frozen_since = 0, base = now;
                continue;
            }
            if (second || gap < 2ull * freeze_seconds * 1000ull) continue;
            const uintptr_t at = freeze_line(line, sizeof line, x87);
            if (log_unless_busy("native: still FROZEN after %.0f s; the game's thread used %.1f s of processor time in the last %.1f s, x87 "
                                "precision %u bits; it stands %s, %s", double(gap) / 1000.0, double(now.cpu - first.cpu) / 1000.0, double(now.at - first.at) / 1000.0,
                                x87, at && at == first_at ? "at the same place as at first" : "elsewhere than at first", line))
                second = true;
            continue;
        }
        if (gap < 1000 || !base.at) base = now;
        if (gap < freeze_seconds * 1000ull) continue;
        first_at = freeze_line(line, sizeof line, x87);
        // (the log's lock taken by the frozen game itself: tried again next second, with a new look at its stack)
        if (log_unless_busy("native: FROZEN: no frame for %.0f s; the game's thread %lu used %.1f s of processor time in the last %.1f s, "
                            "x87 precision %u bits; it stands %s", double(gap) / 1000.0, game_thread, double(now.cpu - base.cpu) / 1000.0,
                            double(now.at - base.at) / 1000.0, x87, line))
            frozen_since = last, first = now, second = false;
    }
}
}

void log_loaded_files() {
    static char names[8192];   // (static: after a stack overflow little stack is left)
    loaded_files(false, names, sizeof names);
    log_unless_busy("native: files loaded in the game from outside Windows' folder:%s", names);
    loaded_files(true, names, sizeof names);
    log_unless_busy("native: files loaded in the game from Windows' folder:%s", names);
}

void describe(const EXCEPTION_RECORD &r, uintptr_t stack, uintptr_t stack_end, char *out, size_t size) {
    if (!size) return;
    size_t used = 0;
    out[0] = 0;
    char where[MAX_PATH + 32];
    place(where, sizeof where, uintptr_t(r.ExceptionAddress));
    append(out, size, used, "%s (%08lx)", name_of(r.ExceptionCode), r.ExceptionCode);
    if (r.ExceptionCode == EXCEPTION_ACCESS_VIOLATION && r.NumberParameters >= 2)
        append(out, size, used, " %s %p", r.ExceptionInformation[0] == 0 ? "reading" : r.ExceptionInformation[0] == 8 ? "running" : "writing",
            reinterpret_cast<void *>(r.ExceptionInformation[1]));
    append(out, size, used, " in %s; return addresses on its stack (a scan: some may be left over from earlier calls), nearest first:", where);
    scan(out, size, used, stack, stack_end);
}

#if defined(_M_IX86)
void describe_processor(const CONTEXT &c, char *out, size_t size) {
    if (!size) return;
    size_t used = 0;
    out[0] = 0;
    char where[MAX_PATH + 32];
    __try {
        if (in_code(c.Eip)) {
            append(out, size, used, "the code there:");
            for (unsigned n = 0; n < 12; ++n) append(out, size, used, " %02x", reinterpret_cast<const uint8_t *>(uintptr_t(c.Eip))[n]);
        } else {
            const uintptr_t back = *reinterpret_cast<const uintptr_t *>(uintptr_t(c.Esp));
            if (in_code(back) && after_call(back)) {
                place(where, sizeof where, back);
                append(out, size, used, "called just before %s, by the end of:", where);
                for (unsigned n = 12; n; --n) append(out, size, used, " %02x", reinterpret_cast<const uint8_t *>(back)[-int(n)]);
            } else append(out, size, used, "no call led there");
        }
    } __except (EXCEPTION_EXECUTE_HANDLER) { append(out, size, used, " (could not be read)"); }
    const struct { const char *name; DWORD value; } registers[] = {{"eax", c.Eax}, {"ebx", c.Ebx}, {"ecx", c.Ecx}, {"edx", c.Edx},
        {"esi", c.Esi}, {"edi", c.Edi}, {"ebp", c.Ebp}, {"esp", c.Esp}};
    for (const auto &r : registers) {
        // (two letters or more and nothing else: perhaps a piece of something typed, and reports are public)
        unsigned letters = 0, others = 0;
        for (unsigned n = 0; n < 4; ++n)
            if (const unsigned b = r.value >> n * 8 & 255) ++(b >= 0x20 && b < 0x7f ? letters : others);
        place(where, sizeof where, r.value);
        if (letters > 1 && !others && !std::strchr(where, '+')) strcpy_s(where, "text");
        append(out, size, used, "%s %s %s", &r == registers ? ";" : ",", r.name, where);
    }
}
#endif

void describe_code(char *out, size_t size) {
    if (!size) return;
    snprintf(out, size, "not compared: its file could not be read, or is not the one loaded");
    HMODULE self = nullptr;
    wchar_t path[MAX_PATH];
    if (!GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,
            reinterpret_cast<LPCWSTR>(&filter), &self) || !GetModuleFileNameW(self, path, MAX_PATH)) return;
    const uintptr_t module = uintptr_t(self);
    const size_t bytes = reinterpret_cast<const IMAGE_NT_HEADERS *>(module + reinterpret_cast<const IMAGE_DOS_HEADER *>(module)->e_lfanew)->OptionalHeader.SizeOfImage;
    const HANDLE file = CreateFileW(path, GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE, nullptr, OPEN_EXISTING, 0, nullptr);
    LARGE_INTEGER length{};
    if (file != INVALID_HANDLE_VALUE) GetFileSizeEx(file, &length);
    const HANDLE mapping = length.QuadPart ? CreateFileMappingW(file, nullptr, PAGE_READONLY, 0, 0, nullptr) : nullptr;
    const void *view = mapping ? MapViewOfFile(mapping, FILE_MAP_READ, 0, 0, 0) : nullptr;
    void *image = view ? VirtualAlloc(nullptr, bytes, MEM_COMMIT | MEM_RESERVE, PAGE_READWRITE) : nullptr;   // (a few MB, only now)
    if (image) {
        __try {
            if (lay_out(static_cast<const uint8_t *>(view), size_t(length.QuadPart), module, static_cast<uint8_t *>(image), bytes))
                compare_code(module, static_cast<const uint8_t *>(image), out, size);
        } __except (EXCEPTION_EXECUTE_HANDLER) { snprintf(out, size, "not compared: a fault while reading it"); }
        VirtualFree(image, 0, MEM_RELEASE);
    }
    if (view) UnmapViewOfFile(view);
    if (mapping) CloseHandle(mapping);
    if (file != INVALID_HANDLE_VALUE) CloseHandle(file);
}

void describe_stop(uintptr_t at, const uintptr_t *words, size_t count, char *out, size_t size) {
    if (!size) return;
    size_t used = 0;
    out[0] = 0;
    char where[MAX_PATH + 32];
    place(where, sizeof where, at);
    append(out, size, used, "in %s; return addresses on its stack (a scan: some may be left over from earlier calls), nearest first:", where);
    scan(out, size, used, uintptr_t(words), uintptr_t(words + count));
}

void watch_frames(unsigned seconds) {
    static bool started = false;
    if (started || !seconds || !game_thread) return;
    started = true;
    freeze_seconds = seconds;
    game_handle = OpenThread(THREAD_SUSPEND_RESUME | THREAD_GET_CONTEXT | THREAD_QUERY_INFORMATION, FALSE, game_thread);
    HANDLE thread = game_handle ? CreateThread(nullptr, 0, watcher, nullptr, 0, nullptr) : nullptr;
    if (thread) CloseHandle(thread);
    log(thread ? "native: freeze record ready: %u s without a frame names where the game's thread stands"
               : "native: freeze record NOT started (%u s)", seconds);
}

void frame_shown() { InterlockedExchange64(&last_frame_ms, LONG64(GetTickCount64())); }
void frames_stop() { InterlockedExchange64(&last_frame_ms, 0); }

void install() {
    static bool installed = false;
    if (installed) return;
    installed = true;
    game_thread = GetCurrentThreadId();
    // The handler must outlive the device: this file stays loaded until the process ends.
    HMODULE self = nullptr;
    GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_PIN, reinterpret_cast<LPCWSTR>(&filter), &self);
    previous = SetUnhandledExceptionFilter(filter);
    // A second call returns ours unless something (an add-on loader, say) keeps the slot for itself.
    const bool taken = SetUnhandledExceptionFilter(filter) == filter;
    char before[MAX_PATH + 32] = "none";
    if (previous) place(before, sizeof before, uintptr_t(previous));
    log(taken ? "native: crash record ready: a crash during play is named here (the crash handler before ours: %s)"
              : "native: crash record NOT installed: another program keeps the crash handler (%s)", before);
}
}
