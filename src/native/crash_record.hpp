#pragma once
#include <windows.h>
#include <cstddef>
#include <cstdint>

namespace xi12::native::crash_record {
// Always on, once per process: when the game is about to crash (an exception nothing handled), one line in xiris.log
// names the fault, where it happened and on which thread (the one that installed it is taken for the game's; any other is
// named by where it started). The lines after it say whether XIris's own code was changed in memory, and name the files
// loaded in the game. Nothing of it runs before that.
void install();
// The line's text: the fault, its place as file+offset, and the return addresses a scan finds from `stack` up to
// `stack_end` (nearest first). Offline-testable; the crash handler passes the crashing thread's stack.
void describe(const EXCEPTION_RECORD &record, uintptr_t stack, uintptr_t stack_end, char *out, size_t size);
#if defined(_M_IX86)
// The line after it: the code that faulted or, when the processor was sent where there is none, the call that sent it
// there (its last bytes are the call, which says through which register), and the registers. The stack scan alone could
// not tell whose call it was (issue 331: two jumps to nowhere out of drawing calls). Offline-testable.
void describe_processor(const CONTEXT &context, char *out, size_t size);
#endif
// "as its file has it", or each place where this program's code in memory differs from its file: the bytes there now, the
// file's, and where a jump put there goes. Offline-testable.
void describe_code(char *out, size_t size);
// Two lines in xiris.log with the names of the files loaded in the game (overlays, add-ons, drivers): at a crash, and
// when the graphics card stops (issue 321).
void log_loaded_files();

// The freeze record (KraturLabs/XIris#237: a game that stops answering ends xiris.log without a word, as a crash did
// before the crash record). After install(), a watcher thread looks once a second at when the game last showed a frame
// (frame_shown, from Present); once no frame has come for `seconds` (0: no watcher), one line names where the game's
// thread stands, its x87 precision and the processor time it used since its last frame (nearly all: a loop; nearly none:
// a wait); as long again later a second line says the same and whether it stands where it stood; when frames come again,
// another says after how long. Once per freeze.
void watch_frames(unsigned seconds);
void frame_shown();
void frames_stop();   // (the device let go, as on logging out: no frames looked for until the next one shows)
// The freeze line's text: the place `at` the game's thread was stopped at, and the return addresses a scan finds among
// `count` words copied from its stack (nearest first). Offline-testable.
void describe_stop(uintptr_t at, const uintptr_t *words, size_t count, char *out, size_t size);
}
