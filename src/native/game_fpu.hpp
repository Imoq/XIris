#pragma once
// The x87 precision Windows' Direct3D 8 leaves the game's thread in (issue 245). IDirect3D8::CreateDevice switches the
// calling thread's x87 unit to single precision, rounding to nearest, unless the device is made with
// D3DCREATE_FPU_PRESERVE. FFXI makes its device without it (behavior 0x40), so on Windows' own d3d8 all of the game's
// x87 maths runs at 24 bits, and the game's code expects it: at the process default of 53 bits its next-target search
// can find two targets on one spot each "nearer" than the other and never end (the game freezes on Tab).
#include <float.h>

namespace xi12::native
{
	constexpr unsigned long d3dcreate_fpu_preserve = 0x2;   // D3DCREATE_FPU_PRESERVE

	// The calling thread's x87 precision in bits (24, 53 or 64), for the log.
	inline unsigned x87_precision_bits()
	{
		unsigned int x87 = 0, sse = 0;
		__control87_2(0, 0, &x87, &sse);
		switch (x87 & _MCW_PC) { case _PC_24: return 24; case _PC_53: return 53; default: return 64; }
	}

	// The same from an x87 control word as the unit holds it (bits 8-9; another thread's, read from its context); 0: the
	// reserved value.
	inline unsigned x87_precision_of_word(unsigned long word)
	{
		switch ((word >> 8) & 3) { case 0: return 24; case 2: return 53; case 3: return 64; default: return 0; }
	}

	// Call on the thread that called CreateDevice (the game's), as Windows' d3d8 does.
	inline void game_fpu_like_d3d8(unsigned long behavior)
	{
		if (behavior & d3dcreate_fpu_preserve) return;
		unsigned int cw = 0;
		_controlfp_s(&cw, _PC_24 | _RC_NEAR, _MCW_PC | _MCW_RC);
	}
}
