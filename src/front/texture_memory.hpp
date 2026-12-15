// XIris: more room for the game's textures and models (Expanded Texture Memory in the panel).
// FFXI keeps them in one block it takes at start, 192 MB whatever the PC has. HD texture packs fill it, and the game
// crashes on the first picture that no longer fits. It makes the block after Direct3DCreate8, so XIris can have it ask
// for 320 MB first. Only the numbers in that one routine change: the block is made, used and emptied by the game's code.
#pragma once

#include <cstddef>
#include <cstdint>
#include <string>

namespace xi12::texture_memory
{
	constexpr uint32_t kWantedMB = 320;

	// The game's routine that makes the block, with the numbers XIris changes (addresses in the loaded game).
	struct Routine
	{
		uintptr_t limit[2] = {};     // the most it takes, as "MB of PC memory": the block is 64 MB less
		uintptr_t retry_block = 0;   // the block of its second try, when the first cannot be had (64 MB in the game)
		uintptr_t retry_total = 0;   // ... with the game's smaller blocks behind it
		uintptr_t bounds = 0;        // where the game keeps the block's start and end (0 until it is made)
		bool found() const { return bounds != 0; }
	};
	// Found by what its code does, in the code section `text` of the game's DLL at `image`; not found: none or several.
	Routine find(uintptr_t text, size_t text_size, uintptr_t image, size_t image_size);
	// What the routine's numbers become: 320 MB, and the game's own size (192) as the second try. False, and nothing
	// changed, where they are not the game's own (another tool's) or already allow as much.
	bool enlarge(const Routine &r);

	void start();               // from Direct3DCreate8, before the game makes the block
	unsigned megabytes();       // the block as it is now; 0: not made yet, or the routine was not found
	const char *state();        // on, off (xiris.ini), small (a game with 2 GB), unavailable, other (another tool's)
}
