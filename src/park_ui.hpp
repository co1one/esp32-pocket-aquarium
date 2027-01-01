// Included by scene.cpp after the tank drawing primitives.
namespace park {
struct ParkRect {
    int x, y, w, h;
    bool contains(int px, int py) const { return px >= x && px < x + w && py >= y && py < y + h; }
};
template <size_t N> static int hitButton(const ParkRect (&buttons)[N], int x, int y) {
    for (size_t i = 0; i < N; ++i) if (buttons[i].contains(x, y)) return int(i);
    return -1;
}
static constexpr ParkRect pauseButtons[] = {
    {10, 82, 145, 55}, {165, 82, 145, 55}, {10, 150, 145, 55}, {165, 150, 145, 55}};
static constexpr ParkRect replaceButtons[] = {
    {8, 163, 146, 45}, {166, 163, 146, 45}};
static constexpr ParkRect exitButtons[] = {
    {5, 158, 99, 49}, {110, 158, 99, 49}, {215, 158, 99, 49}};
static constexpr ParkRect resultButtons[] = {
    {5, 173, 99, 46}, {110, 173, 99, 46}, {215, 173, 99, 46}};
static constexpr ParkRect shopButtons[] = {
    {6, 55, 150, 44}, {164, 55, 150, 44}, {6, 106, 150, 44}, {164, 106, 150, 44}, {6, 157, 150, 44}, {164, 157, 150, 44}};
static constexpr ParkRect calibrationButtons[] = {
    {31, 148, 258, 40}};
static constexpr ParkRect feedbackButtons[] = {
    {70, 97, 180, 39}, {70, 108, 180, 36}, {43, 97, 234, 39}, {46, 97, 228, 39}};

static const char *const names[] = {"摇摇鱼食",   "迷宫逃生",   "鱼鱼接金币", "大鱼吃小鱼",
                                    "河豚保卫战", "海底抓娃娃", "鱼鱼记忆力", "水母平衡术"};
static const char *const tips[] = {"倾斜对准同色嘴  短按加速落食", "倾斜滚入金巢  躲红刺穿紫门",
                                   "左右接金币和宝箱  避开灰罐",   "吃小鱼长大  躲开红圈大鱼",
                                   "躲红圈  黄星护盾蓝珠减速",     "点按落爪  金色稀有粉色隐藏",
                                   "翻出相同鱼卡  注意剩余步数",   "逆流游进光环  累计停留秒数"};
static const int hero[] = {3, 17, 0, 1, 12, 16, 5, 14};
static const int prices[] = {8, 14, 18, 22, 28, 36};
static const char *const goods[] = {"粉嫩扇贝", "万能鱼食", "金色河豚", "紫夜海景", "小漂流瓶", "星光水母"};
static const char *const hidden[] = {"星光小水母", "樱花美西螈", "微笑小白鲸", "冰海叶海龙"};
static const int toyFish[] = {0, 3, 1, 5, 6, 9, 12, 17, 16, 19, 20, 21};
static const int cardFish[] = {0, 1, 2, 3, 6, 9, 12, 17};
static constexpr uint16_t ink = rgb(26, 54, 84), milk = rgb(255, 249, 222), mint = rgb(139, 238, 213),
                          gold = rgb(255, 210, 106), pink = rgb(255, 143, 139), sky = rgb(120, 205, 255);
static constexpr uint16_t flavor[] = {gold, pink, mint};
static const char *readOnlyHint(ParkLoadStatus st) {
    switch (st) {
    case ParkLoadStatus::UnsupportedVersion: return "高版本存档  仅可浏览";
    case ParkLoadStatus::Oversized: return "超大存档  已只读保护";
    case ParkLoadStatus::Corrupted: return "存档损坏  已只读保护";
    case ParkLoadStatus::ReadError: return "读取恢复中  只读保护";
    default: return "存档只读  仅可浏览";
    }
}
static int tile(int x, int y, int top, int h, int rows) {
    if (y < top || y >= top + h * rows) return -1;
    return (y - top) / h * 2 + (x >= 160);
}
void Park::touch(bool down, int x, int y, Scene &scene) {
    if (!down) {
        const bool canFeedDrop = held && !waitForRelease && page == Play && data.r.game == Feed &&
                                 feedTapCandidate && holdAge < .24f && data.r.fx <= 0;
        if (canFeedDrop) {
            data.r.hold = 0;
            data.r.vy = Round::FeedFastSpeed;
            playSound(SoundEvent::FlipWhoosh);
        }
        held = false;
        waitForRelease = false;
        steer = false;
        feedTapCandidate = false;
        holdAge = 0;
        return;
    }
    if (!active() || x < 0 || x >= W || y < 0 || y >= H) return;
    tx = x;
    ty = y;
    if (waitForRelease || held) {
        if (!waitForRelease && feedTapCandidate &&
            (std::abs(x - pressX) >= 14 || std::abs(y - pressY) >= 14))
            feedTapCandidate = false;
        return;
    }
    held = true;
    pressX = x;
    pressY = y;
    holdAge = 0;
    if (saveError) {
        if (y < 40 && x < 70) {
            clearNotice();
            page = Closed;
            armReleaseGuard();
        } else if (canRecoverByDroppingRound() && y >= 146 && y <= 194 && x >= 48 && x <= 272) {
            recoverInvalidRound();
        }
        return;
    }
    auto &r = data.r;
    if (page == Play) {
        if (saveReadOnly) {
            page = Lobby;
            armReleaseGuard();
            return;
        }
        if (y < 40) {
            if (x >= 248) {
                playSound(SoundEvent::TurntableTick);
                pause();
            }
            return;
        }
        steer = true;
        if (r.game == Pairs) tapCard(x, y);
        if (r.game == Claw && !r.claw) {
            r.claw = 1;
            playSound(SoundEvent::KeepyBoop);
        }
        feedTapCandidate = (r.game == Feed && r.fx <= 0);
        return;
    }
    if (y < 38 && x < 68) {
        clearNotice();
        playSound(SoundEvent::TurntableTick);
        if (page == Lobby)
            page = Closed;
        else if (page == Controls || page == Cabinet)
            page = back;
        else if (page == Pause)
            page = saveReadOnly ? Lobby : Exit;
        else if (page == Exit)
            page = saveReadOnly ? Lobby : Pause;
        else if (page == Result || page == Replace)
            page = Levels;
        else
            page = Lobby;
        armReleaseGuard();
        return;
    }
    if (notice > 0) {
        if (noticeKind == NoticeRecalibrated &&
            ((page == Pause && feedbackButtons[1].contains(x, y)) ||
             (page == Lobby && feedbackButtons[0].contains(x, y))))
            return;
        if (page == Lobby && (noticeKind == NoticeUnlockGames || noticeKind == NoticePartialRecovery) &&
            feedbackButtons[2].contains(x, y)) {
            clearNotice();
            armReleaseGuard();
            return;
        }
        if (noticeKind == NoticeReadOnly && feedbackButtons[3].contains(x, y)) {
            clearNotice();
            armReleaseGuard();
            return;
        }
    }
    int col = std::min(2, x / 107);
    switch (page) {
    case Lobby: {
        int id = tile(x, y, 39, 39, 4);
        if (id >= 0) {
            if (id < data.open()) {
                selected = id;
                clearNotice();
                page = Levels;
                playSound(SoundEvent::TurntableTick);
                armReleaseGuard();
            } else {
                showNotice(NoticeUnlockGames, 1.5f);
                playSound(SoundEvent::HuffPout);
            }
        } else if (y >= 197) {
            clearNotice();
            playSound(SoundEvent::TurntableTick);
            if (col == 0) page = Profile;
            if (col == 1) page = Shop;
            if (col == 2) {
                back = Lobby;
                page = Controls;
            }
            armReleaseGuard();
        } else if (y < 38 && x >= 230 && data.hasRound && !saveReadOnly) {
            selected = r.game;
            clearNotice();
            page = Pause;
            playSound(SoundEvent::TurntableTick);
            armReleaseGuard();
        } else if (y < 38 && x >= 220 && saveReadOnly) {
            showNotice(NoticeReadOnly, 1.6f);
            playSound(SoundEvent::HuffPout);
        }
        break;
    }
    case Levels: {
        int i = tile(x, y, 82, 37, 3);
        if (i >= 0 && i < data.available(selected)) {
            if (saveReadOnly) {
                showNotice(NoticeReadOnly, 1.5f);
                playSound(SoundEvent::HuffPout);
                break;
            }
            clearNotice();
            playSound(SoundEvent::TurntableTick);
            if (data.hasRound) {
                pending = i;
                page = Replace;
                armReleaseGuard();
            } else
                start(selected, i);
        } else if (y >= 196) {
            if (selected == Claw) {
                back = Levels;
                clearNotice();
                page = Cabinet;
                playSound(SoundEvent::TurntableTick);
                armReleaseGuard();
            } else if (selected == Guard) {
                if (saveReadOnly) {
                    showNotice(NoticeReadOnly, 1.5f);
                    playSound(SoundEvent::HuffPout);
                    break;
                }
                int skins = 1 + int(bool(data.owned & 4 || data.completed[Guard] & 2)) +
                            int(bool(data.completed[Guard] & 32));
                if (skins > 1) {
                    data.skin = (data.skin + 1) % skins;
                    playSound(SoundEvent::TurntableTick);
                    mark();
                }
            }
        }
        break;
    }
    case Replace:
        if (saveReadOnly) {
            page = Levels;
            armReleaseGuard();
            break;
        }
        if ((col = hitButton(replaceButtons, x, y)) >= 0) {
            clearNotice();
            if (col == 0) {
                selected = r.game;
                page = Pause;
                armReleaseGuard();
            } else {
                if (data.hasRound) data.streak = 0;
                start(selected, pending);
            }
        }
        break;
    case Pause:
        if (saveReadOnly) {
            page = Lobby;
            armReleaseGuard();
            break;
        }
        col = hitButton(pauseButtons, x, y);
        if (col == 0 || col == 1) {
            clearNotice();
            if (col == 0)
                resume();
            else {
                if (data.hasRound) data.streak = 0;
                start(r.game, r.level);
            }
        } else if (col >= 2) {
            clearNotice();
            if (col == 2) {
                back = Pause;
                page = Controls;
            } else
                page = Exit;
            armReleaseGuard();
        }
        break;
    case Exit:
        if (saveReadOnly) {
            page = Lobby;
            armReleaseGuard();
            break;
        }
        if ((col = hitButton(exitButtons, x, y)) >= 0) {
            clearNotice();
            if (col == 2) {
                page = Pause;
                armReleaseGuard();
                break;
            }
            if (col == 1) {
                data.hasRound = 0;
                data.streak = 0;
            }
            mark();
            page = Lobby;
            armReleaseGuard();
        }
        break;
    case Result:
        if ((col = hitButton(resultButtons, x, y)) >= 0) {
            clearNotice();
            if (col == 0) {
                page = Lobby;
                armReleaseGuard();
            } else if (saveReadOnly) {
                showNotice(NoticeReadOnly, 1.5f);
            } else if (col == 1)
                start(r.game, r.level);
            else if (won && r.level + 1 < Stages)
                start(r.game, r.level + 1);
            else {
                page = Levels;
                armReleaseGuard();
            }
        }
        break;
    case Profile:
        if (y >= 193) {
            back = Profile;
            clearNotice();
            page = Cabinet;
            armReleaseGuard();
        }
        break;
    case Controls:
        if (y >= 66 && y < 121) {
            if (saveReadOnly) {
                showNotice(NoticeReadOnly, 1.5f);
                break;
            }
            if (data.sensitivity != uint8_t(col)) {
                data.sensitivity = col;
                playSound(SoundEvent::TurntableTick);
                mark(true);
            }
        }
        if (calibrationButtons[0].contains(x, y)) {
            if (saveReadOnly) {
                showNotice(NoticeReadOnly, 1.5f);
                playSound(SoundEvent::HuffPout);
                break;
            }
            tilt.reset();
            showNotice(NoticeRecalibrated, 1.4f);
            playSound(SoundEvent::ChimeBell);
            page = back;
            armReleaseGuard();
        }
        break;
    case Shop: {
        int i = hitButton(shopButtons, x, y);
        if (i < 0) break;
        if (saveReadOnly) {
            showNotice(NoticeReadOnly, 1.5f);
            break;
        }
        bool changed = false;
        if (!(data.owned & (1 << i))) {
            if ((i == 0 && scene.isCharmUnlocked(1)) || (i == 4 && scene.isCharmUnlocked(3)) ||
                (i == 5 && ((data.fish & 1) || scene.isUnlocked(14))) ||
                (i == 2 && (data.completed[Guard] & 2))) {
                data.owned |= 1 << i;
                changed = true;
            } else if (data.pearls() < prices[i]) {
                showNotice(NoticeLowPearls, 1.5f);
                playSound(SoundEvent::HuffPout);
                break;
            } else {
                data.spent += prices[i];
                data.owned |= 1 << i;
                changed = true;
            }
        }
        if (i == 2 && data.skin == 0) {
            data.skin = 1;
            changed = true;
        }
        if (i == 5 && !(data.fish & 1)) {
            data.fish |= 1;
            changed = true;
        }
        if (i == 0 || i == 4) {
            unsigned charmIdx = i ? 3u : 1u;
            if (!scene.isCharmEquipped(charmIdx)) {
                equipAfterSave = charmIdx;
                changed = true;
            }
        }
        if (changed) {
            playSound(SoundEvent::LuckyPearl);
            mark();
        }
        break;
    }
    default:
        break;
    }
}
static int utf8Step(const char *s) {
    if (uint8_t(*s) < 128) return 1;
    return (s[1] && s[2]) ? 3 : 1;
}
static int width(const char *s) {
    int w = 0;
    while (*s) {
        int n = utf8Step(s);
        w += n == 1 ? 8 : 14;
        s += n;
    }
    return w;
}
static const Glyph *findGlyph(const char *s, int n) {
    constexpr size_t N = sizeof(font) / sizeof(font[0]);
    size_t lo = 0, hi = N;
    while (lo < hi) {
        size_t mid = lo + (hi - lo) / 2;
        int cmp = std::strncmp(font[mid].key, s, size_t(n));
        if (cmp == 0 && font[mid].key[n] != '\0') cmp = 1;
        if (cmp < 0)
            lo = mid + 1;
        else
            hi = mid;
    }
    if (lo < N && std::strncmp(font[lo].key, s, size_t(n)) == 0 && font[lo].key[n] == '\0') return &font[lo];
    return nullptr;
}
static void label(uint16_t *p, int cx, int y, const char *s, uint16_t c) {
    int x = cx - width(s) / 2;
    while (*s) {
        int n = utf8Step(s);
        if (const Glyph *g = findGlyph(s, n)) {
            for (int j = 0; j < 16; j++) {
                int py = y + j;
                if (unsigned(py) >= unsigned(H)) continue;
                uint16_t bitsRow = g->row[j];
                if (!bitsRow) continue;
                uint16_t *dst = p + py * W;
                for (int i = 0; i < 14; i++) {
                    if (bitsRow & (1u << i)) {
                        int px = x + i;
                        if (unsigned(px) < unsigned(W)) dst[px] = c;
                    }
                }
            }
        }
        x += n == 1 ? 8 : 14;
        s += n;
    }
}
static void pill(uint16_t *p, int x, int y, int w, int h, const char *s, uint16_t color = milk) {
    roundedCard(p, x, y + 2, w, h, 8, ink);
    roundedCard(p, x, y, w, h, 8, color);
    label(p, x + w / 2, y + (h - 16) / 2, s, ink);
}
static void ring(uint16_t *p, int cx, int cy, int r, uint16_t c) {
    if (r <= 0) return;
    auto plot = [&](int x, int y) {
        if (unsigned(x) < unsigned(W) && unsigned(y) < unsigned(H)) p[y * W + x] = c;
    };
    int x = r, y = 0, err = 1 - r;
    while (x >= y) {
        plot(cx + x, cy + y);
        plot(cx + y, cy + x);
        plot(cx - y, cy + x);
        plot(cx - x, cy + y);
        plot(cx - x, cy - y);
        plot(cx - y, cy - x);
        plot(cx + y, cy - x);
        plot(cx + x, cy - y);
        ++y;
        if (err < 0)
            err += 2 * y + 1;
        else {
            --x;
            err += 2 * (y - x) + 1;
        }
    }
}
static void star(uint16_t *p, int x, int y, uint16_t c) {
    for (int i = 0; i < 5; i++) {
        float a = 1.25664f * i;
        triangle(p, {x + int(10 * sinf(a)), y - int(10 * cosf(a))},
                 {x + int(5 * sinf(a - 1.1f)), y - int(5 * cosf(a - 1.1f))},
                 {x + int(5 * sinf(a + 1.1f)), y - int(5 * cosf(a + 1.1f))}, c);
    }
    ellipse(p, x - 1, y - 2, 2, 1, milk);
}
static void toy(uint16_t *p, int id, int x, int y, float t) {
    if (id == 4)
        star(p, x, y, gold);
    else if (id == 5) {
        ellipse(p, x, y, 12, 8, pink);
        for (int j = -2; j <= 2; j++)
            line(p, x, y + 6, x + j * 4, y - 5, milk);
    } else if (id >= 0 && id < 12)
        drawFish(p, toyFish[id], x, y, 1, .46f, t, false);
}
static void field(uint16_t *p, const Save &d, float t, bool input, float imuFailHint) {
    const auto &r = d.r;
    int x = int(r.x), y = int(r.y), l = r.level;
    auto fish = [&](int sp, int xx, int yy, float scale, int dir = 1, float puff = 0.f) {
        drawFish(p, sp, xx, yy, dir, scale, t * 2, false, puff);
    };
    if (r.game == Feed) {
        if (l >= 3) pill(p, r.barrierX() - 17, 127, 34, 9, "", pink);
        for (int i = 0; i < r.count(); i++) {
            int xx = int(r.a[i].x);
            bool happy = r.fx > 0 && r.last == i;
            if (r.fx > 0 && (r.last == -2 || r.last == -3)) xx += int(6 * sinf(t * 40));
            ellipse(p, xx, 171, 6, 6, flavor[i]);
            ellipse(p, xx - 1, 169, 2, 2, milk);
            int yy = 201;
            if (happy) {
                for (int j = 0; j < 3; j++)
                    ring(p, xx + 9 * j - 8, 133 + int(r.fx * 60) - 7 * j, 3 + j, milk);
                yy -= int(10 * sinf(r.fx * 6));
                if (i == 2) xx += int(12 * cosf(r.fx * 12));
            }
            fish(i == 2 ? 12
                 : i    ? 3
                        : 0,
                 xx, yy, happy ? .94f : .74f, happy && r.fx > .24f ? -1 : 1, happy ? 1 : 0);
        }
        if (r.combo >= 2) {
            char combo[20];
            snprintf(combo, sizeof combo, "连喂%d", r.combo);
            label(p, 38, 48, combo, gold);
        }
        if (r.fx > 0 && r.last == -2) label(p, 160, 85, "换个口味", pink);
        if (r.fx > 0 && r.last == -3) label(p, 160, 85, "差一点", pink);
        if (r.fx > 0 && r.last == 2) star(p, int(r.a[2].x) - 24, 152, gold);
        if (!r.fx) {
            ellipse(p, x, y, 8, 8, ink);
            ellipse(p, x, y, 6, 6, flavor[r.food]);
            ellipse(p, x - 2, y - 2, 2, 2, milk);
            if (d.owned & 2) ring(p, x, y, 10, milk);
        }
    } else if (r.game == Maze) {
        for (int i = 0; i < r.walls(); i++) {
            int xx = r.wallX(i), lo = r.lower(i) ? 40 : r.gateY(i) + 9,
                hi = r.lower(i) ? r.gateY(i) - 9 : 239;
            roundedCard(p, xx - 6, lo, 12, hi - lo, 5, ink);
            roundedCard(p, xx - 4, lo + 2, 7, hi - lo - 4, 3, mint);
        }
        if (l >= 2) star(p, r.starX(), r.starY(), pink);
        if (l >= 3) {
            line(p, 208, 128, r.kelpX(), r.kelpY(), mint);
            star(p, r.kelpX(), r.kelpY(), pink);
        }
        if (l >= 4)
            for (int j = 0; j < 2; j++)
                ring(p, j ? 224 : 94, j ? 62 : 142, 14, 0xd41f);
        if (l == 5 && !r.hold) {
            rect(p, 265, 40, 4, 200, pink);
            star(p, 221, 199, gold);
        }
        ring(p, 295, 134, 16, gold);
        ellipse(p, 295, 142, 14, 5, gold);
        if (r.t < .9f) {
            fish(3, 24, 88, .58f);
            fish(5, 64, 102, .58f, -1);
            y = 98 + int(r.t * 33);
        }
        ellipse(p, x, y, 8, 9, r.shield ? pink : milk);
        ellipse(p, x + 2, y, 4, 4, gold);
        ellipse(p, x - 2, y - 4, 2, 2, sky);
    } else if (r.game == Pairs) {
        int w = 320 / r.columns(), h = 192 / r.rows();
        for (int i = 0; i < r.target() * 2; i++) {
            int xx = i % r.columns() * w, yy = 42 + i / r.columns() * h;
            if (r.matched & (1 << i)) {
                star(p, xx + w / 2, yy + h / 2, mint);
                continue;
            }
            bool face = i == r.first || i == r.second;
            pill(p, xx + 4, yy + 3, w - 8, h - 9, face ? "" : "?", face ? milk : sky);
            if (face) fish(cardFish[r.cards[i]], xx + w / 2, yy + h / 2, .62f);
        }
    } else if (r.game == Claw) {
        for (int i = 0; i < 6; i++) {
            const auto &a = r.a[i];
            int xx = r.item == i ? x : int(a.x), yy = r.item == i ? y + 14 : int(a.y);
            ring(p, xx, yy, 20, a.kind >= 10 ? pink : a.kind >= 6 ? gold : sky);
            toy(p, a.kind, xx, yy, t);
        }
        rect(p, x - 2, 36, 4, y - 36, milk);
        ellipse(p, x, y, 7, 6, gold);
        for (int i : {-1, 1}) {
            int arm = r.claw == 2 ? 12 : 19;
            line(p, x, y, x + i * arm, y + 12, milk);
            line(p, x + i * arm, y + 12, x + i * (arm - 5), y + 23, milk);
        }
        label(p, 160, 222, r.fx ? "已收藏" : "点按落爪", milk);
    } else if (r.game == Balance) {
        ring(p, int(r.nestX()), int(r.nestY()), 37 - 2 * l, gold);
        ring(p, int(r.nestX()), int(r.nestY()), 40 - 2 * l, mint);
        fish(14, x, y, .69f);
    } else {
        for (int i = 0; i < r.count(); i++) {
            auto &a = r.a[i];
            int xx = int(a.x), yy = int(a.y), k = a.kind;
            if (yy < 43 || xx < -24 || xx >= 344) continue;
            if (r.game == Coins) {
                if (!k) {
                    rect(p, xx - 6, yy - 7, 13, 16, ink);
                    rect(p, xx - 8, yy - 8, 17, 3, sky);
                    label(p, xx, yy - 7, "X", pink);
                } else if (k == 9) {
                    rect(p, xx - 10, yy - 8, 21, 17, gold);
                    rect(p, xx - 10, yy, 21, 3, ink);
                    ellipse(p, xx, yy, 3, 3, pink);
                } else if (k == 8)
                    star(p, xx, yy, gold);
                else {
                    ellipse(p, xx, yy, 8, 8, k >= 6 ? milk : gold);
                    ring(p, xx, yy, 5, k >= 6 ? sky : 0xd3a4);
                }
            } else if (r.game == Grow) {
                bool big = k == 2 || (k == 1 && r.score < 2);
                fish(k == 2 ? 1 : k == 1 ? 3 : 5, xx, yy, k == 2 ? 1.04f : k ? .56f : .36f, a.v < 0 ? -1 : 1);
                if (big) ring(p, xx, yy, 22, pink);
            } else if (k == 3)
                star(p, xx, yy, gold);
            else if (k == 4) {
                ellipse(p, xx, yy, 8, 8, sky);
                label(p, xx, yy - 8, "S", ink);
            } else {
                ring(p, xx, yy, 17, pink);
                if (k == 0) {
                    triangle(p, {xx - 15, yy + 6}, {xx + 15, yy + 6}, {xx, yy - 12}, sky);
                    ellipse(p, xx, yy, 15, 6, sky);
                    ellipse(p, xx + (a.v > 0 ? 8 : -8), yy - 2, 2, 2, ink);
                } else if (k == 1)
                    fish(14, xx, yy, .51f);
                else
                    for (int j = -9; j < 11; j += 6) {
                        line(p, xx + j, yy - 10, xx + j, yy + 10, milk);
                        line(p, xx - 10, yy + j, xx + 10, yy + j, milk);
                    }
            }
        }
        if (r.game == Coins && r.fx > 0 && r.last == 5) label(p, x, y - 36, "+5", gold);
        if (r.shield > 0) ring(p, x, y, 22, mint);
        if (r.slow > 0) ring(p, x, y, 25, sky);
        int sp = r.game == Guard ? (d.skin == 2 ? 6 : d.skin == 1 ? 12 : 13) : hero[r.game];
        fish(sp, x, y, r.game == Grow ? .49f + .054f * r.score : .68f, r.vx < 0 ? -1 : 1, r.fx > 0 ? 1 : 0);
    }
    if (!input && r.game != Claw && r.game != Pairs && (r.t < 2 || imuFailHint > 0.f))
        label(p, 160, 53, "按住目标移动", milk);
}
void Park::draw(uint16_t *p, const Scene &s) const {
    const auto &r = data.r;
    char b[96];
    float t = clock;
    for (int y = 0; y < 240; y++)
        span(p, y, 0, 320,
             (data.owned & 8) ? rgb(94 - y / 5, 100 - y / 4, 172 - y / 4)
                              : rgb(38 - y / 12, 158 - y / 3, 175 - y / 4));
    for (int i = 0; i < 14; i++)
        ring(p, i * 83 % 320, 239 - (int(t * 11) + i * 43) % 243, 2 + i % 4, 0x54b5);
    for (int i = 0; i < 19; i++)
        ellipse(p, i * 18, 243, 19, 9 + i * 5 % 9, 0x1aee);
    auto text = [&](int x, int y, const char *msg, uint16_t color = milk) { label(p, x, y, msg, color); };
    auto button = [&](int x, int y, int w, int h, const char *msg, uint16_t c = milk) {
        pill(p, x, y, w, h, msg, c);
    };
    auto drawButton = [&](ParkRect box, const char *msg, uint16_t color = milk) {
        button(box.x, box.y, box.w, box.h, msg, color);
    };
    auto small = [&](int sp, int x, int y) { drawFish(p, sp, x, y, 1, .54f, t, false); };
    if (page == Play) {
        field(p, data, t, imu, imuFailHint);
        rect(p, 0, 0, 320, 38, ink);
        snprintf(b, sizeof b, "第%d关  %d/%d", r.level + 1, r.score, r.target());
        text(57, 11, b);
        const int remSec = std::max(0, r.seconds() - int(r.t));
        if (r.game == Pairs)
            snprintf(b, sizeof b, "余%d步", std::max(0, r.moveCap() - r.moves));
        else if (r.game == Claw || r.game == Balance)
            snprintf(b, sizeof b, "余%d秒", remSec);
        else
            snprintf(b, sizeof b, "%ds  命%d", remSec, r.hp);
        text(175, 11, b, gold);
        button(251, 4, 64, 28, "暂停", mint);
    } else {
        rect(p, 0, 0, 320, 36, ink);
        button(5, 4, 57, 26, page == Lobby ? "鱼缸" : "返回");
        const char *title = page == Lobby      ? "海底游乐园"
                            : page == Levels   ? names[selected]
                            : page == Profile  ? "游戏档案"
                            : page == Controls ? "倾斜设置"
                            : page == Shop     ? "珍珠小铺"
                            : page == Cabinet  ? "收藏柜"
                            : page == Pause    ? "已暂停"
                            : page == Result   ? (won ? "过关啦" : "再试一次")
                                               : "保留本局";
        text(saveReadOnly ? 142 : 146, 10, title);
        if (saveReadOnly)
            button(226, 4, 89, 26, "只读保护", pink);
        else if (page == Lobby && data.hasRound)
            button(231, 4, 84, 26, "继续本局", gold);
        else {
            snprintf(b, sizeof b, "珍珠%d", data.pearls());
            text(268, 10, b, gold);
        }
        if (page == Lobby) {
            for (int i = 0; i < Games; i++) {
                int x = 5 + 158 * (i % 2), y = 40 + i / 2 * 39;
                bool open = i < data.open();
                button(x, y, 152, 34, "",
                       open ? (dailyAvailable() && daily() == i && !saveReadOnly ? gold : milk) : 0x9d77);
                small(hero[i], x + 21, y + 17);
                if (open) {
                    text(x + 78, y + 9, names[i], ink);
                    snprintf(b, sizeof b, "%d/6", bits(data.completed[i]));
                    text(x + 134, y + 9, b, ink);
                } else {
                    snprintf(b, sizeof b, "再过%d关", i - 2 - data.cleared());
                    text(x + 90, y + 9, b, ink);
                }
            }
            button(5, 199, 99, 35, "档案", mint);
            button(110, 199, 99, 35, "珍珠小铺", gold);
            button(215, 199, 99, 35, "设置", sky);
            if (notice > 0 && noticeKind == NoticeUnlockGames)
                drawButton(feedbackButtons[2], "首通新关解锁更多游戏", gold);
            else if (notice > 0 && noticeKind == NoticeRecalibrated)
                drawButton(feedbackButtons[0], "继续时自动归中", mint);
            else if (notice > 0 && noticeKind == NoticePartialRecovery)
                drawButton(feedbackButtons[2], "档案已恢复  旧局已跳过", mint);
        } else if (page == Levels) {
            text(160, 42, tips[selected]);
            text(160, 62,
                 saveReadOnly                            ? readOnlyHint(loadStatus)
                 : dailyAvailable() && daily() == selected ? "每日挑战  过关加5珍珠"
                 : selected == Claw                      ? "集齐6种解锁白鲸和挂饰"
                 : selected == Maze                      ? "第3关孵化  解锁图鉴"
                                                         : "第3关解锁图鉴",
                 saveReadOnly ? pink : gold);
            for (int i = 0; i < Stages; i++) {
                int best = data.best[selected][i];
                bool open = i < data.available(selected);
                if (!open)
                    snprintf(b, sizeof b, "未开放");
                else if (!best)
                    snprintf(b, sizeof b, saveReadOnly ? "第%d关" : "第%d关  开始", i + 1);
                else if (selected == Maze || selected == Guard)
                    snprintf(b, sizeof b, "%d关 %d.%ds", i + 1, best / 10, best % 10);
                else
                    snprintf(b, sizeof b, "%d关 %d%s", i + 1, best, selected == Pairs ? "步" : "分");
                button(6 + (i % 2) * 158, 82 + i / 2 * 37, 150, 32, b,
                       (!open || saveReadOnly)               ? 0x9d77
                       : data.completed[selected] & (1 << i) ? mint
                                                             : milk);
            }
            if (selected == Claw)
                button(40, 197, 240, 34, "收藏柜与抓取记录");
            else if (selected == Guard) {
                snprintf(b, sizeof b, "换外观  %s  末关解锁隐藏",
                         data.skin == 2 ? "斑点"
                         : data.skin    ? "金色"
                                        : "珊瑚");
                button(15, 197, 290, 34, b, saveReadOnly ? 0x9d77 : milk);
            } else
                text(160, 209,
                     saveReadOnly                                  ? readOnlyHint(loadStatus)
                     : selected == Maze && data.available(Maze) == 6 ? "末关踩亮黄星开门"
                     : selected == Feed                            ? "金粉绿依次配对  拖动也能玩"
                     : selected == Pairs                           ? "每次翻两张算一步"
                                                                   : "倾斜或按住目标移动");
        } else if (page == Pause) {
            text(160, 50, names[r.game]);
            drawButton(pauseButtons[0], "继续", mint);
            drawButton(pauseButtons[1], "重新开始");
            drawButton(pauseButtons[2], "倾斜设置", sky);
            drawButton(pauseButtons[3], "退出", gold);
            if (notice > 0 && noticeKind == NoticeRecalibrated)
                drawButton(feedbackButtons[1], "继续时自动归中", mint);
        } else if (page == Exit || page == Replace) {
            text(160, 78, page == Exit ? "退出前保存本局吗" : "开始新关将替换上次存档");
            text(160, 109, "已结算的奖励和收藏会保留", gold);
            if (page == Exit) {
                drawButton(exitButtons[0], "保存退出", mint);
                drawButton(exitButtons[1], "放弃本局", pink);
                drawButton(exitButtons[2], "取消");
            } else {
                drawButton(replaceButtons[0], "继续旧局");
                drawButton(replaceButtons[1], "开始新关", gold);
            }
        } else if (page == Result) {
            small(hero[r.game], 60, 68);
            snprintf(b, sizeof b, "%s  第%d关", names[r.game], r.level + 1);
            text(183, 58, b);
            const int tenths = std::max(0, int(r.t * 10));
            snprintf(b, sizeof b, "%d/%d   %d.%ds   珍珠+%d", r.score, r.target(), tenths / 10,
                     tenths % 10, reward);
            text(160, 94, b, gold);
            if (newFish >= 0) {
                small(speciesForHiddenSlot(newFish), 56, 134);
                snprintf(b, sizeof b, "%s  %s", r.game == Maze ? "孵化" : "图鉴", hidden[newFish]);
                text(181, 126, b);
            } else if (unlockBanner == BannerPinkFood || unlockBanner == BannerGreenFood)
                text(160, 128, unlockBanner == BannerPinkFood ? "解锁粉色鱼食" : "解锁绿色鱼食", mint);
            else if (unlockBanner == BannerGoldPuffer || unlockBanner == BannerSpottedPuffer)
                text(160, 128, unlockBanner == BannerGoldPuffer ? "金色河豚已解锁" : "隐藏斑点河豚已解锁", mint);
            else
                text(160, 128,
                     goalDaily ? "每日挑战完成"
                     : won     ? "连续三关加3珍珠"
                               : "试试暂停后重新校准",
                     mint);
            drawButton(resultButtons[0], "乐园");
            drawButton(resultButtons[1], "再玩一次", sky);
            drawButton(resultButtons[2], won && r.level + 1 < Stages ? "下一关" : "选关", gold);
        } else if (page == Profile) {
            snprintf(b, sizeof b, "游戏%d/8  过关%d/48  图鉴%d/22", data.open(), data.cleared(),
                     18 + bits(s.unlockedHidden));
            text(160, 40, b);
            snprintf(b, sizeof b, "珍珠%u 金币%u 连喂%d 配对%u", unsigned(data.earned),
                     unsigned(data.coins), data.combo, unsigned(data.pairWins));
            text(160, 59, b, gold);
            for (int i = 0; i < Games; i++) {
                int v = 0;
                for (int n : data.best[i])
                    if (n && (!v || (i == Pairs || i == Maze ? n < v : n > v))) v = n;
                int x = 79 + (i % 2) * 160, y = 81 + i / 2 * 21;
                if (i == Maze || i == Guard)
                    snprintf(b, sizeof b, "%s %d.%ds", names[i], v / 10, v % 10);
                else
                    snprintf(b, sizeof b, "%s %d", names[i], v);
                text(x, y, b);
            }
            const char *ach[] = {"连喂5", "金币50", "收藏6", "过关24"};
            for (int i = 0; i < 4; i++)
                button(4 + 79 * i, 166, 75, 25, ach[i], data.ach & (1 << i) ? gold : 0x9d77);
            button(35, 198, 250, 34, "收藏柜与抓取记录", mint);
        } else if (page == Cabinet) {
            for (int i = 0; i < 12; i++) {
                int x = 7 + i % 6 * 51, y = 44 + i / 6 * 57;
                bool have = data.toys & (1 << i);
                button(x, y, 48, 51, "", i < 6 ? milk : i < 10 ? gold : pink);
                if (have)
                    toy(p, i, x + 24, y + 19, t);
                else if (i == 4)
                    star(p, x + 24, y + 18, ink);
                else if (i == 5)
                    ellipse(p, x + 24, y + 18, 12, 8, ink);
                else {
                    ellipse(p, x + 23, y + 18, 12, 7, ink);
                    triangle(p, {x + 13, y + 18}, {x + 7, y + 11}, {x + 7, y + 24}, ink);
                }
                snprintf(b, sizeof b, "%02d", i + 1);
                text(x + 24, y + 31, b, ink);
            }
            snprintf(b, sizeof b, "收藏%d/12  最近抓取", bits(data.toys));
            text(160, 162, b);
            for (int i = 0; i < 6; i++)
                if (data.recent[i]) {
                    toy(p, data.recent[i] - 1, 32 + 51 * i, 200, t);
                    snprintf(b, sizeof b, "%02d", data.recent[i]);
                    text(32 + 51 * i, 216, b);
                }
        } else if (page == Shop) {
            for (int i = 0; i < 6; i++) {
                bool got = (data.owned & (1 << i)) || (i == 0 && s.isCharmUnlocked(1)) ||
                           (i == 4 && s.isCharmUnlocked(3)) || (i == 2 && (data.completed[Guard] & 2)) ||
                           (i == 5 && ((data.fish & 1) || s.isUnlocked(14)));
                if (got)
                    snprintf(b, sizeof b, "%s 已有", goods[i]);
                else
                    snprintf(b, sizeof b, "%s %d", goods[i], prices[i]);
                drawButton(shopButtons[i], b,
                       got ? mint : (saveReadOnly ? 0x9d77 : milk));
            }
            text(160, 213,
                 saveReadOnly ? readOnlyHint(loadStatus)
                 : (notice > 0 && noticeKind == NoticeLowPearls) ? "珍珠不足"
                                                                 : "点按兑换  海景用于乐园",
                 saveReadOnly ? pink : gold);
        } else if (page == Controls) {
            text(160, 44, "倾斜灵敏度");
            button(6, 70, 98, 44, "柔和", data.sensitivity == 0 ? gold : (saveReadOnly ? 0x9d77 : milk));
            button(111, 70, 98, 44, "标准", data.sensitivity == 1 ? gold : (saveReadOnly ? 0x9d77 : milk));
            button(216, 70, 98, 44, "灵敏", data.sensitivity == 2 ? gold : (saveReadOnly ? 0x9d77 : milk));
            text(160, 122, "保持舒适角度  继续时自动归中");
            drawButton(calibrationButtons[0], "重新校准", saveReadOnly ? 0x9d77 : mint);
            text(160, 204, saveReadOnly ? readOnlyHint(loadStatus) : "不便倾斜时按住目标移动",
                 saveReadOnly ? pink : milk);
        }
    }
    if (s.pomodoroDoneBannerActive())
        pill(p, 52, 42, 216, 28, "专注时间到  休息一下", gold);
    else if (s.hydratePromptActive())
        pill(p, 84, 42, 152, 28, "记得喝口水", sky);
    if (notice > 0 && noticeKind == NoticeReadOnly)
        drawButton(feedbackButtons[3], readOnlyHint(loadStatus), pink);
    if (saveError) {
        if (page == Play) button(5, 4, 57, 26, "鱼缸");
        if (canRecoverByDroppingRound()) {
            roundedCard(p, 12, 62, 296, 138, 10, ink);
            pill(p, 20, 70, 280, 38, "当前局面异常  无法保存", pink);
            label(p, 160, 118, "放弃本局可保留全部档案", gold);
            pill(p, 50, 148, 220, 42, "放弃本局  保留档案", mint);
        } else if (lastSaveError == ParkSaveError::BufferTooSmall) {
            pill(p, 10, 95, 300, 48, "当前版本无法保存  回鱼缸", pink);
        } else if (lastSaveError == ParkSaveError::EncodeInvalid) {
            roundedCard(p, 12, 74, 296, 94, 10, ink);
            pill(p, 20, 82, 280, 40, "档案异常已保护  回鱼缸", pink);
            label(p, 160, 136, "旧档已保留  请重启恢复", gold);
        } else {
            pill(p, 10, 95, 300, 48, "存档重试中  左上角回鱼缸", pink);
        }
    }
}
} // namespace park
