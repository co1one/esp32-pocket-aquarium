#include "../src/park.h"
#include <cassert>
#include <cstdio>
using namespace aquarium;
using namespace aquarium::park;

static void claim(Park &p, uint32_t date, bool network, bool expected) {
    p.setDate(date, network);
    p.start(p.daily(), 0);
    p.finish(true);
    assert(p.goalDaily == expected);
    uint8_t bytes[IdleEncodedSaveBytes]{};
    const auto n = encodeSave(p.data, bytes, sizeof bytes);
    assert(n == sizeof bytes);
    Save restored{};
    assert(decodeSave(bytes, n, &restored));
    for (int i = 0; i < 2; ++i) assert(restored.isolated[i] == p.data.isolated[i]);
    p = Park{};
    p.data = restored;
}

int main() {
    Park p;
    claim(p, 20260101, true, true);
    claim(p, 20260501, false, true);
    claim(p, 20260901, false, true);
    claim(p, 20261201, false, true);
    claim(p, 20260102, true, true);
    claim(p, 20260501, true, false);
    claim(p, 20260901, true, false);
    claim(p, 20261201, true, false);

    p = Park{};
    claim(p, 20260101, false, true);
    claim(p, 20260501, false, true);
    claim(p, 20260901, false, true);
    claim(p, 20260102, true, true);
    claim(p, 20260103, false, true);
    claim(p, 20260430, true, true);
    claim(p, 20260501, true, false);

    // Old saves can contain genuine multi-day intervals. Retain both ends on transfer.
    p = Park{};
    claim(p, 20260101, true, true);
    claim(p, 20260501, false, true);
    claim(p, 20260502, false, true);
    claim(p, 20260901, false, true);
    claim(p, 20260102, true, true);
    claim(p, 20260501, true, false);
    claim(p, 20260502, true, false);

    // Both sparse slots survive an active round, including the second packed minimum.
    p = Park{};
    for (auto date : {20260101u, 20260501u, 20260901u, 20261201u}) claim(p, date, false, true);
    assert(p.data.isolated[0] && p.data.isolated[1]);
    p.start(Coins, 0);
    p.pause();
    uint8_t wire[MaxEncodedSaveBytes]{};
    const auto length = encodeSave(p.data, wire, sizeof wire);
    Save copy{};
    assert(length > IdleEncodedSaveBytes && wire[4] == 7);
    assert(decodeSave(wire, length, &copy) && copy.hasRound);
    assert(copy.hasIsolated(dateCodeToJdn(20260501)) && copy.hasIsolated(dateCodeToJdn(20260901)));
    wire[length - 1] ^= 1;
    assert(!decodeSave(wire, length, &copy));

    Scene scene(88);
    p = Park{};
    auto tap = [&](int x, int y) {
        p.touch(true, x, y, scene);
        p.touch(false, x, y, scene);
    };
    p.start(Coins, 0);
    p.tick(.09f);
    p.pause();
    tap(230, 176);
    tap(159, 231);
    tap(109, 170);
    assert(p.page == Exit && p.data.hasRound);
    tap(250, 180);
    tap(70, 170);
    tap(140, 160);
    assert(p.page == Pause && p.noticeKind == NoticeRecalibrated);
    tap(200, 120);
    assert(p.page == Pause && p.data.r.t > 0);
    p.page = Shop;
    p.data.earned = 100;
    tap(160, 75);
    tap(50, 100);
    assert(!p.data.owned && !p.data.spent);
    p.page = Replace;
    tap(220, 225);
    assert(p.page == Replace && p.data.hasRound && p.data.r.t > 0);
    p.page = Pause;
    p.resume();
    p.sensor(0, 0, 1, 0, .02f, true);
    for (int i = 0; i < 20; ++i) p.sensor(.3f, 0, -.954f, 60, .06f, true);
    assert(!p.tilt.ready && !p.imu);
    for (int i = 0; i < 10; ++i) p.sensor(i % 2 ? .3f : -.3f, 0, .954f, 0, .02f, true);
    assert(!p.tilt.ready);
    p.sensor(0, 0, 1, 0, .02f, false);
    for (int i = 0; i < 4; ++i) p.sensor(0, 0, 1, 0, .02f, true);
    assert(!p.tilt.ready);
    p.sensor(0, 0, 1, 0, .02f, true);
    assert(p.tilt.ready && p.imu);
    puts("PASS round 8 daily claims, touch bounds and stable calibration");
}
