// XIris: more room for the game's textures and models (texture_memory.hpp).

#include "texture_memory.hpp"
#include "game.hpp"
#include "../native/guarded_read.hpp"

namespace xi12
{
	int cfg_int(const char *key, int def);
	void log(const char *fmt, ...);
}

namespace xi12::texture_memory
{
	constexpr uint32_t MB = 1u << 20;
	using native::word;
	static uintptr_t branch(uintptr_t call) { return call + 5 + word(call + 1); }

	// From the PC's memory just asked for (GlobalMemoryStatus) to the block handed to the routine that lays it out. Its
	// sizes and addresses are read from it, so none of them has to stay as it is for a game update to be taken.
	static const char kRoutine[] =
		"8B 44 24 10 B9 ?? ?? ?? ?? C1 E8 14 3D 80 00 00 00 89 46 04 BF ?? ?? ?? ?? 7E 25 "   // MB of memory; up to 128: the smallest
		"3D ?? ?? ?? ?? 7E 07 C7 46 04 ?? ?? ?? ?? "                                            // 27: the limit, compared and set
		"8B 46 04 2D 80 00 00 00 C1 E0 14 8D B8 ?? ?? ?? ?? 8D 88 ?? ?? ?? ?? "                 // 41: the block and the total from it
		"51 E8 ?? ?? ?? ?? 83 C4 04 89 46 0C 85 C0 75 15 "                                      // 64: the first try
		"68 ?? ?? ?? ?? BF ?? ?? ?? ?? E8 ?? ?? ?? ?? 83 C4 04 89 46 0C "                       // 80: the second: total, block
		"8B 46 0C 85 C0 75 08 5F 32 C0 5E 83 C4 20 C3 "                                         // 101: neither: the start fails
		"83 C0 0F 53 24 F0 55 89 46 08 8D 34 38 83 C7 80 57 50 "                                // 116: the block's start and size
		"8D 9E ?? ?? ?? ?? 8D AB ?? ?? ?? ?? E8";                                               // 134: and laid out

	Routine find(uintptr_t text, size_t text_size, uintptr_t image, size_t image_size)
	{
		const uintptr_t at = game::find_unique(text, text_size, kRoutine);
		const auto inside = [&](uintptr_t p) { return p >= text && p < text + text_size && text + text_size - p >= 32; };
		if (!at || !inside(at + 146) || branch(at + 65) != branch(at + 90))
			return {};
		// The smallest block and total, three times over: at the top, in the sum and in the second try.
		const uint32_t block = word(at + 21), total = word(at + 5);
		if (word(at + 54) != block || word(at + 86) != block || word(at + 60) != total || word(at + 81) != total || total <= block)
			return {};
		// The laying out is told where to keep the block's end and start: push end, push start.
		const uintptr_t lay = branch(at + 146);
		if (!inside(lay) || !game::find_unique(lay, 19, "8B 44 24 08 8B 4C 24 04 68 ?? ?? ?? ?? 68 ?? ?? ?? ?? 50"))
			return {};
		const uintptr_t bounds = word(lay + 14);
		if (word(lay + 9) != bounds + 4 || bounds < image || bounds - image > image_size - 8)
			return {};
		return { { at + 28, at + 37 }, at + 86, at + 81, bounds };
	}

	bool enlarge(const Routine &r)
	{
		const uint32_t limit = word(r.limit[0]), smallest = word(r.retry_block), rest = word(r.retry_total) - smallest;
		constexpr uint32_t wanted = kWantedMB + 64;
		// (the block: the limit less 128 MB, and the smallest block, 64 MB, on top)
		if (smallest != 64 * MB || word(r.limit[1]) != limit || limit <= 128 || limit >= wanted)
			return false;
		const uint32_t block = (limit - 64) * MB, total = block + rest;
		// (in this order a write that fails halfway leaves no block larger than the memory asked for it)
		return game::write_code(r.retry_total, &total, 4) && game::write_code(r.retry_block, &block, 4) &&
			game::write_code(r.limit[1], &wanted, 4) && game::write_code(r.limit[0], &wanted, 4);
	}

	static const char *g_state = "unavailable";
	static uintptr_t g_bounds = 0, g_limit = 0;   // in the copy of the game last looked at (0: none yet) ...
	static uint32_t g_left = 0;                   // ... and the limit it was left with

	unsigned megabytes()
	{
		if (!g_bounds || !word(g_bounds))
			return 0;
		return (word(g_bounds + 4) - word(g_bounds) + MB / 2) / MB;   // (the end it keeps is 144 bytes short)
	}
	const char *state() { return g_state; }

	void start()
	{
		const HMODULE module = GetModuleHandleW(L"FFXiMain.dll");
		uintptr_t text = 0;
		size_t size = 0;
		// Once for each copy of the game: one started again from the PlayOnline viewer is loaded anew in the same process.
		uint32_t limit = 0;
		if (g_bounds && native::read_guarded(g_limit, &limit, sizeof limit) && limit == g_left)
			return;
		g_bounds = 0;
		g_state = "unavailable";
		if (!module || !game::text_section(module, text, size))   // (a loader's own call before the game is loaded: not yet)
			return;
		const auto image = reinterpret_cast<uintptr_t>(module);
		const auto nt = reinterpret_cast<const IMAGE_NT_HEADERS32 *>(image + reinterpret_cast<const IMAGE_DOS_HEADER *>(image)->e_lfanew);
		const Routine r = find(text, size, image, nt->OptionalHeader.SizeOfImage);
		if (!r.found())
		{
			log("texture memory: the game's routine was not found in this game build: the game's own size");
			return;
		}
		g_bounds = r.bounds;
		g_limit = r.limit[0];
		g_left = word(g_limit);
		MEMORYSTATUSEX m{ sizeof m };
		if (!GlobalMemoryStatusEx(&m) || m.ullTotalVirtual < (3ull << 30))
		{
			g_state = "small";
			log("texture memory: the game has only %llu MB to work with: the game's own size", m.ullTotalVirtual >> 20);
			return;
		}
		if (!cfg_int("native.texture_memory", 1))
		{
			g_state = "off";
			log("texture memory: off in xiris.ini (native.texture_memory = 0): the game's own size");
			return;
		}
		if (word(r.bounds))
		{
			log("texture memory: the game made its block before XIris started: %u MB", megabytes());
			return;
		}
		// Room for it in one piece now, or the game's numbers stay: its own tries are then 192 MB and 64 MB, as ever.
		const uint32_t own = word(r.limit[0]), total = kWantedMB * MB + word(r.retry_total) - word(r.retry_block);
		void *room = VirtualAlloc(nullptr, total, MEM_RESERVE, PAGE_NOACCESS);
		if (room)
			VirtualFree(room, 0, MEM_RELEASE);
		g_state = "on";
		if (!room)
			log("texture memory: no free piece of %u MB: the game's own size", total / MB);
		else if (enlarge(r))
			log("texture memory: the game asks for %u MB, and for its own %u MB if it cannot have them", kWantedMB, own - 64);
		else
		{
			g_state = "other";
			log("texture memory: the game's numbers are not its own (a limit of %u): another tool's size stays", own);
		}
		g_left = word(g_limit);
	}
}
