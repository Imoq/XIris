// Issue 245, offline: the game's thread gets the x87 precision Windows' Direct3D 8 gives it. Without
// D3DCREATE_FPU_PRESERVE (FFXI's behavior 0x40) the x87 unit is switched to 24 bits, rounding to nearest, and x87 maths
// then rounds as a float does; with the flag the thread's own setting stays.
#include "game_fpu.hpp"
#include <cstdio>
#include <float.h>

static int failed = 0;
#define CHECK(c) do { if (!(c)) { std::printf("FAILED line %d: %s\n", __LINE__, #c); ++failed; } } while (0)

static unsigned int set_cw(unsigned int value, unsigned int mask) { unsigned int cw = 0; _controlfp_s(&cw, value, mask); return cw; }
static unsigned int x87_cw() { unsigned int x87 = 0, sse = 0; __control87_2(0, 0, &x87, &sse); return x87; }

// 1/3 divided on the x87 unit, kept as a double: what the game's own x87 code computes at the current precision.
// The control word as the unit holds it (what a frozen thread's context gives the freeze record).
static unsigned long x87_word()
{
	unsigned short w;
	__asm fnstcw w
	return w;
}

static double x87_third()
{
	double r;
	float one = 1.0f, three = 3.0f;
	__asm {
		fld one
		fdiv three
		fstp r
	}
	return r;
}

int main()
{
	const double as_float = double(1.0f / 3.0f);

	// The process default (53 bits), then the game's device as FFXI makes it.
	set_cw(_PC_53 | _RC_CHOP, _MCW_PC | _MCW_RC);
	CHECK(x87_third() != as_float);
	xi12::native::game_fpu_like_d3d8(0x40);
	CHECK((x87_cw() & _MCW_PC) == _PC_24);
	CHECK((x87_cw() & _MCW_RC) == _RC_NEAR);
	CHECK(x87_third() == as_float);
	CHECK(xi12::native::x87_precision_of_word(x87_word()) == 24);

	// With D3DCREATE_FPU_PRESERVE the thread keeps what it had.
	set_cw(_PC_53 | _RC_NEAR, _MCW_PC | _MCW_RC);
	xi12::native::game_fpu_like_d3d8(0x40 | 0x2);
	CHECK((x87_cw() & _MCW_PC) == _PC_53);
	CHECK(xi12::native::x87_precision_of_word(x87_word()) == 53);
	CHECK(x87_third() != as_float);

	set_cw(_PC_64, _MCW_PC);
	CHECK(xi12::native::x87_precision_of_word(x87_word()) == 64);
	CHECK(xi12::native::x87_precision_of_word(0x100) == 0);   // (the reserved value)

	set_cw(_PC_53 | _RC_NEAR, _MCW_PC | _MCW_RC);
	std::printf(failed ? "game fpu: %d FAILED\n" : "game fpu: all passed\n", failed);
	return failed ? 1 : 0;
}
