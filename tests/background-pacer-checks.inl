// Included by game-time-test.cpp. No GPU or client code needed.
// Only the presentation decision changes. FrameLimit and GameStep are XIris's real ones.
{
    BackgroundPacer p;
    FrameLimit limit;
    limit.setting = 60;
    limit.background = 5;
    limit.in_front = false;
    limit.in_world = true;
    CHECK(limit.per_second() == 5);
    CHECK(!p.advance(0, 42, 133, true));
    CHECK(!p.advance(200, 42, 133, true));
    CHECK(!p.advance(400, 42, 133, true));
    CHECK(!p.active);
    GameStep step;
    unsigned presentations = 0, holds = 0, lean = 0;
    double world = 0;
    for (unsigned i = 0; i < 900; ++i) {
        uint64_t ms = 600u + i * 1000u / 15u;
        if (p.holding(ms + 24, 42, 133)) ++lean;
        if (p.advance(ms, 42, 133, true)) ++holds;
        else ++presentations;
        limit.background = p.active ? 15u : 5u;
        CHECK(limit.per_second() == 15);
        world += step.next(1.0 / limit.per_second());
    }
    CHECK(presentations == 60 && holds == 840 && lean == 840);
    CHECK(world == 3600);
    // An abrupt focus change between the cut and the actual Present cannot suppress output.
    CHECK(p.holding(60550, 42, 133));
    CHECK(!p.advance(60550, 42, 133, false));
    CHECK(!p.active);
    limit.in_front = true;
    CHECK(limit.per_second() == 60);
    CHECK(!p.advance(60551, 42, 133, true));
    CHECK(!p.holding(60552, 42, 133));
}
{
    // A cut that finishes late gets full quality on the next Present, at the same rate.
    BackgroundPacer p;
    for (unsigned i = 0; i <= 14; ++i) p.advance(100u * i, 1, 10, true);
    CHECK(p.holding(1460, 1, 10));
    CHECK(!p.advance(1510, 1, 10, true));
    p.request_full(1510);
    CHECK(p.active && !p.holding(1550, 1, 10));
    CHECK(!p.advance(1577, 1, 10, true));
    CHECK(p.holding(1630, 1, 10));
    CHECK(!p.advance(1640, 1, 10, false));
    p.request_full(1640);
    CHECK(!p.active && !p.holding(1700, 1, 10));
}
{
    // Coarse clock and non-integral QPC deadline. A late sample must not move the grid.
    BackgroundPacer p;
    unsigned shown = 0;
    for (unsigned i = 0; i < 904; ++i) {
        uint64_t ms = (i * 666666u / 10000u / 16u) * 16u;
        if (!p.advance(ms, 91, 7, true) && p.active) ++shown;
    }
    CHECK(shown == 60);
    CHECK(!p.advance(60001, 91, 7, true)); // clock rollback
    CHECK(!p.active);
}
{
    BackgroundPacer p;
    for (unsigned i = 0; i < 10; ++i) p.advance(100u * i, 7, 10, true);
    CHECK(p.active && p.holding(950, 7, 10));
    CHECK(!p.holding(950, 8, 10) && !p.holding(950, 7, 11));
    CHECK(!p.advance(950, 7, 11, true));
    CHECK(!p.active);
    CHECK(!p.advance(960, 8, 11, true));
    CHECK(!p.advance(1100, 0, 11, true));
    CHECK(!p.advance(1120, 8, -1, true));
    CHECK(!p.advance(1180, 8, 11, false));
    CHECK(!p.active);
    for (unsigned i = 0; i < 10; ++i) p.advance(1200u + 100u * i, 8, 11, true);
    CHECK(p.active);
    CHECK(!p.advance(2450, 8, 11, true)); // exactly 350 ms, do not hold after a hitch
    CHECK(!p.active);
    CHECK(!p.advance(32000, 8, 11, true));
    CHECK(!p.active);
    p.reset();
    CHECK(!p.active && !p.holding(32010, 8, 11));
    // A second window has an independent phase.
    BackgroundPacer second;
    for (unsigned i = 0; i < 10; ++i) second.advance(32500u + 100u * i, 9, 11, true);
    CHECK(second.active && !p.active);
    second.reset();
    CHECK(!second.holding(33450, 9, 11));
    GameStep scene;
    CHECK(scene.next(0.2, 6) == 72 && scene.real == 12);
    // The trial's passive tick meter reconstructs the actual whole step from its carry.
    for (unsigned i = 1; i <= 80; ++i) {
        double whole = scene.next((45.0 + (i * 7u) % 45u) / 1000.0);
        double error = scene.smooth + scene.carry_before - scene.carry - whole;
        CHECK(error > -1e-8 && error < 1e-8);
    }
}
