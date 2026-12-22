#include "../src/native/background_visibility.hpp"
#include <cstdio>

int main() {
    using Cache = xi12::native::BackgroundVisibility;
    using Object = Cache::Object;
    unsigned checks = 0;
#define CHECK(x) do { ++checks; if (!(x)) { std::printf("FAIL %d: %s\n", __LINE__, #x); return 1; } } while (0)
    Cache c;
    const Object actor{100, 200, 42}, replacement{100, 200, 43};
    const Object other_caller{101, 200, 42}, other_object{100, 201, 42};
    const auto miss = [&](Object k, uint64_t t) {
        const auto a = c.answer(k, t);
        return !a.reused && a.value == 256;
    };
    const auto hit = [&](Object k, uint32_t expected, uint64_t t) {
        const auto a = c.answer(k, t);
        return a.reused && a.value == expected;
    };
    c.remember(actor, 0);
    CHECK(miss(actor, 1));
    c.begin(1000);
    c.remember(actor, 0);
    c.remember(other_caller, 8);
    c.remember(other_object, 256);
    c.remember({}, 4);
    CHECK(miss(actor, 1000));
    c.finish();
    CHECK(miss({}, 1000));
    for (uint64_t i = 1; i <= 29; ++i) {
        const uint64_t now = 1000 + 1000 * i / 30;
        CHECK(hit(actor, 0, now));
        CHECK(hit(other_caller, 8, now));
        CHECK(hit(other_object, 256, now));
        CHECK(miss(replacement, now));
    }
    CHECK(miss(actor, 999));
    CHECK(hit(actor, 0, 2100));
    CHECK(miss(actor, 2101));
    c.begin(2000);
    c.remember(actor, 4);
    c.remember(replacement, 12);
    c.remember(replacement, 24);
    c.remember(other_object, 257);
    c.finish();
    CHECK(miss(actor, 2010));
    CHECK(hit(replacement, 24, 2010));
    CHECK(miss(other_object, 2010));
    CHECK(miss(other_caller, 2010));
    c.reset();
    CHECK(miss(replacement, 2010));
    c.begin(3000);
    c.remember(actor, 0);
    c.reset();
    c.finish();
    CHECK(miss(actor, 3100));
    // More callers than slots in one bucket. The excess is a miss, never a
    // false match. No allocation or probing across buckets.
    c.begin(4000);
    for (unsigned i = 1; i <= Cache::ways + 1; ++i) c.remember({i, i, 0}, i * 4);
    c.finish();
    for (unsigned i = 1; i <= Cache::ways; ++i) CHECK(hit({i, i, 0}, i * 4, 4010));
    CHECK(miss({Cache::ways + 1, Cache::ways + 1, 0}, 4010));
    c.generation = UINT32_MAX;
    c.begin(5000);
    c.finish();
    CHECK(c.generation == 1 && miss(actor, 5100) && miss(other_object, 5100));
    CHECK(sizeof(Cache) < 65536);
    std::printf("Background visibility: %u checks passed\n", checks);
}
