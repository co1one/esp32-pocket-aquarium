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
static const char *const shopDesc[] = {"粉嫩扇贝：鱼缸贝壳挂饰",     "万能鱼食：点按切换万能或原味",
                                       "金色河豚：点按切换河豚外观", "紫夜海景：点按切紫夜或蓝海",
                                       "小漂流瓶：鱼缸漂流瓶挂饰",   "星光水母：解锁隐藏星光水母"};
static const char *const failTips[] = {"看准箭头短按加速落食",     "慢速微倾贴墙更稳",
                                       "先躲灰罐再追宝箱",         "先吃小鱼满2分再吃中鱼",
                                       "善用黄星护盾和蓝珠减速",   "对准下方阴影再点按落爪",
                                       "记住翻过的鱼卡位置",       "逆着水流方向稳住光环"};
static const char *const toyNames[] = {"金鱼",     "小丑鱼",     "蓝倒吊",     "孔雀鱼",
                                       "金色海星", "粉嫩扇贝",   "金斑河豚",   "小绿海龟",
                                       "珊瑚章鱼", "红白丹顶鲤", "微笑小白鲸", "冰海叶海龙"};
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
                                 feedTapCandidate && holdAge < .20f && data.r.fx <= 0 &&
                                 data.r.vy < Round::FeedFastSpeed;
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
            (std::abs(x - pressX) >= 10 || std::abs(y - pressY) >= 10))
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
             (page == Lobby && feedbackButtons[0].contains(x, y)))) {
            clearNotice();
            playSound(SoundEvent::TurntableTick);
            armReleaseGuard();
            return;
        }
        if (((page == Lobby && (noticeKind == NoticeUnlockGames || noticeKind == NoticePartialRecovery)) ||
             (page == Levels && (noticeKind == NoticeUnlockLevel || noticeKind == NoticeUnlockSkin))) &&
            feedbackButtons[2].contains(x, y)) {
            clearNotice();
            playSound(SoundEvent::TurntableTick);
            armReleaseGuard();
            return;
        }
        if (noticeKind == NoticeReadOnly && feedbackButtons[3].contains(x, y)) {
            clearNotice();
            playSound(SoundEvent::TurntableTick);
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
            if (col == 1) {
                shopInspect = -1;
                page = Shop;
            }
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
        } else if (i >= 0) {
            showNotice(NoticeUnlockLevel, 1.5f);
            playSound(SoundEvent::HuffPout);
        } else if (y >= 196) {
            if (selected == Claw) {
                back = Levels;
                clearNotice();
                cabinetInspect = -1;
                page = Cabinet;
                playSound(SoundEvent::TurntableTick);
                armReleaseGuard();
            } else if (selected == Guard) {
                if (saveReadOnly) {
                    showNotice(NoticeReadOnly, 1.5f);
                    playSound(SoundEvent::HuffPout);
                    break;
                }
                int skins = 1 + int(bool((data.owned & 4) || (data.completed[Guard] & 2))) +
                            int(bool(data.completed[Guard] & 32));
                if (skins > 1) {
                    data.skin = (data.skin + 1) % skins;
                    playSound(SoundEvent::TurntableTick);
                    mark();
                } else {
                    showNotice(NoticeUnlockSkin, 1.6f);
                    playSound(SoundEvent::HuffPout);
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
            playSound(SoundEvent::TurntableTick);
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
            playSound(SoundEvent::TurntableTick);
            if (col == 0)
                resume();
            else {
                if (data.hasRound) data.streak = 0;
                start(r.game, r.level);
            }
        } else if (col >= 2) {
            clearNotice();
            playSound(SoundEvent::TurntableTick);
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
            playSound(SoundEvent::TurntableTick);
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
                playSound(SoundEvent::TurntableTick);
                page = Lobby;
                armReleaseGuard();
            } else if (saveReadOnly) {
                showNotice(NoticeReadOnly, 1.5f);
                playSound(SoundEvent::HuffPout);
            } else if (col == 1) {
                playSound(SoundEvent::TurntableTick);
                start(r.game, r.level);
            } else if (won && r.level + 1 < Stages) {
                playSound(SoundEvent::TurntableTick);
                start(r.game, r.level + 1);
            } else {
                playSound(SoundEvent::TurntableTick);
                page = Levels;
                armReleaseGuard();
            }
        }
        break;
    case Profile:
        if (y >= 193) {
            back = Profile;
            clearNotice();
            cabinetInspect = -1;
            page = Cabinet;
            playSound(SoundEvent::TurntableTick);
            armReleaseGuard();
        }
        break;
    case Cabinet:
        if (y >= 44 && y < 158) {
            int cCol = (x - 7) / 51;
            int cRow = (y - 44) / 57;
            if (x >= 7 && cCol >= 0 && cCol < 6 && cRow >= 0 && cRow < 2) {
                int idx = cRow * 6 + cCol;
                cabinetInspect = int8_t(idx);
                playSound(SoundEvent::TurntableTick);
            }
        } else if (y >= 178 && y < 236) {
            int rCol = (x - 7) / 51;
            if (x >= 7 && rCol >= 0 && rCol < 6 && data.recent[rCol] >= 1 && data.recent[rCol] <= 12) {
                cabinetInspect = int8_t(data.recent[rCol] - 1);
                playSound(SoundEvent::TurntableTick);
            }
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
        auto shopItemGot = [&](int idx) -> bool {
            return (data.owned & (1 << idx)) || (idx == 0 && scene.isCharmUnlocked(1)) ||
                   (idx == 4 && scene.isCharmUnlocked(3)) || (idx == 2 && (data.completed[Guard] & 2)) ||
                   (idx == 5 && ((data.fish & 1) || scene.isUnlocked(14)));
        };
        bool allShopGot = true;
        for (int k = 0; k < 6; ++k) allShopGot = allShopGot && shopItemGot(k);
        const bool showTreatBtn =
            allShopGot && !saveReadOnly && shopInspect < 0 && !(notice > 0 && noticeKind == NoticeLowPearls);
        if (y >= 205 && y < 237 && x >= 24 && x < 296) {
            if (showTreatBtn) {
                if (pendingTankTreat) {
                    showNotice(NoticeTankTreat, 1.6f);
                    playSound(SoundEvent::TurntableTick);
                } else if (data.pearls() < 5) {
                    showNotice(NoticeLowPearls, 1.5f);
                    playSound(SoundEvent::HuffPout);
                } else {
                    data.spent += 5;
                    pendingTankTreat = true;
                    shopInspect = -1;
                    showNotice(NoticeTankTreat, 1.8f);
                    playSound(SoundEvent::ChimeConcert);
                    mark();
                }
            } else if (shopInspect >= 0) {
                shopInspect = -1;
                clearNotice();
                playSound(SoundEvent::TurntableTick);
            }
            break;
        }
        int i = hitButton(shopButtons, x, y);
        if (i < 0) {
            if (shopInspect >= 0) {
                shopInspect = -1;
                clearNotice();
                playSound(SoundEvent::TurntableTick);
            }
            break;
        }
        if (saveReadOnly) {
            shopInspect = int8_t(i);
            showNotice(NoticeReadOnly, 1.5f);
            playSound(SoundEvent::HuffPout);
            break;
        }
        bool changed = false;
        bool skinCycled = false;
        const bool alreadyOwned = (data.owned & (1 << i)) != 0;
        const bool freeUnlocked = (i == 0 && scene.isCharmUnlocked(1)) || (i == 4 && scene.isCharmUnlocked(3)) ||
                                  (i == 5 && ((data.fish & 1) || scene.isUnlocked(14))) ||
                                  (i == 2 && (data.completed[Guard] & 2));
        if (!alreadyOwned) {
            if (freeUnlocked) {
                data.owned |= 1 << i;
                if (i == 2) skinCycled = true; // Preserve existing skin (e.g. skin=2) on legacy save claim, use click SFX
                changed = true;
            } else if (data.pearls() < prices[i]) {
                shopInspect = int8_t(i);
                showNotice(NoticeLowPearls, 1.5f);
                playSound(SoundEvent::HuffPout);
                break;
            } else if (shopInspect != i) {
                // 1st tap selects & previews description; 2nd tap confirms pearl purchase!
                shopInspect = int8_t(i);
                clearNotice();
                playSound(SoundEvent::TurntableTick);
                break;
            } else {
                data.spent += prices[i];
                data.owned |= 1 << i;
                if (i == 1) {
                    universalFoodOff = false;
                    universalFoodDirty = true;
                }
                if (i == 3) {
                    purpleThemeOff = false;
                    purpleThemeDirty = true;
                }
                changed = true;
            }
        } else if (i == 1) {
            universalFoodOff = !universalFoodOff;
            universalFoodDirty = true;
            playSound(SoundEvent::TurntableTick);
        } else if (i == 3) {
            purpleThemeOff = !purpleThemeOff;
            purpleThemeDirty = true;
            playSound(SoundEvent::TurntableTick);
        } else if (i == 2) {
            int skins = 1 + int(bool((data.owned & 4) || (data.completed[Guard] & 2))) +
                        int(bool(data.completed[Guard] & 32));
            if (skins > 1) {
                data.skin = (data.skin + 1) % skins;
                skinCycled = true;
                changed = true;
            }
        }
        shopInspect = int8_t(i);
        if (!alreadyOwned && !freeUnlocked && i == 2 && data.skin == 0) {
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
            playSound(skinCycled ? SoundEvent::TurntableTick : SoundEvent::LuckyPearl);
            mark();
        } else if (alreadyOwned && i != 1 && i != 3) {
            playSound(SoundEvent::TurntableTick);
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
    // Precomputed 5-point star triangle offsets (eliminates 30 libm sinf/cosf calls per star!).
    static constexpr int8_t kStarPts[5][6] = {
        { 0, -10, -4, -2,  4, -2},
        { 9,  -3,  0, -4,  3,  3},
        { 5,   8,  4,  0, -2,  4},
        {-5,   8,  2,  4, -4,  0},
        {-9,  -3, -3,  3,  0, -4},
    };
    for (int i = 0; i < 5; i++) {
        const auto &v = kStarPts[i];
        triangle(p, {x + v[0], y + v[1]}, {x + v[2], y + v[3]}, {x + v[4], y + v[5]}, c);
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
static void blendPx(uint16_t *p, int x, int y, uint16_t c, unsigned a16) {
    if (unsigned(x) < unsigned(W) && unsigned(y) < unsigned(H))
        p[y * W + x] = mixRgb565(p[y * W + x], c, a16);
}
static void blendSpan(uint16_t *p, int y, int l, int r, uint16_t c, unsigned a16) {
    if (unsigned(y) >= unsigned(H) || a16 == 0u) return;
    l = std::max(0, l);
    r = std::min(W, r);
    if (l >= r) return;
    if (a16 >= 16u) {
        span(p, y, l, r, c);
        return;
    }
    // Delegate directly to zero-wait IRAM 32-bit SWAR blendSpanFast (inclusive end = r - 1).
    blendSpanFast(p + y * W, l, r - 1, packRgb565(c) * a16 + 0x01004008u, 16u - a16);
}
static void blendRing(uint16_t *p, int cx, int cy, int r, uint16_t c, unsigned a16) {
    if (r <= 0) return;
    int x = r, y = 0, err = 1 - r;
    while (x >= y) {
        blendPx(p, cx + x, cy + y, c, a16);
        blendPx(p, cx + y, cy + x, c, a16);
        blendPx(p, cx - y, cy + x, c, a16);
        blendPx(p, cx - x, cy + y, c, a16);
        blendPx(p, cx - x, cy - y, c, a16);
        blendPx(p, cx - y, cy - x, c, a16);
        blendPx(p, cx + y, cy - x, c, a16);
        blendPx(p, cx + x, cy - y, c, a16);
        ++y;
        if (err < 0)
            err += 2 * y + 1;
        else {
            --x;
            err += 2 * (y - x) + 1;
        }
    }
}
static __attribute__((noinline)) void dottedLine(uint16_t *p, int x0, int y0, int x1, int y1, int step, uint16_t c, unsigned a16) {
    const int dx = x1 - x0, dy = y1 - y0;
    const int dist = int(sqrtf(float(dx * dx + dy * dy)));
    if (dist < step || step <= 0) return;
    const int n = dist / step;
    for (int i = 1; i < n; ++i) {
        const int px = x0 + dx * i / n;
        const int py = y0 + dy * i / n;
        blendPx(p, px, py, c, a16);
        blendPx(p, px + 1, py, c, a16);
        blendPx(p, px, py + 1, c, a16);
    }
}
static __attribute__((noinline)) void drawMiniHeart(uint16_t *p, int cx, int cy, bool filled, uint16_t fillC) {
    static constexpr uint16_t rows[8] = {
        0b011000110,
        0b111101111,
        0b111111111,
        0b111111111,
        0b011111110,
        0b001111100,
        0b000111000,
        0b000010000,
    };
    const uint16_t emptyC = rgb(62, 92, 124);
    for (int ry = 0; ry < 8; ++ry) {
        for (int rx = 0; rx < 9; ++rx) {
            if ((rows[ry] & (1u << (8 - rx))) == 0u) continue;
            const int px = cx - 4 + rx, py = cy - 4 + ry;
            if (unsigned(px) < unsigned(W) && unsigned(py) < unsigned(H))
                p[py * W + px] = filled ? fillC : emptyC;
        }
    }
    if (filled) {
        blendPx(p, cx - 2, cy - 2, milk, 12);
        blendPx(p, cx - 1, cy - 2, milk, 10);
    }
}
static __attribute__((noinline)) void drawArcProgress(uint16_t *p, int cx, int cy, int r, float frac, uint16_t c) {
    frac = limit(frac, 0.f, 1.f);
    const int steps = int(frac * 36.f + 0.5f);
    for (int i = 0; i < steps; ++i) {
        const float a = -1.5707963f + (6.2831853f * float(i)) / 36.f;
        const int px = cx + int(float(r) * fastCos(a));
        const int py = cy + int(float(r) * fastSin(a));
        rect(p, px - 1, py - 1, 3, 3, c);
    }
}
static __attribute__((noinline)) void drawCrayonShark(uint16_t *p, int x, int y, int dir, float t) {
    const uint16_t body = rgb(104, 152, 198), dark = rgb(58, 96, 138), belly = milk;
    const int wag = int(2.5f * fastSin(t * 10.f));
    // Tail fin
    triangle(p, {x - dir * 13, y}, {x - dir * 22, y - 7 + wag}, {x - dir * 19, y + wag}, dark);
    triangle(p, {x - dir * 13, y}, {x - dir * 21, y + 6 + wag}, {x - dir * 19, y + wag}, body);
    // Curved dorsal fin
    triangle(p, {x - dir * 3, y - 5}, {x + dir * 3, y - 5}, {x - dir * 4, y - 14}, dark);
    triangle(p, {x - dir * 2, y - 5}, {x + dir * 2, y - 5}, {x - dir * 3, y - 12}, body);
    // Plump rounded shark body + soft cream belly
    ellipse(p, x, y, 16, 8, dark);
    ellipse(p, x, y - 1, 15, 7, body);
    ellipse(p, x + dir * 2, y + 3, 11, 3, belly);
    // Side pectoral fin
    triangle(p, {x - dir * 1, y + 3}, {x + dir * 4, y + 3}, {x - dir * 3, y + 9}, dark);
    // Bright eye + gill ticks
    ellipse(p, x + dir * 9, y - 2, 2, 2, milk);
    blendPx(p, x + dir * 10, y - 2, ink, 16);
    blendPx(p, x + dir * 9, y - 2, ink, 16);
    line(p, x + dir * 2, y - 1, x + dir * 2, y + 2, dark);
    line(p, x - dir * 1, y - 1, x - dir * 1, y + 2, dark);
}
static __attribute__((noinline)) void drawSeaNet(uint16_t *p, int x, int y, float t) {
    const uint16_t rope = rgb(232, 224, 198), cork = rgb(224, 156, 98);
    const int sway = int(2.f * fastSin(t * 6.f));
    // Cork float bar along top of net
    line(p, x - 11, y - 11, x + 11, y - 11, rope);
    for (int j = -8; j <= 8; j += 8) {
        ellipse(p, x + j, y - 11, 3, 2, ink);
        ellipse(p, x + j, y - 11, 2, 1, cork);
    }
    // Wavy woven net mesh
    for (int j = -9; j <= 9; j += 6) {
        line(p, x + j, y - 10, x + j + sway, y + 10, rope);
    }
    for (int j = -6; j <= 8; j += 6) {
        const int shift = (j > 0) ? sway : 0;
        line(p, x - 10 + shift, y + j, x + 10 + shift, y + j, rope);
    }
}
static __attribute__((noinline)) void drawTrashCan(uint16_t *p, int x, int y, float t) {
    const uint16_t tin = rgb(134, 150, 168), rim = rgb(188, 204, 218), stripe = pink;
    const int tilt = int(1.5f * fastSin(t * 7.f));
    // Cute tilted crumpled tin can with red hazard stripe
    roundedCard(p, x - 8 + tilt, y - 9, 16, 19, 4, ink);
    roundedCard(p, x - 6 + tilt, y - 7, 12, 15, 3, tin);
    rect(p, x - 6 + tilt, y - 1, 12, 4, stripe);
    // Open tilted metallic lid + specular glint
    ellipse(p, x + tilt, y - 8, 7, 2, rim);
    ellipse(p, x + tilt, y - 8, 5, 1, ink);
    rect(p, x - 4 + tilt, y - 5, 2, 9, rim);
}
static __attribute__((noinline)) void drawSwirlPortal(uint16_t *p, int cx, int cy, int r, float t, bool isEntry) {
    const uint16_t outer = isEntry ? rgb(214, 118, 255) : mint;
    const uint16_t inner = isEntry ? rgb(142, 66, 214) : sky;
    blendRing(p, cx, cy, r + 2, outer, 8);
    ring(p, cx, cy, r, outer);
    ring(p, cx, cy, r - 4, inner);
    const float dir = isEntry ? 3.8f : -3.2f;
    for (int arm = 0; arm < 3; ++arm) {
        const float base = t * dir + float(arm) * 2.0944f;
        for (int s = 1; s <= 4; ++s) {
            const float rad = float(r - 2) * (float(s) * 0.23f);
            const float a = base + float(s) * (isEntry ? 0.52f : -0.45f);
            const int px = cx + int(rad * fastCos(a));
            const int py = cy + int(rad * fastSin(a));
            rect(p, px - 1, py - 1, 2, 2, (s >= 3) ? outer : milk);
        }
    }
    ellipse(p, cx, cy, 3, 3, isEntry ? ink : milk);
}
static __attribute__((noinline)) void drawDamageVignette(uint16_t *p, float strength) {
    if (strength <= 0.01f) return;
    const unsigned a = unsigned(limit(strength * 20.f, 2.f, 9.f));
    for (int k = 0; k < 4; ++k) {
        const unsigned ak = std::max(1u, a - unsigned(k * 2));
        blendSpan(p, 38 + k, 0, W, pink, ak);
        blendSpan(p, H - 1 - k, 0, W, pink, ak);
        for (int y = 42; y < H - 4; ++y) {
            blendPx(p, k, y, pink, ak);
            blendPx(p, W - 1 - k, y, pink, ak);
        }
    }
}
static __attribute__((noinline)) void drawPopFx(uint16_t *p, const Park::PopFx (&fxList)[Park::MaxPopFx]) {
    for (const auto &fx : fxList) {
        if (fx.kind == Park::PopFxKind::None || fx.dur <= 0.f) continue;
        const float u = limit(fx.age / fx.dur, 0.f, 1.f);
        const int px = int(fx.x);
        const int py = int(fx.y - u * 22.f);
        const unsigned a16 = unsigned(limit((1.f - u) * 16.f, 2.f, 14.f));
        if (fx.kind == Park::PopFxKind::Ring) {
            blendRing(p, px, int(fx.y), 8 + int(u * 22.f), fx.color, a16);
            continue;
        }
        const char *txt = fx.kind == Park::PopFxKind::Plus1    ? "+1"
                        : fx.kind == Park::PopFxKind::Plus2    ? "+2"
                        : fx.kind == Park::PopFxKind::Plus5    ? "+5"
                        : fx.kind == Park::PopFxKind::GrowUp   ? "长大啦!"
                        : fx.kind == Park::PopFxKind::NewToy   ? "新藏品!"
                        : fx.kind == Park::PopFxKind::DoorOpen ? "开门啦!"
                                                               : "差一点";
        if (fx.kind == Park::PopFxKind::GrowUp || fx.kind == Park::PopFxKind::DoorOpen ||
            fx.kind == Park::PopFxKind::NewToy) {
            blendRing(p, px, int(fx.y), 10 + int(u * 26.f), fx.color, a16);
        }
        label(p, px + 1, py + 1, txt, ink);
        label(p, px, py, txt, fx.color);
    }
}
static __attribute__((noinline)) void field(uint16_t *p, const Park &pk, float t) {
    const auto &d = pk.data;
    const auto &r = d.r;
    const bool input = pk.imu;
    const float imuFailHint = pk.imuFailHint;
    int x = int(r.x), y = int(r.y), l = r.level;
    auto fish = [&](int sp, int xx, int yy, float scale, int dir = 1, float puff = 0.f) {
        drawFish(p, sp, xx, yy, dir, scale, t * 2, false, puff);
    };
    if (r.game == Feed) {
        if (l >= 3) {
            // Soft underwater slow-current band visualizing the 0.64x cushion zone below y=142
            for (int sy = 142; sy <= 152; ++sy)
                blendSpan(p, sy, 0, W, sky, (sy == 142 || sy == 152) ? 4u : 2u);
            for (int bIdx = 0; bIdx < 6; ++bIdx) {
                const int bx = (bIdx * 54 + int(t * 22.f)) % W;
                const int by = 147 + int(2.f * fastSin(t * 4.f + float(bIdx)));
                blendRing(p, bx, by, 2 + (bIdx & 1), milk, 6);
            }
            pill(p, r.barrierX() - 17, 127, 34, 9, "", pink);
            blendSpan(p, 129, r.barrierX() - 13, r.barrierX() + 13, milk, 7);
        }
        // Crisp vertical drop guide line beneath the pellet so players can line up shots cleanly
        if (!r.fx) dottedLine(p, x, y + 10, x, 184, 8, flavor[r.food], 11);
        for (int i = 0; i < r.count(); i++) {
            int xx = int(r.a[i].x);
            bool happy = r.fx > 0 && r.last == i;
            const bool wantFood = !r.fx && (r.food == i || pk.universalFoodActive());
            if (r.fx > 0 && (r.last == -2 || r.last == -3)) xx += int(6 * fastSin(t * 40));
            if (wantFood) {
                const int bob = int(3.f * fastSin(t * 8.f));
                blendRing(p, xx, 171, 10 + (bob > 0 ? 1 : 0), flavor[i], 10);
                triangle(p, {xx - 5, 152 + bob}, {xx + 5, 152 + bob}, {xx, 159 + bob}, flavor[i]);
            }
            ellipse(p, xx, 171, 6, 6, flavor[i]);
            ellipse(p, xx - 1, 169, 2, 2, milk);
            int yy = 201;
            if (happy) {
                for (int j = 0; j < 3; j++)
                    ring(p, xx + 9 * j - 8, 133 + int(r.fx * 60) - 7 * j, 3 + j, milk);
                yy -= int(10 * fastSin(r.fx * 6));
                if (i == 2) xx += int(12 * fastCos(r.fx * 12));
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
        if (r.fx > 0 && r.last == -3) label(p, 160, 85, pk.feedBarrierHit ? "撞到挡板" : "差一点", pink);
        if (r.fx > 0 && r.last == 2) star(p, int(r.a[2].x) - 24, 152, gold);
        if (!r.fx) {
            const int wob = (r.vy == 0.f && r.hold > 0.f) ? int(2.f * fastSin(t * 24.f)) : 0;
            ellipse(p, x + wob, y, 8, 8, ink);
            ellipse(p, x + wob, y, 6, 6, flavor[r.food]);
            ellipse(p, x + wob - 2, y - 2, 2, 2, milk);
            if (pk.universalFoodActive()) ring(p, x + wob, y, 10, milk);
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
        if (l >= 4) {
            drawSwirlPortal(p, 94, 142, 14, t, true);
            drawSwirlPortal(p, 224, 62, 14, t, false);
            label(p, 94, 158, "入口", rgb(232, 168, 255));
            label(p, 224, 78, "出口", mint);
        }
        if (l == 5 && !r.hold) {
            rect(p, 265, 40, 4, 200, pink);
            for (int sy = 48 + (int(t * 28) % 16); sy < 236; sy += 16) rect(p, 265, sy, 4, 5, milk);
            blendRing(p, 221, 199, 13 + int(2.f * fastSin(t * 7.f)), gold, 10);
            star(p, 221, 199, gold);
        }
        // Warm glowing pearl-shell goal nest
        blendRing(p, 295, 134, 19 + int(2.f * fastSin(t * 5.f)), gold, 9);
        ring(p, 295, 134, 16, gold);
        ellipse(p, 295, 142, 14, 5, gold);
        ellipse(p, 295, 141, 10, 3, milk);
        if (r.t < .9f) {
            fish(3, 24, 88, .58f);
            fish(5, 64, 102, .58f, -1);
            y = 98 + int(r.t * 33);
            const int lit = std::min(3, 1 + int(r.t * 3.4f));
            for (int dIdx = 0; dIdx < 3; ++dIdx)
                ellipse(p, x - 12 + dIdx * 12, y - 16, 3, 3, dIdx < lit ? gold : ink);
        }
        const bool portalShield = (r.shield > 0.f && pk.mazePortalShield);
        const bool blinkOff = (r.shield > 0.f && !portalShield && (int(t * 16) & 1) && r.fx > 0.f);
        if (portalShield) {
            ring(p, x, y, 12, mint);
            blendRing(p, x, y, 14, sky, 8);
        }
        if (!blinkOff) {
            ellipse(p, x, y, 8, 9, (r.shield > 0.f && !portalShield) ? pink : milk);
            ellipse(p, x + 2, y, 4, 4, gold);
            ellipse(p, x - 2, y - 4, 2, 2, sky);
        }
    } else if (r.game == Pairs) {
        int w = 320 / r.columns(), h = 192 / r.rows();
        const bool pairOpen = (r.first >= 0 && r.second >= 0);
        const bool pairMatch = pairOpen && (r.cards[r.first] == r.cards[r.second]);
        const int totalCells = r.columns() * r.rows();
        for (int i = 0; i < totalCells; i++) {
            int xx = i % r.columns() * w, yy = 42 + i / r.columns() * h;
            if (i >= r.target() * 2) {
                // Soft decorative non-clickable ocean emblem filling trailing cells on L4/L6
                blendSpan(p, yy + h / 2, xx + 12, xx + w - 12, sky, 3);
                blendRing(p, xx + w / 2, yy + h / 2, 11, sky, 5);
                blendRing(p, xx + w / 2, yy + h / 2, 6, milk, 5);
                continue;
            }
            if (r.matched & (1 << i)) {
                blendRing(p, xx + w / 2, yy + h / 2, 12 + int(2.f * fastSin(t * 4.f + float(i))), mint, 7);
                star(p, xx + w / 2, yy + h / 2, mint);
                continue;
            }
            bool face = i == r.first || i == r.second;
            int shakeX = (pairOpen && !pairMatch && face && r.fx > 0.f) ? int(3.f * fastSin(r.fx * 48.f)) : 0;
            uint16_t cardBg = face ? (pairMatch ? gold : milk) : sky;
            if (i == r.first && !pairOpen) roundedCard(p, xx + 2, yy + 1, w - 4, h - 5, 9, gold);
            pill(p, xx + 4 + shakeX, yy + 3, w - 8, h - 9, face ? "" : "?", cardBg);
            if (!face) {
                // Subtle storybook inner frame on card back
                blendSpan(p, yy + 7, xx + 10, xx + w - 10, milk, 6);
                blendSpan(p, yy + h - 10, xx + 10, xx + w - 10, milk, 6);
            } else {
                if (pairMatch) roundedCard(p, xx + 6, yy + 5, w - 12, h - 13, 6, milk);
                fish(cardFish[r.cards[i]], xx + w / 2 + shakeX, yy + h / 2, .62f);
            }
        }
    } else if (r.game == Claw) {
        // Arcade overhead rail
        rect(p, 16, 39, 288, 4, rgb(86, 128, 162));
        // Vertical aim line + seabed shadow oval right under claw x
        if (r.claw == 0) {
            dottedLine(p, x, y + 20, x, 198, 8, milk, 11);
            for (int sy = -2; sy <= 2; ++sy)
                blendSpan(p, 200 + sy, x - 15 + std::abs(sy) * 3, x + 15 - std::abs(sy) * 3, ink, 10);
        }
        for (int i = 0; i < 6; i++) {
            const auto &a = r.a[i];
            int xx = int(a.x), yy = int(a.y);
            if (r.item == i) {
                const float lift = limit((Round::ClawBottomY - r.y) / 22.f, 0.f, 1.f);
                xx = int(a.x + (float(x) - a.x) * lift);
                yy = int(a.y + (float(y + 14) - a.y) * lift);
            }
            const uint16_t tierC = a.kind >= 10 ? pink : a.kind >= 6 ? gold : sky;
            if (a.kind >= 6) blendRing(p, xx, yy, 22 + int(fastSin(t * 6.f + float(i))), tierC, 8);
            ring(p, xx, yy, 20, tierC);
            toy(p, a.kind, xx, yy, t);
        }
        rect(p, x - 2, 39, 4, std::max(0, y - 39), milk);
        ellipse(p, x, y, 8, 6, ink);
        ellipse(p, x, y, 6, 5, gold);
        const int arm = 11 + int(pk.clawOpenAnim * 9.f);
        for (int i : {-1, 1}) {
            line(p, x, y, x + i * arm, y + 12, milk);
            line(p, x + i * arm, y + 12, x + i * (arm - 5), y + 23, milk);
        }
        const char *clawHint = (r.fx > 0.f && pk.clawLastNew) ? "新藏品入柜!"
                             : (r.fx > 0.f)                   ? "已收藏"
                             : (pk.clawLastMissed && !r.claw) ? "差一点  再抓一次"
                                                              : "点按落爪";
        label(p, 160, 221, clawHint, (r.fx > 0.f && pk.clawLastNew) ? gold : milk);
    } else if (r.game == Balance) {
        // Analytically integrated current displacement (d/dt == exact drift velocity; zero clock-stroboscope bug!)
        const float flowX = fastCos(r.t * 1.6f), flowY = fastSin(r.t);
        const float dispX = ((24.f + 6.f * float(l)) / 1.6f) * fastSin(r.t * 1.6f) * 1.8f;
        const float dispY = -24.f * fastCos(r.t) * 1.8f;
        for (int i = 0; i < 10; ++i) {
            int bx = (int(float(i * 67) + dispX) % 320 + 320) % 320;
            int by = 46 + ((int(float(i * 37) + dispY) % 176 + 176) % 176);
            int headX = bx, headY = by;
            for (int s = 0; s <= 5; ++s) {
                const float frac = float(s) * 0.20f;
                const int px = bx + int(flowX * 18.f * frac);
                const int py = by + int(flowY * 14.f * frac);
                const unsigned a = 4u + unsigned(s * 2);
                const uint16_t c = (s >= 4) ? milk : mint;
                blendPx(p, px, py, c, a);
                blendPx(p, px, py + 1, c, a > 2u ? a - 2u : 2u);
                if (s == 5) { headX = px; headY = py; }
            }
            blendPx(p, headX, headY - 1, milk, 10);
            blendPx(p, headX + (flowX >= 0.f ? 1 : -1), headY, milk, 10);
        }
        const int nx = int(r.nestX()), ny = int(r.nestY());
        const int nr = 37 - 2 * l;
        const bool inside = near(r.x, r.y, float(nx), float(ny), float(nr));
        if (inside) {
            blendRing(p, nx, ny, nr + 4, gold, 10);
            blendRing(p, nx, ny, nr - 2, mint, 8);
            const float frac = r.hold - floorf(r.hold);
            drawArcProgress(p, nx, ny, nr + 1, frac, gold);
            // Tiny charging sparkle dots
            for (int k = 0; k < 3; ++k) {
                const float a = t * 4.5f + float(k) * 2.094f;
                blendPx(p, x + int(15.f * fastCos(a)), y + int(15.f * fastSin(a)), gold, 13);
            }
        } else {
            dottedLine(p, x, y, nx, ny, 14, gold, 7);
        }
        ring(p, nx, ny, nr, inside ? milk : gold);
        ring(p, nx, ny, nr + 3, mint);
        fish(14, x, y, .69f);
    } else {
        for (int i = 0; i < r.count(); i++) {
            auto &a = r.a[i];
            int xx = int(a.x), yy = int(a.y), k = a.kind;
            // Edge warning '!' for approaching off-screen hazards in Grow/Guard
            if ((r.game == Grow || r.game == Guard) && yy >= 43 && yy < 236) {
                const bool isHaz = (r.game == Grow) ? (k == 2 || (k == 1 && r.score < 2)) : (k < 3);
                const bool warnLeft = isHaz && a.v > 0.f && a.x < 0.f && a.x > -52.f;
                const bool warnRight = isHaz && a.v < 0.f && a.x > 320.f && a.x < 372.f;
                if ((warnLeft || warnRight) && (int(t * 14) & 1)) {
                    const int wx = warnLeft ? 3 : 303;
                    const int wy = std::max(42, std::min(218, yy - 8));
                    roundedCard(p, wx, wy, 14, 16, 4, pink);
                    label(p, wx + 7, wy, "!", ink);
                }
            }
            if (yy < 43 || xx < -24 || xx >= 344) continue;
            if (r.game == Coins) {
                if (!k) {
                    drawTrashCan(p, xx, yy, t);
                } else if (k == 9) {
                    roundedCard(p, xx - 11, yy - 9, 22, 18, 4, ink);
                    roundedCard(p, xx - 9, yy - 7, 18, 14, 3, gold);
                    rect(p, xx - 9, yy, 18, 3, ink);
                    ellipse(p, xx, yy + 1, 3, 3, pink);
                    blendPx(p, xx - 5, yy - 4, milk, 14);
                } else if (k == 8)
                    star(p, xx, yy, gold);
                else {
                    ellipse(p, xx, yy, 8, 8, k >= 6 ? milk : gold);
                    ring(p, xx, yy, 5, k >= 6 ? sky : 0xd3a4);
                    blendPx(p, xx - 3, yy - 3, milk, 14);
                }
            } else if (r.game == Grow) {
                bool big = k == 2 || (k == 1 && r.score < 2);
                fish(k == 2 ? 1 : k == 1 ? 3 : 5, xx, yy, k == 2 ? 1.04f : k ? .56f : .36f, a.v < 0 ? -1 : 1);
                if (big) {
                    ring(p, xx, yy, 22, pink);
                    blendRing(p, xx, yy, 24, pink, 6);
                } else if (k == 1 && r.score >= 2) {
                    blendRing(p, xx, yy, 15, mint, 7);
                }
            } else if (k == 3) {
                blendRing(p, xx, yy, 13, gold, 8);
                star(p, xx, yy, gold);
            } else if (k == 4) {
                blendRing(p, xx, yy, 12, sky, 8);
                ellipse(p, xx, yy, 8, 8, sky);
                label(p, xx, yy - 8, "S", ink);
            } else {
                ring(p, xx, yy, 17, pink);
                if (k == 0)
                    drawCrayonShark(p, xx, yy, a.v < 0 ? -1 : 1, t);
                else if (k == 1)
                    fish(14, xx, yy, .51f);
                else
                    drawSeaNet(p, xx, yy, t);
            }
        }
        // Shield / slow rings flash during their last 0.8s so expiry never surprises the player!
        const bool showShield = r.shield > 0.f && (r.shield > 0.8f || (int(t * 14) & 1));
        const bool showSlow = r.slow > 0.f && (r.slow > 0.8f || (int(t * 14) & 1));
        if (showShield) {
            ring(p, x, y, 22, mint);
            blendRing(p, x, y, 23, milk, 8);
        }
        if (showSlow) {
            ring(p, x, y, 25, sky);
            blendRing(p, x, y, 26, milk, 7);
        }
        const bool invBlink = (r.last == -1 && r.fx > 0.f && (int(t * 18) & 1));
        if (!invBlink) {
            int sp = r.game == Guard ? (d.skin == 2 ? 6 : d.skin == 1 ? 12 : 13) : hero[r.game];
            fish(sp, x, y, r.game == Grow ? .49f + .054f * r.score : .68f, r.vx < 0 ? -1 : 1, r.fx > 0 ? 1 : 0);
        }
    }
    // Soft touch-steering cue when dragging to steer motion games
    if (pk.steer && pk.held && !pk.waitForRelease && !(r.game == Feed && pk.feedTapCandidate) &&
        r.game != Claw && r.game != Pairs) {
        const int sy = std::max(40, pk.ty);
        blendRing(p, pk.tx, sy, 10, milk, 9);
        blendRing(p, pk.tx, sy, 6, gold, 8);
        dottedLine(p, x, y, pk.tx, sy, 12, milk, 7);
    }
    drawPopFx(p, pk.popFx);
    drawDamageVignette(p, pk.damageFlash);
    if (!input && r.game != Claw && r.game != Pairs && (r.t < 2 || imuFailHint > 0.f))
        label(p, 160, 53, "按住目标移动", milk);
}
void Park::draw(uint16_t *p, const Scene &s) const {
    const auto &r = data.r;
    char b[96];
    float t = clock;
    const bool purpleBg = purpleThemeActive();
    for (int y = 0; y < 240; y++)
        span(p, y, 0, 320,
             purpleBg ? rgb(94 - y / 5, 100 - y / 4, 172 - y / 4)
                      : rgb(38 - y / 12, 158 - y / 3, 175 - y / 4));
    // Smooth slanted translucent caustic light shafts (continuous rows -> zero scanline banding!)
    const uint16_t shaftC = purpleBg ? rgb(186, 168, 245) : rgb(180, 244, 244);
    for (int i = 0; i < 3; ++i) {
        const int baseX = 46 + i * 104 + int(8.f * fastSin(t * 0.7f + float(i) * 1.9f));
        for (int y = 36; y < 206; ++y) {
            const int dy = y - 36;
            const int cx = baseX + dy / 5;
            const int spread = 9 + dy / 14;
            const unsigned a = (dy < 110) ? 2u : 1u;
            blendSpan(p, y, cx - spread, cx + spread, shaftC, a);
        }
    }
    for (int i = 0; i < 14; i++)
        ring(p, i * 83 % 320, 239 - (int(t * 11) + i * 43) % 243, 2 + i % 4, 0x54b5);
    for (int i = 0; i < 19; i++)
        ellipse(p, i * 18, 243, 19, 9 + i * 5 % 9, purpleBg ? rgb(56, 48, 108) : 0x1aee);
    auto text = [&](int x, int y, const char *msg, uint16_t color = milk) { label(p, x, y, msg, color); };
    auto button = [&](int x, int y, int w, int h, const char *msg, uint16_t c = milk) {
        pill(p, x, y, w, h, msg, c);
    };
    auto drawButton = [&](ParkRect box, const char *msg, uint16_t color = milk) {
        button(box.x, box.y, box.w, box.h, msg, color);
    };
    auto small = [&](int sp, int x, int y) { drawFish(p, sp, x, y, 1, .54f, t, false); };
    if (page == Play) {
        field(p, *this, t);
        rect(p, 0, 0, 320, 38, ink);
        snprintf(b, sizeof b, "第%d关 %d/%d", r.level + 1, r.score, r.target());
        text(58, 10, b);
        const int remSec = std::max(0, r.seconds() - int(r.t));
        const bool urgentPulse = (int(t * 8) & 1) != 0;
        if (r.game == Pairs) {
            const int remMoves = std::max(0, r.moveCap() - r.moves);
            snprintf(b, sizeof b, "余%d步", remMoves);
            text(180, 10, b, (remMoves <= 3 && urgentPulse) ? pink : gold);
        } else if (r.game == Claw || r.game == Balance) {
            snprintf(b, sizeof b, "余%d秒", remSec);
            text(180, 10, b, (remSec <= 5 && urgentPulse) ? pink : gold);
        } else {
            snprintf(b, sizeof b, "%ds", remSec);
            text(146, 10, b, (remSec <= 5 && urgentPulse) ? pink : gold);
            for (int h = 0; h < 3; ++h) drawMiniHeart(p, 184 + h * 15, 18, h < r.hp, pink);
        }
        button(251, 4, 64, 27, "暂停", mint);
        // Slim 3px live progress bar along bottom edge of HUD
        const float progNum = (r.game == Balance) ? r.hold : float(r.score);
        const float progFrac = limit(progNum / float(std::max(1, r.target())), 0.f, 1.f);
        const int progW = int(progFrac * 320.f + 0.5f);
        rect(p, 0, 35, 320, 3, rgb(16, 34, 54));
        if (progW > 0) rect(p, 0, 35, progW, 3, progFrac >= 0.75f ? gold : mint);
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
            if (notice > 0 && noticeKind == NoticeUnlockLevel)
                drawButton(feedbackButtons[2], "先过前一关解锁", gold);
            else if (notice > 0 && noticeKind == NoticeUnlockSkin)
                drawButton(feedbackButtons[2], "过第2关或小铺解锁外观", gold);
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
            small(hero[r.game], 46, 62);
            snprintf(b, sizeof b, "%s 第%d关", names[r.game], r.level + 1);
            text(resultNewBest ? 150 : 176, 52, b);
            if (resultNewBest) button(236, 48, 76, 24, "新纪录!", gold);
            const int tenths = std::max(0, int(r.t * 10));
            if (r.game == Pairs) {
                snprintf(b, sizeof b, "用%d/%d步  珍珠+%d", r.moves, r.moveCap(), reward);
            } else if (r.game == Maze) {
                snprintf(b, sizeof b, "%s  %d.%ds  珍珠+%d", won ? "通关" : "未到巢",
                         tenths / 10, tenths % 10, reward);
            } else if (r.game == Guard) {
                snprintf(b, sizeof b, "坚守%d.%ds  剩%d心  珍珠+%d", tenths / 10, tenths % 10,
                         std::max(0, r.hp), reward);
            } else {
                snprintf(b, sizeof b, "%d/%d  %d.%ds  珍珠+%d", r.score, r.target(), tenths / 10,
                         tenths % 10, reward);
            }
            text(160, 82, b, gold);
            if (won && reward > 0) {
                char bd[96]{};
                size_t pos = 0;
                auto appendPart = [&](const char *tag, int val) {
                    if (val <= 0 || pos >= sizeof(bd) - 1) return;
                    const int n = snprintf(bd + pos, sizeof(bd) - pos, "%s%s+%d", pos ? " " : "", tag, val);
                    if (n > 0) pos += std::min(size_t(n), sizeof(bd) - 1 - pos);
                };
                appendPart("首通", rewardFirst);
                appendPart("重玩", rewardReplay);
                appendPart("连胜", rewardStreak);
                appendPart("每日", rewardDaily);
                appendPart("成就", rewardAch);
                if (pos > 0) text(160, 105, bd, sky);
            }
            if (newFish >= 0) {
                small(speciesForHiddenSlot(newFish), 56, 140);
                snprintf(b, sizeof b, "%s  %s", r.game == Maze ? "孵化" : "图鉴", hidden[newFish]);
                text(181, 132, b);
            } else if (unlockBanner == BannerPinkFood || unlockBanner == BannerGreenFood)
                text(160, 132, unlockBanner == BannerPinkFood ? "解锁粉色鱼食" : "解锁绿色鱼食", mint);
            else if (unlockBanner == BannerGoldPuffer || unlockBanner == BannerSpottedPuffer)
                text(160, 132, unlockBanner == BannerGoldPuffer ? "金色河豚已解锁" : "隐藏斑点河豚已解锁", mint);
            else if (r.game == Claw && won && lastClawToy >= 0 && lastClawToy < 12) {
                toy(p, lastClawToy, 56, 140, t);
                snprintf(b, sizeof b, "%s  %s", lastClawToyNew ? "新藏品" : "抓到", toyNames[lastClawToy]);
                text(181, 132, b, lastClawToyNew ? gold : mint);
            } else {
                const char *streakHint =
                    goalDaily          ? "每日挑战完成"
                    : !won             ? failTips[r.game]
                    : rewardStreak > 0 ? "三连胜达成! 额外+3珍珠"
                    : data.streak == 2 ? "连胜2/3  再赢1关+3珍珠"
                    : data.streak == 1 ? "连胜1/3  连续三关+3珍珠"
                                       : "连续三关加3珍珠";
                text(160, 132, streakHint, (won && rewardStreak > 0) ? gold : mint);
            }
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
                int v = 0, bestStage = 0;
                if (i == Maze || i == Pairs) {
                    // Show highest cleared stage's best instead of Stage 1 always dominating min()
                    for (int lv = Stages - 1; lv >= 0; --lv) {
                        if (data.best[i][lv]) {
                            v = data.best[i][lv];
                            bestStage = lv + 1;
                            break;
                        }
                    }
                } else {
                    for (int n : data.best[i])
                        if (n > v) v = n;
                }
                int x = 79 + (i % 2) * 160, y = 81 + i / 2 * 21;
                if (i == Maze) {
                    if (bestStage > 0) snprintf(b, sizeof b, "%s %d关%d.%ds", names[i], bestStage, v / 10, v % 10);
                    else snprintf(b, sizeof b, "%s --", names[i]);
                } else if (i == Pairs) {
                    if (bestStage > 0) snprintf(b, sizeof b, "%s %d关%d步", names[i], bestStage, v);
                    else snprintf(b, sizeof b, "%s --", names[i]);
                } else if (i == Guard) {
                    snprintf(b, sizeof b, "%s %d.%ds", names[i], v / 10, v % 10);
                } else {
                    snprintf(b, sizeof b, "%s %d", names[i], v);
                }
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
                if (cabinetInspect == i) roundedCard(p, x - 2, y - 2, 52, 55, 10, gold);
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
            if (cabinetInspect >= 0 && cabinetInspect < 12) {
                const int idx = cabinetInspect;
                const bool have = (data.toys & (1u << idx)) != 0u;
                const char *tier = idx >= 10 ? "隐藏" : idx >= 6 ? "稀有" : "普通";
                snprintf(b, sizeof b, "%02d %s  %s", idx + 1, have ? toyNames[idx] : "未发现", tier);
                text(161, 163, b, ink);
                text(160, 162, b, idx >= 10 ? rgb(255, 194, 210) : idx >= 6 ? gold : milk);
            } else {
                snprintf(b, sizeof b, "收藏%d/12  点格看名称", bits(data.toys));
                text(160, 162, b);
            }
            for (int i = 0; i < 6; i++)
                if (data.recent[i]) {
                    toy(p, data.recent[i] - 1, 32 + 51 * i, 200, t);
                    snprintf(b, sizeof b, "%02d", data.recent[i]);
                    text(32 + 51 * i, 216, b);
                }
        } else if (page == Shop) {
            bool allShopGot = true;
            for (int i = 0; i < 6; i++) {
                bool got = (data.owned & (1 << i)) || (i == 0 && s.isCharmUnlocked(1)) ||
                           (i == 4 && s.isCharmUnlocked(3)) || (i == 2 && (data.completed[Guard] & 2)) ||
                           (i == 5 && ((data.fish & 1) || s.isUnlocked(14)));
                allShopGot = allShopGot && got;
                const bool confirming = !got && !saveReadOnly && shopInspect == i && data.pearls() >= prices[i];
                uint16_t btnColor = got ? mint : (saveReadOnly ? 0x9d77 : (confirming ? gold : milk));
                if (got && i == 1) {
                    snprintf(b, sizeof b, "%s %s", goods[i], universalFoodActive() ? "万能" : "原味");
                    btnColor = universalFoodActive() ? mint : sky;
                } else if (got && i == 2) {
                    snprintf(b, sizeof b, "%s %s", goods[i],
                             data.skin == 2 ? "斑点" : data.skin ? "金色" : "珊瑚");
                } else if (got && i == 3) {
                    snprintf(b, sizeof b, "%s %s", goods[i], purpleThemeActive() ? "紫夜" : "蓝海");
                    btnColor = purpleThemeActive() ? mint : sky;
                } else if (got) {
                    snprintf(b, sizeof b, "%s 已有", goods[i]);
                } else if (confirming) {
                    snprintf(b, sizeof b, "确认兑换 %d", prices[i]);
                } else {
                    snprintf(b, sizeof b, "%s %d", goods[i], prices[i]);
                }
                drawButton(shopButtons[i], b, btnColor);
            }
            if (allShopGot && !saveReadOnly && !(notice > 0 && noticeKind == NoticeLowPearls) && shopInspect < 0) {
                button(28, 206, 264, 28,
                       pendingTankTreat ? "已备好仙女饵! 回鱼缸生效" : "5珍珠  回鱼缸撒彩虹仙女饵",
                       pendingTankTreat ? mint : gold);
            } else {
                const char *shopHint =
                    saveReadOnly                                    ? readOnlyHint(loadStatus)
                    : (notice > 0 && noticeKind == NoticeLowPearls) ? "珍珠不足"
                    : (shopInspect >= 0 && shopInspect < 6)         ? shopDesc[shopInspect]
                                                                    : "点按看说明  再点确认兑换";
                text(160, 213, shopHint, saveReadOnly ? pink : gold);
            }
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
