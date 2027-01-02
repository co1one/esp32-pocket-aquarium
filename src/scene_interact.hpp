// Pocket Crayon Aquarium — Scene initialization, roster, persistence & touch/gesture interactions

uint32_t Scene::random() {
    randomState ^= randomState << 13;
    randomState ^= randomState >> 17;
    randomState ^= randomState << 5;
    return randomState;
}

Scene::Scene(uint32_t seed) : randomState(seed ? seed : 0x1d5a0be5) {
    for (int sp = 0; sp < TotalSpeciesCount; ++sp) {
        speciesGrowth[sp] = 0u;
        speciesPlumpF[sp] = 50.0f;
    }
    uint8_t pool[SpeciesCount];
    int pIdx = 0;
    for (int id = 0; id < TotalSpeciesCount; ++id) {
        if (hiddenSlotForSpecies(id) < 0) pool[pIdx++] = static_cast<uint8_t>(id);
    }
    for (int i = SpeciesCount - 1; i > 0; --i) std::swap(pool[i], pool[random() % (i + 1)]);
    int puffersInTank = 0;
    for (int i = 0; i < N; ++i) puffersInTank += isPuffer(pool[i]);
    // Always show two different puffer varieties, while the remaining fish
    // stay randomized across all 18 regular crayon species!
    for (int i = N; i < SpeciesCount && puffersInTank < 2; ++i) {
        if (!isPuffer(pool[i])) continue;
        int replace = N - 1;
        while (replace >= 0 && isPuffer(pool[replace])) --replace;
        if (replace >= 0) { std::swap(pool[replace], pool[i]); ++puffersInTank; }
    }
    static constexpr float initZ[N] = {0.22f, 0.54f, 0.82f, 0.30f, 0.64f, 0.88f, 0.42f, 0.74f};
    for (int i = 0; i < N; ++i) {
        fish[i] = {float(35 + i * 35), float(65 + (i % 3) * 43),
                   float(i % 2 ? -12 - i : 12 + i), float(i * 1.8), 0, .35f, pool[i]};
        fish[i].nextRest = 10 + i * 5 + random() % 7;
        fish[i].facing = fish[i].vx >= 0 ? 1.0f : -1.0f;
        fish[i].yaw3D = fish[i].vx >= 0 ? 0.0f : 3.1415926f;
        fish[i].gaitPhase = float(i) * 0.93f;
        fish[i].breathePhase = float(i) * 1.37f;
        fish[i].z = fish[i].zTarget = initZ[i % N];
        fish[i].nextZChange = 3.0f + float(i) * 0.85f;
    }
    // v26.1 Staggered trio of slender crayon Chinanago garden eels with airy breathing room!
    eels[0] = {170.0f, 223.0f, 17.0f, 0.0f, 0.0f, 0.0f, -0.8f, 0};
    eels[1] = {186.0f, 225.0f, 23.0f, 1.9f, 0.0f, 0.0f,  0.8f, 1};
    eels[2] = {201.0f, 222.0f, 15.0f, 3.6f, 0.0f, 0.0f,  0.8f, 0};
    // 2 subtle corner glass-mist patches (form gently after ~16-20 min if enabled).
    mist[0] = {44.0f, 108.0f, 29.0f, 25.0f, 0.0f};
    mist[1] = {276.0f, 102.0f, 28.0f, 24.0f, 0.0f};
    nextMistIn = 960.0f + float(random() % 240);
    nextWonderIn = 48.0f + float(random() % 30);
    nextRainIn = 1500.0f + float(random() % 600); // ~25-35 min (~30 min avg) natural rain cadence
    catRng = (seed ? (seed ^ 0x3DCA7999u) : 0x3DCA7999u);
    bubbleCat.nextIn = 115.0f + float(catRand() % 60u);
    // v26.0 Free-Roaming Golden Snail starts naturally across LeftWall, Floor, or RightWall (seed-varied!)
    const uint32_t snailStart = seed % 3u;
    if (snailStart == 0u) {
        snail.surface = 0; snail.x = 11.0f; snail.y = 146.0f; snail.dir = -1;
    } else if (snailStart == 1u) {
        snail.surface = 1; snail.x = 128.0f + float(seed % 64u); snail.y = 231.0f; snail.dir = (seed & 1u) ? 1 : -1;
    } else {
        snail.surface = 2; snail.x = float(W - 11); snail.y = 148.0f; snail.dir = 1;
    }
}

size_t Scene::fishSpriteCachePixels() {
    size_t total = 0;
    for (int id = 0; id < TotalSpeciesCount; ++id) {
        const auto &s = fish_sprites::sprites[id];
        const int h = s.displayHeight;
        const int w = std::max(1, int(s.width * h / s.height + .5f));
        total += size_t(w) * size_t(h);
    }
    return total;
}

size_t Scene::propSpriteCachePixels() {
    using namespace prop_sprites;
    const PropSprite *list[7] = {&cave, &grass_left, &grass_right, &waterweed, &clam_closed, &clam_open, &crab};
    size_t total = 0;
    for (const auto *s : list) total += size_t(s->width) * size_t(s->height);
    return total;
}

size_t Scene::hotPropSramPixels() {
    using namespace prop_sprites;
    const PropSprite *list[4] = {&cave, &grass_left, &grass_right, &waterweed};
    size_t total = 0;
    for (const auto *s : list) {
        for (int y = 0; y < s->height; ++y) {
            const uint32_t *row = s->pixels + y * s->width;
            int minX = s->width, maxX = -1;
            for (int x = 0; x < s->width; ++x) {
                if (row[x] >= 0x10000u) {
                    if (x < minX) minX = x;
                    maxX = x;
                }
            }
            if (maxX >= minX) total += size_t(maxX - minX + 1);
        }
    }
    return total;
}

void Scene::setActiveFishSramCache(uint32_t *buffer, size_t capacityPixels) {
    (void)buffer;
    (void)capacityPixels;
}

void Scene::setHotPropSramCache(uint32_t *buffer, size_t capacityPixels) {
    hotPropCacheReady = false;
    for (int i = 0; i < 4; ++i) hotPropCache[i] = {};
    if (!buffer || capacityPixels < hotPropSramPixels()) return;
    using namespace prop_sprites;
    const PropSprite *list[4] = {&cave, &grass_left, &grass_right, &waterweed};
    size_t offset = 0;
    for (int i = 0; i < 4; ++i) {
        auto &tp = hotPropCache[i];
        tp.w = list[i]->width;
        tp.h = list[i]->height;
        tp.pixels = buffer + offset;
        size_t localOff = 0;
        for (int y = 0; y < tp.h && y < 88; ++y) {
            const uint32_t *row = list[i]->pixels + y * tp.w;
            int minX = tp.w, maxX = -1;
            for (int x = 0; x < tp.w; ++x) {
                if (row[x] >= 0x10000u) {
                    if (x < minX) minX = x;
                    maxX = x;
                }
            }
            if (maxX >= minX) {
                tp.rowMinX[y] = static_cast<uint8_t>(minX);
                tp.rowMaxX[y] = static_cast<uint8_t>(maxX);
                tp.rowOff[y] = static_cast<uint16_t>(localOff);
                const size_t span = size_t(maxX - minX + 1);
                std::copy_n(row + minX, span, buffer + offset + localOff);
                localOff += span;
            } else {
                tp.rowMinX[y] = 255;
                tp.rowMaxX[y] = 0;
                tp.rowOff[y] = 0;
            }
        }
        offset += localOff;
    }
    hotPropCacheReady = true;
}

void Scene::setFishSpriteCache(uint32_t *buffer, size_t capacityPixels) {
    (void)buffer;
    (void)capacityPixels;
}

void Scene::setPropSpriteCache(uint32_t *buffer, size_t capacityPixels) {
    propCacheReady = false;
    if (!buffer || capacityPixels < propSpriteCachePixels()) return;
    using namespace prop_sprites;
    const PropSprite *list[7] = {&cave, &grass_left, &grass_right, &waterweed, &clam_closed, &clam_open, &crab};
    size_t offset = 0;
    for (int i = 0; i < 7; ++i) {
        const size_t n = size_t(list[i]->width) * size_t(list[i]->height);
        const uint32_t *src = list[i]->pixels;
        if (!src) return;
        std::copy_n(src, n, buffer + offset);
        propCache[i] = {list[i]->width, list[i]->height, buffer + offset};
        offset += n;
    }
    v4_sprites::ensureV4SpritesSlab();
    propCacheReady = true;
}

void Scene::unlockCharm(uint8_t charmIndex) {
    if (charmIndex >= SeabedCharmCount) return;
    const uint8_t bit = static_cast<uint8_t>(1u << charmIndex);
    if (!(unlockedCharms & bit)) {
        unlockedCharms |= bit;
        wonderDirty = true;
        unreadDiscovery = true;
    }
}

bool Scene::isCharmUnlocked(uint8_t charmIndex) const {
    return charmIndex < SeabedCharmCount && (unlockedCharms & (1u << charmIndex)) != 0;
}

bool Scene::isCharmEquipped(uint8_t charmIndex) const {
    return charmIndex < SeabedCharmCount && (equippedCharmsMask & (1u << charmIndex)) != 0;
}

void Scene::syncLegacyEquippedCharm() {
    equippedCharmsMask &= uint8_t(unlockedCharms & ((1u << SeabedCharmCount) - 1u));
    if (lastFocusCharm < SeabedCharmCount && (equippedCharmsMask & (1u << lastFocusCharm))) {
        equippedCharm = uint8_t(lastFocusCharm + 1u);
        return;
    }
    equippedCharm = 0;
    for (uint8_t i = 0; i < SeabedCharmCount; ++i) {
        if (equippedCharmsMask & (1u << i)) {
            equippedCharm = uint8_t(i + 1u);
            lastFocusCharm = i;
            break;
        }
    }
}

void Scene::setEquippedCharmsMask(uint8_t mask, bool markDirty) {
    const uint8_t valid = uint8_t(mask & unlockedCharms & ((1u << SeabedCharmCount) - 1u));
    if (draggedCharmIdx >= 0 && !(valid & (1u << draggedCharmIdx))) draggedCharmIdx = -1;
    for (uint8_t i = 0; i < SeabedCharmCount; ++i) {
        if (!(valid & (1u << i))) {
            charms[i].settling = false;
            charms[i].animAge = -1.0f;
        }
    }
    equippedCharmsMask = valid;
    syncLegacyEquippedCharm();
    if (markDirty) { wonderDirty = true; sceneryDirty = true; }
}

void Scene::setCharmItemX(unsigned idx, float x) {
    if (idx >= SeabedCharmCount) return;
    charms[idx].x = clampf(x, 22.0f, float(W - 22));
    const float landY = clampf(sandFrontLipY(charms[idx].x) - 1.0f, sandMidSlopeY(charms[idx].x) + 2.0f, 232.0f);
    charms[idx].y = charms[idx].targetY = landY;
    charms[idx].settling = false;
    charms[idx].fallVelocity = 0.0f;
}

uint8_t Scene::activeCharmAnimKind() const {
    for (uint8_t i = 0; i < SeabedCharmCount; ++i) {
        if (charms[i].animAge >= 0.0f) return uint8_t(i + 1u);
    }
    return 0;
}

bool Scene::equipCharm(uint8_t charmSlot) {
    if (charmSlot == 0) {
        if (equippedCharmsMask != 0 || equippedCharm != 0) {
            equippedCharmsMask = 0;
            equippedCharm = 0;
            draggedCharmIdx = -1;
            for (auto &c : charms) { c.settling = false; c.animAge = -1.0f; }
            wonderDirty = true;
            sceneryDirty = true;
        }
        return true;
    }
    if (charmSlot > SeabedCharmCount || !isCharmUnlocked(charmSlot - 1)) return false;
    const uint8_t idx = uint8_t(charmSlot - 1u);
    equippedCharmsMask = static_cast<uint8_t>(1u << idx);
    lastFocusCharm = idx;
    syncLegacyEquippedCharm();
    wonderDirty = true;
    sceneryDirty = true;
    emitSound(SoundEvent::FishHappy);
    return true;
}

bool Scene::toggleCharm(uint8_t charmIndex) {
    if (charmIndex >= SeabedCharmCount || !isCharmUnlocked(charmIndex)) return false;
    const uint8_t bit = static_cast<uint8_t>(1u << charmIndex);
    if (equippedCharmsMask & bit) {
        equippedCharmsMask &= static_cast<uint8_t>(~bit);
        if (draggedCharmIdx == int(charmIndex)) draggedCharmIdx = -1;
        charms[charmIndex].settling = false;
        charms[charmIndex].animAge = -1.0f;
        syncLegacyEquippedCharm();
        wonderDirty = true;
        sceneryDirty = true;
        emitSound(SoundEvent::TapWater);
    } else {
        equippedCharmsMask |= bit;
        lastFocusCharm = charmIndex;
        // Gently drop newly placed charm into an airy spot so it lands with golden sand puffs!
        auto &c = charms[charmIndex];
        bool crowded = false;
        for (uint8_t k = 0; k < SeabedCharmCount; ++k) {
            if (k != charmIndex && (equippedCharmsMask & (1u << k)) && fabsf(charms[k].x - c.x) < 28.0f) {
                crowded = true;
                break;
            }
        }
        if (crowded) {
            static constexpr float defaultSlots[SeabedCharmCount] = {112.0f, 146.0f, 212.0f, 258.0f};
            c.x = defaultSlots[charmIndex];
        }
        const float landY = clampf(sandFrontLipY(c.x) - 1.0f, sandMidSlopeY(c.x) + 2.0f, 232.0f);
        c.targetY = landY;
        c.y = landY - 34.0f;
        c.fallVelocity = 0.0f;
        c.settling = true;
        c.animAge = -1.0f;
        syncLegacyEquippedCharm();
        wonderDirty = true;
        sceneryDirty = true;
        layoutDirty = true;
        emitSound(SoundEvent::FishHappy);
    }
    return true;
}

void Scene::setPropMask(uint8_t mask, bool markDirty) {
    seabedPropMask = mask;
    if (!propEnabled(PropCrab)) { crabDragged = crabSettling = false; crabTargetFood = -1; }
    if (!propEnabled(PropHermit)) { hermit.spareActive = false; }
    if (!propEnabled(PropSnail)) { snail.dragged = snail.falling = false; }
    if (!propEnabled(PropClam)) { clamDragged = clamSettling = false; }
    if (!propEnabled(PropAnemone)) { anemoneDragged = anemoneSettling = false; }
    if (!propEnabled(PropChest)) { chestDragged = chestSettling = false; }
    if (!propEnabled(PropAirStone)) {
        airStoneDragged = airStoneSettling = false;
        for (auto &b : airBubbles) b.active = false;
    }
    if (markDirty) sceneryDirty = true;
}

bool Scene::toggleProp(uint8_t propIdx) {
    if (propIdx >= 8) return false;
    const uint8_t bit = static_cast<uint8_t>(1u << propIdx);
    const bool nowOn = (seabedPropMask & bit) == 0;
    setPropMask(nowOn ? uint8_t(seabedPropMask | bit) : uint8_t(seabedPropMask & ~bit), true);
    if (nowOn) {
        if (bit == PropCrab) spawnSandBurst(crabX, float(CrabBottomY), 3, 14.0f);
        else if (bit == PropHermit) spawnSandBurst(hermit.x, hermit.y, 3, 12.0f);
        else if (bit == PropEels) {
            for (int ei = 0; ei < GardenEelCount; ++ei) { eels[ei].retract = 0.85f; eels[ei].hideUntil = 0.0f; }
            spawnSandBurst(eels[1].x, eels[1].y, 4, 15.0f);
        } else if (bit == PropClam) spawnSandBurst(clamX, ClamDefaultY, 4, 14.0f);
        else if (bit == PropAnemone) { anemoneBounce = 0.85f; spawnSandBurst(anemoneX, AnemoneDefaultY, 3, 12.0f); }
        else if (bit == PropChest) spawnSandBurst(chestX, 222.0f, 3, 14.0f);
        else if (bit == PropAirStone) spawnSandBurst(airStoneX, AirStoneDefaultY, 3, 12.0f);
        emitSound(SoundEvent::FishHappy);
    } else {
        emitSound(SoundEvent::TapWater);
    }
    return true;
}

void Scene::setDailySceneryRotate(bool enabled, bool markDirty) {
    dailySceneryRotate = enabled;
    if (markDirty) sceneryDirty = true;
}

bool Scene::toggleDailySceneryRotate() {
    dailySceneryRotate = !dailySceneryRotate;
    sceneryDirty = true;
    emitSound(SoundEvent::TapWater);
    return dailySceneryRotate;
}

void Scene::randomizeSceneryOnly(bool celebratory) {
    // Pick a clean, breathable seabed lineup: 2 critters (of 4) + 2..3 props (of 4) + 1..2 unlocked charms!
    uint8_t newMask = 0;
    auto shuffle4 = [&](uint8_t arr[4]) {
        for (int i = 3; i > 0; --i) {
            const int j = int(random() % uint32_t(i + 1));
            std::swap(arr[i], arr[j]);
        }
    };
    for (int attempt = 0; attempt < 4; ++attempt) {
        uint8_t critters[4] = {PropCrab, PropHermit, PropSnail, PropEels};
        uint8_t props[4] = {PropClam, PropAnemone, PropChest, PropAirStone};
        shuffle4(critters);
        shuffle4(props);
        const int propCnt = 2 + int(random() % 2); // 2 or 3 props for airy balance
        uint8_t cand = uint8_t(critters[0] | critters[1]);
        for (int k = 0; k < propCnt; ++k) cand |= props[k];
        newMask = cand;
        if (newMask != seabedPropMask) break;
    }
    setPropMask(newMask, true);

    // Pick 1..2 unlocked souvenir charms randomly (or leave open ~20% of the time if only 1 unlocked)
    uint8_t unlockedList[SeabedCharmCount]{};
    int unCnt = 0;
    for (uint8_t i = 0; i < SeabedCharmCount; ++i) {
        if (isCharmUnlocked(i)) unlockedList[unCnt++] = i;
    }
    uint8_t newCharmMask = 0;
    if (unCnt > 0) {
        for (int i = unCnt - 1; i > 0; --i) {
            const int j = int(random() % uint32_t(i + 1));
            std::swap(unlockedList[i], unlockedList[j]);
        }
        const int pickCnt = (unCnt >= 2 && (random() % 3u) == 0u) ? 2 : 1;
        for (int k = 0; k < pickCnt; ++k) newCharmMask |= uint8_t(1u << unlockedList[k]);
        static constexpr float airySpots[4] = {74.0f, 134.0f, 206.0f, 260.0f};
        for (int k = 0; k < pickCnt; ++k) {
            const uint8_t ci = unlockedList[k];
            charms[ci].x = clampf(airySpots[(ci + k) & 3] + float(int(random() % 17) - 8), 32.0f, float(W - 32));
            const float landY = clampf(sandFrontLipY(charms[ci].x) - 1.0f, sandMidSlopeY(charms[ci].x) + 2.0f, 232.0f);
            charms[ci].targetY = landY;
            charms[ci].y = celebratory ? (landY - 26.0f - float(k) * 8.0f) : landY;
            charms[ci].settling = celebratory;
            charms[ci].fallVelocity = 0.0f;
            charms[ci].animAge = -1.0f;
        }
    }
    setEquippedCharmsMask(newCharmMask, true);
    if (propEnabled(PropEels)) {
        for (int ei = 0; ei < GardenEelCount; ++ei) { eels[ei].retract = 0.75f; eels[ei].hideUntil = 0.0f; }
    }
    if (celebratory) {
        for (int k = 0; k < 4; ++k) {
            spawnBigBubble(58.0f + k * 66.0f, 194.0f - (k % 2) * 14.0f, 5.2f, uint8_t(k % 3));
        }
        emitSound(SoundEvent::Discovery);
    }
    layoutDirty = true;
}

void Scene::toggleAllOrMinimalScenery() {
    if (seabedPropMask != AllSeabedPropsMask) {
        setPropMask(AllSeabedPropsMask, true);
        emitSound(SoundEvent::FishHappy);
    } else {
        setPropMask(0, true);
        setEquippedCharmsMask(0, true);
        emitSound(SoundEvent::TapWater);
    }
}

bool Scene::tapCave(float x, float y) {
    if (!std::isfinite(x) || !std::isfinite(y) || x < 0 || x >= W || y < 0 || y >= H) return false;
    if (caveDragged || caveSettling || !caveAtTouch(int(x), int(y))) return false;
    idleAttentionTimer = 0.0f;
    begAttentionIdx = -1;
    caveKnockBounce = 1.0f;
    emitSoundAt(SoundEvent::CaveKnock, float(caveX));
    rippleX = float(caveX);
    rippleY = float(caveY - 4);
    rippleTime = 0.42f;
    spawnTrailDot(float(caveX - 10), float(caveY - 18), -6.0f, -14.0f, 3);
    spawnTrailDot(float(caveX + 8), float(caveY - 22), 5.0f, -16.0f, 2);
    // If a fish is resting inside the cave, it peeks its adorable head out to check who knocked!
    int resident = -1;
    for (int i = 0; i < activeFishCount; ++i) {
        if (fish[i].activity == FishActivity::Hidden) { resident = i; break; }
    }
    if (resident >= 0) {
        const bool alreadyPeeking = (time < cavePeekUntil && cavePeekFishIdx == int8_t(resident));
        cavePeekFishIdx = int8_t(resident);
        cavePeekSpecies = fish[resident].species;
        cavePeekUntil = time + 2.8f;
        // Keep this resident tucked inside the cave until it finishes peeking so it can NEVER clone itself!
        fish[resident].wakeTime = std::max(fish[resident].wakeTime, cavePeekUntil + 0.35f);
        addAffection(cavePeekSpecies, alreadyPeeking ? 3 : 2);
        if (alreadyPeeking) {
            spawnHeart(float(caveX - 4), float(caveY - 10));
            emitSoundAt(SoundEvent::FishHappy, float(caveX));
        }
    } else {
        // Even if empty, gently invite the nearest swimming fish to drift over curiously (+ hearth ember puff in cold weather!)
        if (isColdWeatherActive()) {
            spawnTrailDot(float(caveX - 2), float(caveY + 6), -5.0f, -15.0f, 3);
            spawnTrailDot(float(caveX + 3), float(caveY + 4),  4.0f, -18.0f, 3);
            spawnTrailDot(float(caveX),     float(caveY + 2),  0.0f, -21.0f, 1);
        }
        rallyX = float(caveX - 28);
        rallyY = float(caveY - 12);
        rallyUntil = time + 2.2f;
    }
    return true;
}

void Scene::setTheme(TankTheme t) {
    const uint8_t raw = static_cast<uint8_t>(t);
    tankTheme = raw < TankThemeCount ? t : TankTheme::Sunlit;
    cachedTheme = 255;
    ecoPreset = EcoPreset::Custom;
}

void Scene::cycleTheme() {
    const uint8_t next = (static_cast<uint8_t>(tankTheme) + 1) % TankThemeCount;
    setTheme(static_cast<TankTheme>(next));
    emitSound(SoundEvent::TapWater);
}

void Scene::startPomodoro(uint8_t minutes) {
    if (minutes == 0) { stopPomodoro(); return; }
    pomoIsShort = false;
    activePomoMinutes = minutes;
    pomoTotal = float(minutes) * 60.0f;
    pomoRemaining = pomoTotal;
    pomoBreakTotal = 0.0f;
    pomoBreakRemaining = 0.0f;
    pomoDoneUntil = 0.0f;
    shortDoneUntil = 0.0f;
    breakDoneUntil = -1.0f;
    // v23.0 Zen Focus Immersion Auto-Link (for real >=5m Pomodoro sessions, zero UI clutter!):
    // - Slips PureViewMode::Off -> ClockOnly (clean distraction-free water + centered hourglass pill)
    // - If soundscape is Off AND NOT manually muted, fades in cozy OceanFlow/RainNight focus ambience
    // - Always restores original settings cleanly on finish or cancel unless user overrides mid-session!
    if (minutes >= 5) {
        if (!focusAutoPure && pureViewMode == PureViewMode::Off) {
            focusSavedPureView = pureViewMode;
            focusAutoPure = true;
            pureViewMode = PureViewMode::ClockOnly;
            hudPeekUntil = 0.0f;
        }
        if (!focusAutoAmb && ambMode == AmbientMode::Off && !manualMuted) {
            focusSavedAmbMode = ambMode;
            focusAutoAmb = true;
            ambMode = quiet ? AmbientMode::RainNight : AmbientMode::OceanFlow;
        }
    }
    emitSound(SoundEvent::TapWater);
}

void Scene::startShortTimer(uint8_t minutes) {
    if (minutes == 0) { stopPomodoro(); return; }
    pomoIsShort = true;
    activePomoMinutes = minutes;
    pomoTotal = float(minutes) * 60.0f;
    pomoRemaining = pomoTotal;
    pomoBreakTotal = 0.0f;
    pomoBreakRemaining = 0.0f;
    pomoDoneUntil = 0.0f;
    shortDoneUntil = 0.0f;
    breakDoneUntil = -1.0f;
    emitSound(SoundEvent::TapWater);
}

void Scene::restoreFocusImmersion() {
    if (focusAutoPure) {
        pureViewMode = focusSavedPureView;
        focusAutoPure = false;
    }
    if (focusAutoAmb) {
        if (!manualMuted) ambMode = focusSavedAmbMode;
        focusAutoAmb = false;
    }
}

void Scene::stopPomodoro() {
    pomoTotal = 0.0f;
    pomoRemaining = 0.0f;
    pomoBreakTotal = 0.0f;
    pomoBreakRemaining = 0.0f;
    activePomoMinutes = 0;
    pomoIsShort = false;
    restoreFocusImmersion();
}

uint16_t Scene::pomodoroRemainingSec() const {
    if (pomoRemaining <= 0.0f) return 0;
    return static_cast<uint16_t>(ceilf(pomoRemaining));
}

float Scene::pomodoroProgress() const {
    if (pomoTotal <= 0.0f || pomoRemaining <= 0.0f) return 0.0f;
    return clampf(1.0f - pomoRemaining / pomoTotal, 0.0f, 1.0f);
}

uint16_t Scene::pomodoroBreakRemainingSec() const {
    if (pomoBreakRemaining <= 0.0f) return 0;
    return static_cast<uint16_t>(ceilf(pomoBreakRemaining));
}

float Scene::pomodoroBreakProgress() const {
    if (pomoBreakTotal <= 0.0f || pomoBreakRemaining <= 0.0f) return 0.0f;
    return clampf(1.0f - pomoBreakRemaining / pomoBreakTotal, 0.0f, 1.0f);
}

void Scene::onDeskKnock() {
    deskKnockUntil = time + 2.8f;
    rippleX = 160.0f;
    rippleY = 118.0f;
    rippleTime = 0.72f;
    emitSound(SoundEvent::GlassTap);
    spawnShockWave(160.0f, 118.0f, 44.0f, 0, 0.65f);
    spawnPopBurst(160.0f, 118.0f, 0);
    for (int i = 0; i < activeFishCount; ++i) {
        auto &f = fish[i];
        if (f.activity == FishActivity::Swim) {
            f.zTarget = 0.92f; // Glide curiously forward to peek through the front glass!
            f.reactionUntil = std::max(f.reactionUntil, time + 2.2f);
            setFishMood(f, (i & 1) ? FishMood::Question : FishMood::Note, 1.9f);
        } else if (f.activity == FishActivity::PeekGrass) {
            f.wakeTime = std::min(f.wakeTime, time + 0.25f);
        }
    }
}

float Scene::snowglobeLift() const {
    if (time >= snowglobeUntil || time < snowglobeStart) return 0.0f;
    const float dur = std::max(0.1f, snowglobeUntil - snowglobeStart);
    const float frac = clampf((time - snowglobeStart) / dur, 0.0f, 1.0f);
    return sinf(frac * 3.14159265f);
}

void Scene::triggerSnowglobe() {
    snowglobeStart = time;
    snowglobeUntil = time + 6.5f;
    emitSound(SoundEvent::MermaidChime);
    spawnShockWave(160.0f, 120.0f, 88.0f, 1, 1.05f);
    for (int k = 0; k < 5; ++k) {
        spawnPopBurst(48.0f + k * 56.0f, 188.0f - (k % 2) * 18.0f, 2);
    }
    int rollers = 0;
    for (int i = 0; i < activeFishCount; ++i) {
        auto &f = fish[i];
        if (f.activity != FishActivity::Swim) continue;
        f.reactionUntil = std::max(f.reactionUntil, time + 4.5f);
        setFishMood(f, (i % 2 == 0) ? FishMood::Question : FishMood::Note, 2.6f);
        if (rollers < 2 && f.quirk == FishQuirk::None) {
            triggerFishTrick(rollers == 0 ? FishQuirk::LoopRoll : FishQuirk::HorizontalTwirl, i);
            ++rollers;
        }
    }
}

bool Scene::tapWater(float x, float y) {
    if (!std::isfinite(x) || !std::isfinite(y) || x < 0 || x >= W || y < 0 || y >= H) return false;
    if (breathingActive()) {
        stopBreathingGuide();
        return true;
    }
    if (laserActive()) {
        moveLaserToy(x, y);
        return true;
    }
    if (shootingStarActive() && wishOnShootingStar(x, y)) return true;
    if (tapMoonReflection(x, y)) return true;
    // v26.0 Tapping open sandy seabed kicks up golden sand & attracts curious fish/crab!
    if (y >= 204.0f) return pokeSandAt(x, y);
    const float sincePrev = time - lastWaterTapTime;
    if (sincePrev >= 0.0f && sincePrev <= 1.6f) {
        feedSpreeUntil = std::max(feedSpreeUntil, time + 1.6f);
    }
    lastWaterTapTime = time;
    return feed(x, y);
}

unsigned Scene::activeBabies() const {
    unsigned n = 0;
    for (const auto &b : babies) n += b.active;
    return n;
}

BreedingStyle Scene::speciesBreedingStyle(uint8_t sp) {
    return sp < TotalSpeciesCount ? kSpeciesBreedMeta[sp].style : BreedingStyle::None;
}

BabyFollowStyle Scene::speciesBabyFollowStyle(uint8_t sp) {
    return sp < TotalSpeciesCount ? kSpeciesBreedMeta[sp].follow : BabyFollowStyle::None;
}

uint8_t Scene::speciesBreedingWeight(uint8_t sp) {
    return sp < TotalSpeciesCount ? kSpeciesBreedMeta[sp].weight : 0u;
}

EggNestKind Scene::eggClutchNestKind() const {
    if (!eggs.active) return EggNestKind::Grass;
    switch (speciesBreedingStyle(eggs.species)) {
        case BreedingStyle::BubbleNest:
            return EggNestKind::BubbleNest;
        case BreedingStyle::AnemoneOrCave:
            return propEnabled(PropAnemone) ? EggNestKind::Anemone : EggNestKind::Cave;
        case BreedingStyle::CaveEggs:
            return EggNestKind::Cave;
        default:
            return EggNestKind::Grass;
    }
}

void Scene::syncBabies() {
    // Only biologically parenting/schooling species spawn 3-star companion babies
    // (never already-baby Beluga/Sea Turtle or broadcast spawners!), prioritizing natural doting parents.
    int chosen[MaxBabyFish];
    int chosenCount = 0;
    bool used[N]{};
    for (int slot = 0; slot < MaxBabyFish; ++slot) {
        int bestIdx = -1;
        int bestScore = -1;
        for (int i = 0; i < activeFishCount && i < N; ++i) {
            if (used[i]) continue;
            const auto &parent = fish[i];
            if (affectionStars(parent.species) < 3) continue;
            if (speciesBabyFollowStyle(parent.species) == BabyFollowStyle::None) continue;
            // Slight sticky bonus if already assigned to an active baby slot so babies don't flicker!
            bool alreadyActive = false;
            for (const auto &eb : babies) {
                if (eb.active && eb.parentIdx == uint8_t(i) && eb.species == parent.species) {
                    alreadyActive = true;
                    break;
                }
            }
            const int sc = int(speciesBreedingWeight(parent.species)) * 2 + (alreadyActive ? 16 : 0);
            if (sc > bestScore) { bestScore = sc; bestIdx = i; }
        }
        if (bestIdx < 0) break;
        used[bestIdx] = true;
        chosen[chosenCount++] = bestIdx;
    }

    int slot = 0;
    for (int c = 0; c < chosenCount && slot < MaxBabyFish; ++c) {
        const int i = chosen[c];
        const auto &parent = fish[i];
        auto &b = babies[slot];
        if (!b.active || b.species != parent.species || b.parentIdx != uint8_t(i)) {
            b.active = true;
            b.parentIdx = uint8_t(i);
            b.species = parent.species;
            const float back = parent.vx >= 0 ? -16.0f : 16.0f;
            b.x = clampf(parent.x + back, 20.0f, float(W - 20));
            b.y = clampf(parent.y + 5.0f, 38.0f, 190.0f);
            b.vx = parent.vx;
            b.phase = parent.phase + 1.4f;
            b.facing = b.vx >= 0 ? 1.0f : -1.0f;
        }
        ++slot;
    }
    for (; slot < MaxBabyFish; ++slot) babies[slot].active = false;
}

void Scene::stepBabies(float dt) {
    syncBabies();
    for (auto &b : babies) {
        if (!b.active) continue;
        if (b.parentIdx >= activeFishCount) { b.active = false; continue; }
        const auto &parent = fish[b.parentIdx];
        if (parent.activity != FishActivity::Swim) continue;
        const BabyFollowStyle fStyle = speciesBabyFollowStyle(b.species);
        const bool joinPet = time < parent.petBlissUntil && stirring;
        if (joinPet) {
            b.petJoinUntil = std::max(b.petJoinUntil, time + 1.2f);
            b.wandering = false;
        }
        // Mischievous baby fish occasionally wanders off to peek at Crab, Anemone, or Pearl Clam until Mom/Dad herds it back!
        if (b.wandering) {
            const float pdx = parent.x - b.x, pdy = parent.y - b.y;
            if (time >= b.wanderUntil || pdx * pdx + pdy * pdy < 26.0f * 26.0f) {
                b.wandering = false;
                if (pdx * pdx + pdy * pdy < 30.0f * 30.0f) {
                    spawnHeart((parent.x + b.x) * 0.5f, std::min(parent.y, b.y) - 10.0f);
                    setFishMood(fish[b.parentIdx], FishMood::Heart, 1.8f);
                    ++socialMoments;
                }
            }
        } else if (!quiet && !stirring && time > 22.0f && fStyle != BabyFollowStyle::SideHug &&
                   (random() % 1100) == 0 && fabsf(parent.x - crabX) > 48.0f) {
            b.wandering = true;
            b.wanderUntil = time + 5.0f;
            if (fStyle == BabyFollowStyle::AnemoneStay && propEnabled(PropAnemone)) {
                b.wanderX = clampf(anemoneX, 30.0f, float(W - 30));
                b.wanderY = clampf(anemoneY - 22.0f, 150.0f, 190.0f);
            } else {
                const bool toCrab = (random() & 1) == 0;
                b.wanderX = clampf(toCrab ? crabX : clamX, 34.0f, float(W - 34));
                b.wanderY = 178.0f;
            }
            setFishMood(fish[b.parentIdx], FishMood::Surprised, 1.4f);
        }
        const float dir = parent.vx >= 0 ? 1.0f : -1.0f;
        const float tailGap = (b.species == 0 || b.species == 2 || b.species == 5 || b.species == 19 || b.species == 20)
            ? 26.0f
            : ((b.species == 8 || b.species == 11 || b.species == 21) ? 23.0f : 19.0f);
        float followTx = clampf(parent.x - dir * tailGap, 20.0f, float(W - 20));
        float followTy = clampf(parent.y + 5.0f + fastSin(time * 2.8f + b.phase) * 3.5f, 38.0f, 190.0f);
        // v43.6 Playful Baby Fish also eagerly zip through any nearby Beluga Bubble Ring!
        if (!quiet && !b.wandering && time >= b.happyUntil) {
            for (const auto &ring : bubbleRings) {
                if (!ring.active) continue;
                const float rdx = ring.x - b.x, rdy = ring.y - b.y;
                const float d2 = rdx * rdx + rdy * rdy;
                if (d2 < 52.0f * 52.0f) {
                    followTx = ring.x;
                    followTy = ring.y;
                    if (d2 < 16.0f * 16.0f) {
                        b.happyUntil = time + 1.8f;
                        b.spinUntil = std::max(b.spinUntil, time + 0.85f);
                        spawnHeart(ring.x, std::max(28.0f, ring.y - 6.0f));
                        emitSoundAt(SoundEvent::BabyGiggle, ring.x);
                    }
                    break;
                }
            }
        }
        if (fStyle == BabyFollowStyle::SideHug) {
            // Discus (#9) iconic flank-hugging parenting: baby snuggles closely right beside parent's side!
            followTx = clampf(parent.x - dir * 5.0f + fastSin(time * 2.2f + b.phase) * 3.5f, 20.0f, float(W - 20));
            followTy = clampf(parent.y + 3.5f + fastSin(time * 3.1f + b.phase) * 2.4f, 38.0f, 190.0f);
        } else if (fStyle == BabyFollowStyle::SchoolMate) {
            // Neon Tetra (#7) crisp parallel schooling wingmate formation!
            followTx = clampf(parent.x - dir * 11.0f, 20.0f, float(W - 20));
            followTy = clampf(parent.y - 6.0f + fastSin(time * 3.4f + b.phase) * 2.0f, 38.0f, 190.0f);
        } else if (fStyle == BabyFollowStyle::AnemoneStay && propEnabled(PropAnemone) &&
                   ((parent.x - anemoneX) * (parent.x - anemoneX) + (parent.y - (anemoneY - 22.0f)) * (parent.y - (anemoneY - 22.0f))) < 62.0f * 62.0f) {
            // Clownfish (#3) baby playfully hovers right over the cozy pink Anemone whenever parent visits!
            followTx = clampf(anemoneX + fastSin(time * 2.6f + b.phase) * 11.0f, 22.0f, float(W - 22));
            followTy = clampf(anemoneY - 24.0f + fastCos(time * 3.0f + b.phase) * 4.5f, 146.0f, 192.0f);
        }
        // v43.3 Parent-Child Care Feeding Theater: baby eagerly darts for parent's shared golden crumb!
        if (b.treatActive) {
            b.treatAge += dt;
            b.treatX = clampf(b.treatX + b.treatVx * dt, 20.0f, float(W - 20));
            b.treatY = clampf(b.treatY + b.treatVy * dt, 36.0f, 194.0f);
            b.treatVx *= std::max(0.0f, 1.0f - dt * 1.35f);
            b.treatVy = clampf(b.treatVy + 4.5f * dt, -14.0f, 10.0f);
            const float cdx = b.treatX - b.x, cdy = b.treatY - b.y;
            if (cdx * cdx + cdy * cdy <= 11.5f * 11.5f) {
                b.treatActive = false;
                b.spinUntil = time + 1.05f;
                b.happyUntil = time + 2.8f;
                spawnHeart(clampf(b.x, 14.0f, float(W - 14)), std::max(34.0f, b.y - 10.0f));
                spawnPopBurst(b.x, b.y - 2.0f, 0);
                emitSoundAt(SoundEvent::BabyGiggle, b.x);
                ++socialMoments;
            } else if (b.treatAge >= 3.8f) {
                b.treatActive = false;
            }
        }
        const float tx = b.treatActive ? b.treatX
            : b.wandering ? b.wanderX
            : (time < b.petJoinUntil && stirring)
            ? clampf(stirX + (b.x >= stirX ? 14.0f : -14.0f), 20.0f, float(W - 20))
            : followTx;
        const float ty = b.treatActive ? b.treatY
            : b.wandering ? b.wanderY
            : (time < b.petJoinUntil && stirring)
            ? clampf(stirY + 6.0f + fastSin(time * 4.5f + b.phase) * 3.0f, 38.0f, 190.0f)
            : followTy;
        const float chaseGain = b.treatActive ? 3.9f : (fStyle == BabyFollowStyle::SideHug ? 3.4f : 2.6f);
        const float chaseCap = b.treatActive ? 54.0f : 42.0f;
        const float desiredVx = clampf((tx - b.x) * chaseGain, -chaseCap, chaseCap);
        b.vx += (desiredVx - b.vx) * std::min(1.0f, dt * (b.treatActive ? 6.2f : 4.5f));
        b.x = clampf(b.x + b.vx * dt, 18.0f, float(W - 18));
        const float prevBy = b.y;
        b.y = clampf(b.y + (ty - b.y) * std::min(1.0f, dt * (b.treatActive ? 5.6f : (fStyle == BabyFollowStyle::SideHug ? 4.8f : 3.8f))), 36.0f, 192.0f);
        const float instVy = (dt > 1e-4f) ? clampf((b.y - prevBy) / dt, -44.0f, 44.0f) : 0.0f;
        b.vy += (instVy - b.vy) * std::min(1.0f, dt * 8.0f);
        b.phase += dt * (7.2f + fabsf(b.vx) * 0.14f);
        const float bTargetDir = (fStyle == BabyFollowStyle::SideHug && !b.wandering)
            ? dir
            : (b.vx >= 0.0f ? 1.0f : -1.0f);
        if (b.facing < bTargetDir) b.facing = std::min(bTargetDir, b.facing + dt * 13.0f);
        else if (b.facing > bTargetDir) b.facing = std::max(bTargetDir, b.facing - dt * 13.0f);
        // Cute baby fish occasionally does a goofy mini tail-chase spin!
        if (time < b.spinUntil) {
            const float pSpin = clampf((1.15f - (b.spinUntil - time)) / 1.15f, 0.0f, 1.0f);
            b.rollAngle = -(b.facing >= 0.0f ? 1.0f : -1.0f) * pSpin * 12.56637f;
            b.x = clampf(b.x + fastCos(pSpin * 12.56637f) * 28.0f * dt, 18.0f, float(W - 18));
            b.y = clampf(b.y + fastSin(pSpin * 12.56637f) * 22.0f * dt, 36.0f, 192.0f);
        } else {
            b.rollAngle = 0.0f;
            if (!quiet && time > 12.0f && (random() % 780) == 0) {
                b.spinUntil = time + 1.15f;
                spawnTrailDot(b.x, b.y - 4.0f, 0.0f, -14.0f, 1);
            }
        }
    }
}

bool Scene::replayWonder(uint8_t wonderSlot) {
    if (wonderSlot >= WonderKindCount || wonderCounts[wonderSlot] == 0) return false;
    return spawnWonder(static_cast<WonderType>(wonderSlot + 1));
}

void Scene::setAmbientMode(AmbientMode m) {
    const uint8_t raw = static_cast<uint8_t>(m);
    ambMode = raw <= 5 ? m : AmbientMode::OceanFlow;
    ecoPreset = EcoPreset::Custom;
    focusAutoAmb = false;
}

void Scene::cycleAmbientMode() {
    ambMode = static_cast<AmbientMode>((static_cast<uint8_t>(ambMode) + 1) % 6);
    ecoPreset = EcoPreset::Custom;
    focusAutoAmb = false;
    emitSound(SoundEvent::TapWater);
}

void Scene::setPureView(PureViewMode m) {
    const uint8_t raw = static_cast<uint8_t>(m);
    pureViewMode = raw <= 4 ? m : PureViewMode::Off;
    focusAutoPure = false;
    hudPeekUntil = 0.0f;
    if (pureViewMode == PureViewMode::Nightlight) {
        nightlightBoostUntil = time + 6.0f; // Gentle intro glow when entering Bedside Nightlight!
    }
}

void Scene::cyclePureView() {
    // Natural cycle: Off -> ClockOnly -> BigClock (Desk/Bedside) -> FullClean -> Nightlight -> Off
    pureViewMode = pureViewMode == PureViewMode::Off ? PureViewMode::ClockOnly
                 : pureViewMode == PureViewMode::ClockOnly ? PureViewMode::BigClock
                 : pureViewMode == PureViewMode::BigClock ? PureViewMode::FullClean
                 : pureViewMode == PureViewMode::FullClean ? PureViewMode::Nightlight
                 : PureViewMode::Off;
    focusAutoPure = false;
    hudPeekUntil = 0.0f;
    if (pureViewMode == PureViewMode::Nightlight) {
        nightlightBoostUntil = time + 6.0f;
    }
    emitSound(SoundEvent::TapWater);
}

void Scene::boostNightlight(float sec) {
    if (sec > 0.0f) nightlightBoostUntil = std::max(nightlightBoostUntil, time + sec);
}

void Scene::togglePureViewQuick() {
    pureViewMode = (pureViewMode == PureViewMode::Off) ? PureViewMode::BigClock : PureViewMode::Off;
    focusAutoPure = false;
    hudPeekUntil = 0.0f;
    emitSound(SoundEvent::TapWater);
}

void Scene::peekHud(float sec) {
    if (sec > 0.0f) hudPeekUntil = std::max(hudPeekUntil, time + sec);
}

bool Scene::clockPillVisible() const {
    if (pureViewMode == PureViewMode::BigClock || pureViewMode == PureViewMode::Nightlight) return time < hudPeekUntil;
    if (pomodoroActive()) return true;
    if (!isBubbleClockShown()) return false;
    return pureViewMode != PureViewMode::FullClean || time < hudPeekUntil;
}

bool Scene::clamAtTouch(float x, float y) const {
    return propEnabled(PropClam) && x >= 0 && x < W && y >= 0 && y < H &&
           fabsf(x - clamX) <= 24.0f && y >= clamY - 38.0f && y <= clamY + 8.0f;
}

bool Scene::anemoneAtTouch(float x, float y) const {
    return propEnabled(PropAnemone) && x >= 0 && x < W && y >= 0 && y < H &&
           fabsf(x - anemoneX) <= 20.0f && y >= anemoneY - 24.0f && y <= anemoneY + 8.0f;
}

bool Scene::crabAtTouch(float x, float y) const {
    return propEnabled(PropCrab) && x >= 0 && x < W && y >= 0 && y < H &&
           fabsf(x - crabX) <= 18.0f && y >= crabY - 22.0f && y <= crabY + 6.0f;
}

int Scene::charmIndexAtTouch(float x, float y) const {
    if (equippedCharmsMask == 0 || x < 0 || x >= W || y < 0 || y >= H) return -1;
    int best = -1;
    float bestD2 = 1e9f;
    for (int i = 0; i < SeabedCharmCount; ++i) {
        if (!(equippedCharmsMask & (1u << i))) continue;
        const float dx = x - charms[i].x, dy = y - charms[i].y;
        if (fabsf(dx) <= 16.0f && dy >= -18.0f && dy <= 12.0f) {
            const float d2 = dx * dx + dy * dy;
            if (d2 < bestD2) { bestD2 = d2; best = i; }
        }
    }
    return best;
}

bool Scene::charmAtTouch(float x, float y) const {
    return charmIndexAtTouch(x, y) >= 0;
}

bool Scene::tapCharm(float x, float y) {
    const int idx = charmIndexAtTouch(x, y);
    if (idx < 0) return false;
    auto &c = charms[idx];
    lastFocusCharm = uint8_t(idx);
    syncLegacyEquippedCharm();
    idleAttentionTimer = 0.0f;
    begAttentionIdx = -1;
    rippleX = c.x;
    rippleY = c.y - 4.0f;
    rippleTime = 0.48f;
    c.animAge = 0.0f;
    completeDailyGoal(DailyPlay);
    if (idx == 0) {
        // 1: Lucky Starfish -> cute sideways cartwheel roll across the sand!
        if (c.x > 248.0f) c.rollDir = -1;
        else if (c.x < 72.0f) c.rollDir = 1;
        else c.rollDir = -c.rollDir;
        spawnPopBurst(c.x, c.y - 6.0f, 0);
        spawnTrailDot(c.x, c.y - 4.0f, -c.rollDir * 10.0f, -12.0f, 2);
        emitSoundAt(SoundEvent::FlipWhoosh, c.x);
    } else if (idx == 1) {
        // 2: Pink Scallop -> delicate shell chime + graceful spiral of 4 pink bubbles!
        spawnPopBurst(c.x, c.y - 8.0f, 0);
        for (int i = 0; i < 4; ++i) {
            spawnTrailDot(c.x + float(i - 1.5f) * 4.0f, c.y - 8.0f - i * 4.0f,
                          float(i - 1.5f) * 5.0f, -16.0f - i * 3.0f, (i & 1) ? 3 : 2);
        }
        spawnBigBubble(c.x, c.y - 12.0f, 6.2f, 0);
        emitSoundAt(SoundEvent::MusicNote5, c.x);
    } else if (idx == 2) {
        // 3: Four-Leaf Lucky Clover -> emerald-gold luck aura + inspires a swimming fish to do a 360° flip!
        spawnShockWave(c.x, c.y - 4.0f, 34.0f, 0.72f, 1);
        for (int i = 0; i < 4; ++i) {
            spawnPetal(c.x + float(i - 1.5f) * 5.0f, c.y - 6.0f, float(i - 1.5f) * 8.0f, -14.0f, 1);
        }
        int pool[N]{};
        int cnt = 0;
        for (int i = 0; i < activeFishCount; ++i) {
            if (fish[i].activity == FishActivity::Swim && fish[i].puffHold <= 0.0f && !isPuffer(fish[i].species)) {
                pool[cnt++] = i;
            }
        }
        if (cnt > 0) {
            triggerFishTrick(FishQuirk::LoopRoll, pool[random() % cnt]);
        }
        emitSoundAt(SoundEvent::LuckyPearl, c.x);
    } else {
        // 4: Mini Drift Bottle -> wobbles warmly and pops a random floating sticker mood!
        static constexpr FishMood stickers[4] = {FishMood::Heart, FishMood::Note, FishMood::Question, FishMood::Dizzy};
        c.bottleMood = stickers[random() % 4];
        spawnPopBurst(c.x, c.y - 12.0f, 2);
        spawnTrailDot(c.x, c.y - 14.0f, 0.0f, -15.0f, 2);
        emitSoundAt(SoundEvent::BottleOpen, c.x);
    }
    return true;
}

bool Scene::triggerMusicBubbles() {
    if (!propEnabled(PropClam)) return false;
    clamOpenUntil = time + ClamOpenDuration + 2.0f;
    clamBounce = 1.0f;
    ++clamOpens;
    if (clamOpens >= 3) unlockCharm(1);
    musicNotesHit = 0;
    musicSessionUntil = time + 11.0f;
    bool lucky = false;
    if ((calDate.valid() && lastPearlDateCode != calDate.code()) || (!calDate.valid() && !dailyPearlClaimed)) {
        dailyPearlClaimed = true;
        if (calDate.valid()) { lastPearlDateCode = calDate.code(); lastPearlDirty = true; }
        luckyPearlFortune = uint8_t((calDate.valid() ? (calDate.day + calDate.month) : random()) & 3);
        luckyPearlBannerUntil = time + 4.8f;
        luckyPearlOrbAge = 0.0f;
        lucky = true;
        spawnPopBurst(clamX, clamY - 22.0f, 0);
        for (int i = 0; i < activeFishCount; ++i) {
            addAffection(fish[i].species, 4);
            if (fish[i].activity == FishActivity::Swim) setFishMood(fish[i], FishMood::Heart, 2.0f);
        }
    }
    emitSoundAt(lucky ? SoundEvent::LuckyPearl : SoundEvent::ClamOpen, clamX);
    rippleX = clamX;
    rippleY = clamY - 16.0f;
    rippleTime = 0.55f;
    // Release 8 rainbow pentatonic musical bubbles (Do Re Mi Sol La Do' Re' Mi')!
    for (int i = 0; i < 8; ++i) {
        const float bx = clampf(44.0f + i * 33.0f + float(int(random() % 9) - 4), 24.0f, float(W - 24));
        const float by = 198.0f - (i % 3) * 14.0f;
        spawnBigBubble(bx, by, 7.2f, uint8_t(i % 3), int8_t(i));
    }
    return true;
}

void Scene::setHydrateMinutes(uint8_t mins) {
    hydrateIntervalMin = (mins == 45 || mins == 60) ? mins : 0;
    if (hydrateIntervalMin == 0) {
        hydratePrompt = false;
        hydrateFishIdx = -1;
        hydrateElapsed = 0.0f;
    }
}

void Scene::cycleHydrateMinutes() {
    if (hydrateIntervalMin == 0) setHydrateMinutes(45);
    else if (hydrateIntervalMin == 45) setHydrateMinutes(60);
    else setHydrateMinutes(0);
}

void Scene::triggerHydrateReminder() {
    int bestIdx = -1, bestScore = -1;
    for (int i = 0; i < activeFishCount; ++i) {
        if (fish[i].activity != FishActivity::Swim) continue;
        const int sc = int(affection[fish[i].species]) + (fish[i].species == 20 || fish[i].species == 17 ? 15 : 0);
        if (sc > bestScore) { bestScore = sc; bestIdx = i; }
    }
    if (bestIdx < 0 && activeFishCount > 0) bestIdx = 0;
    if (bestIdx < 0) return;
    hydratePrompt = true;
    hydrateFishIdx = int8_t(bestIdx);
    hydratePromptAge = 0.0f;
    hydrateElapsed = 0.0f;
    fish[bestIdx].reactionUntil = std::max(fish[bestIdx].reactionUntil, time + 2.0f);
    emitSound(SoundEvent::HydrateCue);
}

bool Scene::tapHydratePrompt(float x, float y) {
    if (!hydratePrompt || hydrateFishIdx < 0 || hydrateFishIdx >= activeFishCount) return false;
    const auto &f = fish[hydrateFishIdx];
    const float dx = x - f.x;
    const float dy = y - (f.y - 14.0f);
    if (dx * dx + dy * dy > 42.0f * 42.0f) return false;
    hydratePrompt = false;
    hydrateFishIdx = -1;
    hydrateElapsed = 0.0f;
    hydrateDoneUntil = time + 4.0f;
    rippleX = f.x;
    rippleY = f.y;
    rippleTime = 0.52f;
    spawnPopBurst(f.x, f.y - 16.0f, 1);
    for (int i = 0; i < activeFishCount; ++i) {
        addAffection(fish[i].species, 3);
        if (fish[i].activity == FishActivity::Swim) {
            fish[i].reactionUntil = std::max(fish[i].reactionUntil, time + 2.2f);
            setFishMood(fish[i], FishMood::Heart, 2.0f);
            if (i % 2 == 0) spawnHeart(fish[i].x, fish[i].y - 12.0f);
        }
    }
    emitSound(SoundEvent::FishHappy);
    return true;
}

void Scene::setNetworkInfo(const char *ssid, int syncMinutes) {
    char nextSsid[sizeof(netSsid)]{};
    if (ssid && ssid[0]) {
        size_t n = 0;
        for (size_t i = 0; ssid[i] && n < sizeof(nextSsid) - 1; ++i) {
            const unsigned char ch = static_cast<unsigned char>(ssid[i]);
            // Preserve printable ASCII and raw UTF-8 bytes losslessly; drop only ASCII control characters.
            if (ch >= 0x20u && ch != 0x7Fu) nextSsid[n++] = static_cast<char>(ch);
        }
        nextSsid[n] = '\0';
    }
    const bool ssidChanged = (std::strncmp(netSsid, nextSsid, sizeof(netSsid)) != 0);
    std::memcpy(netSsid, nextSsid, sizeof(netSsid));
    if (syncMinutes >= 0) {
        lastSyncMin = static_cast<int16_t>(syncMinutes % 1440);
    } else if (!netSsid[0] || ssidChanged) {
        lastSyncMin = -1;
    }
}

float Scene::speciesHunger(unsigned id) const {
    for (int i = 0; i < activeFishCount; ++i) {
        if (fish[i].species == id) return fish[i].hunger;
    }
    return -1.0f;
}

void Scene::setDigestStamp(uint32_t dateCode, int16_t clockMinutes) {
    lastDigestDateCode = dateCode;
    lastDigestMin = (clockMinutes >= 0 && clockMinutes < 1440) ? clockMinutes : -1;
}

bool Scene::tankHasHungryFish() const {
    for (int i = 0; i < activeFishCount; ++i) {
        if (fish[i].hunger >= 0.72f) return true;
    }
    return false;
}

unsigned Scene::crownedFishCount() const {
    unsigned c = 0;
    for (int i = 0; i < activeFishCount; ++i) {
        if (affectionStars(fish[i].species) >= 3) ++c;
    }
    return c;
}

float Scene::pickGardenEelColonyX(float oldBaseX) {
    float bestX = clampf(oldBaseX > 160.0f ? 96.0f : 224.0f, 46.0f, 274.0f);
    float bestScore = -1e9f;
    for (int tries = 0; tries < 20; ++tries) {
        const float cand = 46.0f + float(random() % 229);
        const float dOld = fabsf(cand - oldBaseX);
        if (dOld < 46.0f) continue;
        const float dCave = fabsf(cand - float(caveX));
        const float dClam = fabsf(cand - clamX);
        const float dAnem = fabsf(cand - anemoneX);
        const float minClear = std::min(dCave - 16.0f, std::min(dClam, dAnem));
        // Add random jitter so garden eels genuinely roam across varied sandy spots rather than oscillating!
        const float score = std::min(minClear, 44.0f) + float(random() % 34);
        if (score > bestScore) { bestScore = score; bestX = cand; }
    }
    return clampf(bestX, 46.0f, 274.0f);
}

void Scene::triggerGardenEelRelocate() {
    const float newBase = pickGardenEelColonyX(eels[1].x);
    for (int ei = 0; ei < GardenEelCount; ++ei) {
        eels[ei].hideUntil = std::max(eels[ei].hideUntil, time + 2.2f + ei * 0.24f);
        eels[ei].pendingRelocate = true;
        eels[ei].targetX = clampf(newBase + float(ei - 1) * 15.0f, 36.0f, float(W - 36));
        spawnTrailDot(eels[ei].x, eels[ei].y - 3.0f, float(ei - 1) * 4.0f, -10.0f, 2);
    }
    nextEelRelocateAt = time + 26.0f + float(random() % 18);
}

bool Scene::gardenEelAtTouch(float x, float y) const {
    if (!propEnabled(PropEels) || !std::isfinite(x) || !std::isfinite(y) || x < 0 || x >= W || y < 0 || y >= H) return false;
    for (const auto &e : eels) {
        if (e.retract > 0.78f) continue;
        const float dx = x - e.x, dy = y - (e.y - e.maxH * 0.55f);
        if (fabsf(dx) <= 26.0f && fabsf(dy) <= 24.0f) return true;
    }
    return false;
}

bool Scene::tapGardenEels(float x, float y) {
    if (!propEnabled(PropEels) || !std::isfinite(x) || !std::isfinite(y) || x < 0 || x >= W || y < 0 || y >= H) return false;
    bool nearEel = false;
    for (const auto &e : eels) {
        if (e.retract > 0.78f) continue;
        const float dx = x - e.x, dy = y - (e.y - e.maxH * 0.55f);
        if (dx * dx + dy * dy <= 30.0f * 30.0f) { nearEel = true; break; }
    }
    if (!nearEel) return false;
    // Always burrow down & tunnel to a fresh random sandy clearing whenever tapped!
    const float newBase = pickGardenEelColonyX(eels[1].x);
    for (int ei = 0; ei < GardenEelCount; ++ei) {
        eels[ei].hideUntil = std::max(eels[ei].hideUntil, time + 1.9f + ei * 0.24f);
        eels[ei].pendingRelocate = true;
        eels[ei].targetX = clampf(newBase + float(ei - 1) * 15.0f, 36.0f, float(W - 36));
        spawnTrailDot(eels[ei].x, eels[ei].y - 4.0f, float(ei - 1) * 6.0f, -13.0f, 2);
        spawnSandPuff(eels[ei].x, eels[ei].y - 1.0f, float(ei - 1) * 9.0f, -15.0f);
    }
    nextEelRelocateAt = time + 26.0f + float(random() % 18);
    rippleX = eels[1].x;
    rippleY = eels[1].y - 10.0f;
    rippleTime = 0.42f;
    completeDailyGoal(DailyPlay);
    emitSoundAt(SoundEvent::CrabShy, eels[1].x);
    return true;
}

void Scene::setGlassMistEnabled(bool enabled) {
    glassMistEnabled = enabled;
    if (!enabled) {
        for (auto &m : mist) m.density = 0.0f;
    }
}

bool Scene::glassMistActive() const {
    for (const auto &m : mist) {
        if (m.density > 0.05f) return true;
    }
    return false;
}

void Scene::spawnGlassMist() {
    if (!glassMistEnabled) return;
    mist[0].density = 0.85f;
    mist[1].density = 0.78f;
    nextMistIn = 960.0f + float(random() % 240);
}

bool Scene::wipeMist(float x, float y) {
    if (!glassMistEnabled || !glassMistActive()) return false;
    bool wiped = false;
    bool windowOpened = false;
    float winX = x, winY = y;
    for (auto &m : mist) {
        if (m.density <= 0.02f) continue;
        const float dx = (x - m.x) / (m.rx + 12.0f);
        const float dy = (y - m.y) / (m.ry + 12.0f);
        if (dx * dx + dy * dy <= 1.0f) {
            const float prev = m.density;
            m.density = std::max(0.0f, m.density - 0.34f);
            wiped = true;
            if (prev > 0.15f && m.density <= 0.15f) {
                windowOpened = true;
                winX = m.x;
                winY = m.y;
            }
            spawnTrailDot(x, y, float(int(random() % 15) - 7), -14.0f, 2);
        }
    }
    if (!wiped) return false;
    idleAttentionTimer = 0.0f;
    begAttentionIdx = -1;
    // v22.0 Mist-Window Peeking Fish Easter Egg (zero-text pure visual charm!):
    // Clearing a misty patch invites the nearest swimming fish over to peek curiously through the clear glass!
    if (windowOpened) {
        int bestIdx = -1;
        float bestD2 = 1e9f;
        for (int i = 0; i < activeFishCount; ++i) {
            if (fish[i].activity != FishActivity::Swim || time < fish[i].glassPeekUntil) continue;
            const float fdx = fish[i].x - winX, fdy = fish[i].y - winY;
            const float d2 = fdx * fdx + fdy * fdy;
            if (d2 < bestD2) { bestD2 = d2; bestIdx = i; }
        }
        if (bestIdx >= 0) {
            auto &pf = fish[bestIdx];
            pf.quirk = FishQuirk::None;
            pf.quirkAnchorX = clampf(winX + (winX < float(W) * 0.5f ? 22.0f : -22.0f), 46.0f, float(W - 46));
            pf.quirkAnchorY = clampf(winY, 56.0f, 168.0f);
            pf.glassPeekUntil = std::max(pf.glassPeekUntil, time + 4.8f);
            pf.reactionUntil = std::max(pf.reactionUntil, time + 2.8f);
            setFishMood(pf, FishMood::Heart, 2.6f);
        }
    }
    if (time >= mistWipeSfxUntil) {
        mistWipeSfxUntil = time + 0.16f;
        emitSoundAt(SoundEvent::MistWipe, x);
    }
    if (!glassMistActive()) {
        // Crystal-clear glass reward: sparkles, hearts, whole-tank cheer (+3 affection) & faster wonder arrival!
        ++mistCleans;
        mistCleanUntil = time + 3.6f;
        mistBonusUntil = time + 120.0f;
        nextWonderIn = std::min(nextWonderIn, 18.0f);
        nextMistIn = 960.0f + float(random() % 240);
        completeDailyGoal(DailyPlay);
        emitSound(SoundEvent::ChimeBell);
        for (int i = 0; i < 3; ++i) {
            spawnPopBurst(72.0f + i * 88.0f, 88.0f + (i % 2) * 18.0f, uint8_t(i));
        }
        // v11.0: Freshly wiped glass leaves 2 sparkling gravity-sliding dewdrops!
        spawnGlassDewdrop(92.0f, 44.0f);
        spawnGlassDewdrop(226.0f, 52.0f);
        for (int i = 0; i < activeFishCount; ++i) {
            addAffection(fish[i].species, 3);
            if (fish[i].activity == FishActivity::Swim) {
                fish[i].reactionUntil = std::max(fish[i].reactionUntil, time + 2.4f);
                setFishMood(fish[i], FishMood::Note, 2.2f);
                if (i % 2 == 0) spawnHeart(fish[i].x, fish[i].y - 14.0f);
            }
        }
    }
    return true;
}

bool Scene::gardenEelsHidden() const {
    for (const auto &e : eels) {
        if (e.retract > 0.5f) return true;
    }
    return false;
}

void Scene::spawnInkPuff(float x, float y) {
    InkPuff *slot = &inkPuffs[0];
    for (auto &p : inkPuffs) {
        if (!p.active) { slot = &p; break; }
        if (p.age > slot->age) slot = &p;
    }
    *slot = {x, y, 0.0f, true};
}

void Scene::setFishMood(Fish &f, FishMood m, float duration) {
    f.mood = m;
    f.moodUntil = time + duration;
}

void Scene::spawnShockWave(float x, float y, float maxRadius, float duration, uint8_t style) {
    ShockWave *slot = &shockWaves[0];
    for (auto &w : shockWaves) {
        if (!w.active) { slot = &w; break; }
        if (w.age > slot->age) slot = &w;
    }
    *slot = {x, y, 0.0f, duration, maxRadius, style, true};
}

void Scene::spawnBubbleRing(float x, float y, float vx) {
    BubbleRing *slot = &bubbleRings[0];
    for (auto &r : bubbleRings) {
        if (!r.active) { slot = &r; break; }
        if (r.age > slot->age) slot = &r;
    }
    *slot = {clampf(x, 26.0f, float(W - 26)), clampf(y, 52.0f, 182.0f), vx, 7.0f, 0.0f, true};
}

void Scene::spawnPetal(float x, float y, float vx, float vy, uint8_t kind) {
    PetalSpark *slot = &petals[0];
    for (auto &pt : petals) {
        if (!pt.active) { slot = &pt; break; }
        if (pt.age > slot->age) slot = &pt;
    }
    *slot = {x, y, vx, vy, 0.0f, kind, true};
}

void Scene::spawnMiniRipple(float x, float y) {
    MiniRipple *slot = &miniRipples[0];
    for (auto &mr : miniRipples) {
        if (!mr.active) { slot = &mr; break; }
        if (mr.age > slot->age) slot = &mr;
    }
    *slot = {clampf(x, 16.0f, float(W - 16)), clampf(y, 26.0f, 44.0f), 0.0f, true};
}

unsigned Scene::activeMiniRipples() const {
    unsigned c = 0;
    for (const auto &mr : miniRipples) c += mr.active;
    return c;
}

void Scene::spawnBioGlow(float x, float y, float vx, float vy) {
    BioGlow *slot = &bioGlows[0];
    for (auto &bg : bioGlows) {
        if (!bg.active) { slot = &bg; break; }
        if (bg.age > slot->age) slot = &bg;
    }
    *slot = {clampf(x, 8.0f, float(W - 8)), clampf(y, 26.0f, 206.0f), vx, vy, 0.0f, true};
}

unsigned Scene::activeBioGlows() const {
    unsigned c = 0;
    for (const auto &bg : bioGlows) c += bg.active;
    return c;
}

bool Scene::triggerGlassPeek(int fishIdx) {
    int chosen = -1;
    if (fishIdx >= 0 && fishIdx < activeFishCount && fish[fishIdx].activity == FishActivity::Swim) {
        chosen = fishIdx;
    } else {
        uint8_t bestScore = 0;
        for (int i = 0; i < activeFishCount; ++i) {
            if (fish[i].activity != FishActivity::Swim || fish[i].puffHold > 0.0f) continue;
            if (time < fish[i].glassPeekUntil) return false;
            const uint8_t sc = uint8_t(affection[fish[i].species] + (random() % 35));
            if (chosen < 0 || sc > bestScore) { bestScore = sc; chosen = i; }
        }
    }
    if (chosen < 0) return false;
    auto &f = fish[chosen];
    f.glassPeekUntil = time + 3.8f;
    f.zTarget = 0.92f;
    f.reactionUntil = std::max(f.reactionUntil, time + 2.4f);
    f.quirkAnchorX = clampf(112.0f + float(random() % 96), 108.0f, 212.0f);
    f.quirkAnchorY = clampf(94.0f + float(random() % 38), 92.0f, 134.0f);
    setFishMood(f, affectionStars(f.species) >= 2 ? FishMood::Heart : FishMood::Question, 2.2f);
    return true;
}

bool Scene::triggerFishLoopRoll(int fishIdx) {
    return triggerFishTrick(FishQuirk::LoopRoll, fishIdx);
}

bool Scene::triggerFishTrick(FishQuirk trick, int fishIdx) {
    int chosen = -1;
    if (fishIdx >= 0 && fishIdx < activeFishCount && fish[fishIdx].activity == FishActivity::Swim) {
        chosen = fishIdx;
    } else {
        for (int i = 0; i < activeFishCount; ++i) {
            if (fish[i].activity == FishActivity::Swim && fish[i].puffHold <= 0.0f) {
                chosen = i;
                break;
            }
        }
    }
    if (chosen < 0) return false;
    auto &f = fish[chosen];
    const float fDir = f.facing >= 0.0f ? 1.0f : -1.0f;
    f.quirkMidFired = false;
    switch (trick) {
        case FishQuirk::LoopRoll: {
            // Randomly choose Upward Back-Loop (0) or Downward Dive-Loop (1), respecting top/sand headroom!
            const uint8_t dirVar = (f.y < 76.0f) ? 1u : (f.y > 148.0f ? 0u : uint8_t(random() & 1));
            f.quirk = FishQuirk::LoopRoll;
            f.quirkUntil = time + 1.16f;
            f.trickVariant = dirVar;
            f.trickStartDir = fDir;
            f.quirkAnchorX = clampf(f.x, 42.0f, float(W - 42));
            f.quirkAnchorY = clampf(f.y, dirVar ? 48.0f : 66.0f, dirVar ? 148.0f : 168.0f);
            f.rollAngle = (dirVar ? 0.02f : -0.02f) * fDir;
            f.reactionUntil = std::max(f.reactionUntil, time + 1.6f);
            setFishMood(f, FishMood::Note, 1.6f);
            spawnPopBurst(f.x, f.y - 6.0f, 0);
            return true;
        }
        case FishQuirk::TailChase: {
            const uint8_t dirVar = (f.y < 64.0f) ? 1u : (f.y > 158.0f ? 0u : uint8_t(random() & 1));
            f.quirk = FishQuirk::TailChase;
            f.quirkUntil = time + 1.50f;
            f.trickVariant = dirVar;
            f.trickStartDir = fDir;
            f.quirkAnchorX = clampf(f.x, 36.0f, float(W - 36));
            f.quirkAnchorY = clampf(f.y, 52.0f, 174.0f);
            f.rollAngle = (dirVar ? 0.02f : -0.02f) * fDir;
            setFishMood(f, FishMood::Note, 1.4f);
            return true;
        }
        case FishQuirk::HorizontalTwirl:
            // Graceful 3D left-right horizontal ballet circle (CW front-first OR CCW back-first!)
            f.quirk = FishQuirk::HorizontalTwirl;
            f.quirkUntil = time + 1.65f;
            f.trickVariant = uint8_t(random() & 1);
            f.trickStartDir = fDir;
            f.quirkAnchorX = clampf(f.x, 46.0f, float(W - 46));
            f.quirkAnchorY = clampf(f.y, 50.0f, 174.0f);
            f.trickAnchorZ = clampf(f.z, 0.28f, 0.78f);
            f.rollAngle = 0.0f;
            setFishMood(f, FishMood::Note, 1.65f);
            return true;
        case FishQuirk::FigureEight:
            // Silky horizontal '∞' figure-eight ribbon waltz (up-first OR down-first!)
            f.quirk = FishQuirk::FigureEight;
            f.quirkUntil = time + 2.05f;
            f.trickVariant = uint8_t(random() & 1);
            f.trickStartDir = fDir;
            f.quirkAnchorX = clampf(f.x, 48.0f, float(W - 48));
            f.quirkAnchorY = clampf(f.y, 58.0f, 168.0f);
            f.rollAngle = 0.0f;
            setFishMood(f, FishMood::Note, 2.05f);
            return true;
        case FishQuirk::DolphinArc: {
            // Playful double dolphin wave-hop (upward arches OR downward swoops!)
            const uint8_t dirVar = (f.y < 64.0f) ? 1u : (f.y > 162.0f ? 0u : uint8_t(random() & 1));
            f.quirk = FishQuirk::DolphinArc;
            f.quirkUntil = time + 1.70f;
            f.trickVariant = dirVar;
            f.trickStartDir = fDir;
            f.quirkAnchorX = clampf(f.x, 54.0f, float(W - 54));
            f.quirkAnchorY = clampf(f.y, 52.0f, 174.0f);
            f.rollAngle = 0.0f;
            setFishMood(f, FishMood::Note, 1.70f);
            return true;
        }
        case FishQuirk::SpyHop:
            // v29.0 Curious vertical nose-up dolphin spy-hop peeking out near surface + 3 cheek bubbles!
            f.quirk = FishQuirk::SpyHop;
            f.quirkUntil = time + 2.15f;
            f.trickVariant = uint8_t(random() & 1);
            f.trickStartDir = fDir;
            f.quirkAnchorX = clampf(f.x, 42.0f, float(W - 42));
            f.quirkAnchorY = clampf(f.y, 76.0f, 166.0f);
            f.trickAnchorZ = clampf(f.z, 0.45f, 0.88f);
            f.zTarget = 0.88f;
            f.rollAngle = 0.0f;
            setFishMood(f, FishMood::Question, 2.15f);
            return true;
        case FishQuirk::SpiralClimb:
            // v29.0 Graceful 3D spiral helix climb from lower water upward with shimmering bubble ribbon!
            f.quirk = FishQuirk::SpiralClimb;
            f.quirkUntil = time + 2.30f;
            f.trickVariant = uint8_t(random() & 1);
            f.trickStartDir = fDir;
            f.quirkAnchorX = clampf(f.x, 48.0f, float(W - 48));
            f.quirkAnchorY = clampf(std::max(f.y, 126.0f), 110.0f, 178.0f);
            f.trickAnchorZ = clampf(f.z, 0.30f, 0.72f);
            f.rollAngle = 0.0f;
            setFishMood(f, FishMood::Note, 2.30f);
            return true;
        case FishQuirk::SideWaveDance:
            // v29.0 Adorable front-glass puppy-tail joyful wiggle dance with rosy blush & floating heart!
            f.quirk = FishQuirk::SideWaveDance;
            f.quirkUntil = time + 1.85f;
            f.trickVariant = uint8_t(random() & 1);
            f.trickStartDir = fDir;
            f.quirkAnchorX = clampf(f.x, 46.0f, float(W - 46));
            f.quirkAnchorY = clampf(f.y, 62.0f, 164.0f);
            f.zTarget = 0.90f;
            f.petBlissUntil = std::max(f.petBlissUntil, time + 1.85f);
            f.rollAngle = 0.0f;
            setFishMood(f, FishMood::Heart, 1.85f);
            spawnHeart(f.x, std::max(32.0f, f.y - 14.0f));
            return true;
        case FishQuirk::TailSplash:
            // v29.7 Playful surface-crest tail-flick splash crown + ripple + gentle water kiss!
            v13Rng = v13Rng * 1664525u + 1013904223u;
            f.quirk = FishQuirk::TailSplash;
            f.quirkUntil = time + 1.80f;
            f.trickVariant = uint8_t((v13Rng >> 16) & 1u);
            f.trickStartDir = fDir;
            f.quirkAnchorX = clampf(f.x, 38.0f, float(W - 38));
            f.quirkAnchorY = clampf(f.y, 56.0f, 152.0f);
            f.trickAnchorZ = clampf(f.z, 0.36f, 0.85f);
            f.zTarget = 0.78f;
            f.rollAngle = 0.0f;
            setFishMood(f, FishMood::Note, 1.80f);
            return true;
        case FishQuirk::AnemoneSnuggle:
            // v29.7 Cozy clownfish / reef-fish cuddle dive into swaying pink sea anemone tentacles!
            if (!propEnabled(PropAnemone) || anemoneDragged) return false;
            v13Rng = v13Rng * 1664525u + 1013904223u;
            f.quirk = FishQuirk::AnemoneSnuggle;
            f.quirkUntil = time + 2.55f;
            f.trickVariant = uint8_t((v13Rng >> 16) & 1u);
            f.trickStartDir = fDir;
            f.quirkAnchorX = clampf(anemoneX, 34.0f, float(W - 34));
            f.quirkAnchorY = clampf(anemoneY - 14.0f, 156.0f, 206.0f);
            f.trickAnchorZ = clampf(f.z, 0.34f, 0.78f);
            f.zTarget = 0.68f;
            f.petBlissUntil = std::max(f.petBlissUntil, time + 2.55f);
            f.rollAngle = 0.0f;
            anemoneBounce = std::max(anemoneBounce, 0.68f);
            setFishMood(f, FishMood::Heart, 2.55f);
            spawnHeart(anemoneX, std::max(34.0f, anemoneY - 26.0f));
            return true;
        case FishQuirk::BellyFloat:
            f.quirk = FishQuirk::BellyFloat;
            f.quirkUntil = time + 2.10f;
            f.quirkAnchorX = f.x;
            f.quirkAnchorY = clampf(f.y, 52.0f, 168.0f);
            f.vx *= 0.25f;
            f.vy = -3.0f;
            f.rollAngle = 0.02f * fDir;
            setFishMood(f, FishMood::Note, 2.1f);
            return true;
        case FishQuirk::YawnStretch:
            f.quirk = FishQuirk::YawnStretch;
            f.quirkUntil = time + 0.95f;
            f.vx *= 0.25f;
            f.vy = 0.0f;
            return true;
        case FishQuirk::ChaseOwnBubble:
            f.quirk = FishQuirk::ChaseOwnBubble;
            f.quirkUntil = time + 2.25f;
            f.quirkAnchorX = clampf(f.x + fDir * 19.0f, 26.0f, float(W - 26));
            f.quirkAnchorY = clampf(f.y - 2.0f, 52.0f, 178.0f);
            f.vx *= 0.30f;
            spawnTrailDot(f.x + fDir * 11.0f, f.y - 2.0f, fDir * 7.0f, -9.0f, 2);
            return true;
        default:
            return false;
    }
}

bool Scene::anyFishInQuirk(FishQuirk q) const {
    for (int i = 0; i < activeFishCount; ++i) {
        if (fish[i].activity == FishActivity::Swim && fish[i].quirk == q) return true;
    }
    return false;
}

unsigned Scene::activeKeepyBalls() const {
    unsigned c = 0;
    for (const auto &b : bigBubbles) c += (b.active && b.keepyBall);
    return c;
}

bool Scene::nudgeBubble(float x, float y, float vx, float vy) {
    if (!isfinite(x) || !isfinite(y) || x < 0 || x >= W || y < 0 || y >= H) return false;
    int best = -1;
    float bestD2 = 1e9f;
    for (int i = 0; i < BigBubbleCapacity; ++i) {
        const auto &b = bigBubbles[i];
        if (!b.active || b.note >= 0) continue;
        const float dx = x - b.x, dy = y - b.y;
        const float reach = b.r + 16.0f;
        const float d2 = dx * dx + dy * dy;
        if (d2 <= reach * reach && d2 < bestD2) {
            best = i;
            bestD2 = d2;
        }
    }
    if (best < 0) return false;
    auto &b = bigBubbles[best];
    b.keepyBall = true;
    b.r = std::max(b.r, 7.2f);
    b.vx = clampf(vx * 0.78f, -54.0f, 54.0f);
    if (fabsf(b.vx) < 16.0f) b.vx = (vx >= 0.0f ? 22.0f : -22.0f);
    b.vy = clampf(vy * 0.35f - 14.0f, -34.0f, -6.0f);
    b.bounceCooldown = time + 0.30f;
    spawnTrailDot(b.x, b.y, -b.vx * 0.15f, -10.0f, 2);
    emitSoundAt(SoundEvent::TapWater, b.x);
    return true;
}

bool Scene::triggerSocialDrama(uint8_t kind) {
    int swimIdx[N]{};
    int swimCount = 0;
    for (int i = 0; i < activeFishCount; ++i) {
        if (fish[i].activity == FishActivity::Swim && fish[i].puffHold <= 0.0f) {
            swimIdx[swimCount++] = i;
        }
    }
    if (kind == 0) {
        // 0: Conga-Line Follow Train (largest/elder fish leads at the front, smaller/juveniles tail nose-to-tail!)
        if (swimCount < 3) return false;
        for (int a = 0; a < swimCount; ++a) {
            for (int b = a + 1; b < swimCount; ++b) {
                if (speciesGrowth[fish[swimIdx[b]].species] > speciesGrowth[fish[swimIdx[a]].species]) {
                    std::swap(swimIdx[a], swimIdx[b]);
                }
            }
        }
        const int leader = swimIdx[0];
        fish[leader].quirk = FishQuirk::DiscusParade;
        fish[leader].quirkUntil = time + 5.4f;
        fish[leader].vx = (fish[leader].x > float(W / 2)) ? -26.0f : 26.0f;
        setFishMood(fish[leader], FishMood::Note, 2.2f);
        const int cars = std::min(swimCount, 4);
        for (int c = 1; c < cars; ++c) {
            auto &car = fish[swimIdx[c]];
            car.quirk = FishQuirk::TrainFollow;
            car.quirkUntil = time + 5.4f;
            car.buddyIndex = static_cast<int8_t>(swimIdx[c - 1]);
            setFishMood(car, FishMood::Note, 1.8f);
        }
        ++socialMoments;
        return true;
    }
    if (kind == 1) {
        // 1: Playful Tag Chase (runner weaves around water plants; chaser tags & swaps roles!)
        if (swimCount < 2) return false;
        const int rIdx = swimIdx[0], cIdx = swimIdx[1];
        auto &runner = fish[rIdx];
        auto &chaser = fish[cIdx];
        runner.quirk = FishQuirk::TagRunner;
        chaser.quirk = FishQuirk::TagChaser;
        runner.quirkUntil = chaser.quirkUntil = time + 5.2f;
        runner.buddyIndex = static_cast<int8_t>(cIdx);
        chaser.buddyIndex = static_cast<int8_t>(rIdx);
        runner.quirkMidFired = chaser.quirkMidFired = false;
        setFishMood(runner, FishMood::Note, 1.6f);
        setFishMood(chaser, FishMood::Note, 1.6f);
        ++socialMoments;
        return true;
    }
    if (kind == 2) {
        // 2: Nose-to-Nose Territorial Squabble (freeze facing each other with comic 💢 + clash spark!)
        if (swimCount < 2) return false;
        const int aIdx = swimIdx[0], bIdx = swimIdx[1];
        auto &a = fish[aIdx], &b = fish[bIdx];
        a.quirk = b.quirk = FishQuirk::Squabble;
        a.quirkUntil = b.quirkUntil = time + 1.55f;
        a.buddyIndex = static_cast<int8_t>(bIdx);
        b.buddyIndex = static_cast<int8_t>(aIdx);
        a.quirkMidFired = b.quirkMidFired = false;
        const float midX = clampf((a.x + b.x) * 0.5f, 52.0f, float(W - 52));
        const float midY = clampf((a.y + b.y) * 0.5f, 58.0f, 166.0f);
        const bool aLeft = a.x <= b.x;
        a.quirkAnchorX = midX + (aLeft ? -16.0f : 16.0f);
        b.quirkAnchorX = midX + (aLeft ? 16.0f : -16.0f);
        a.quirkAnchorY = b.quirkAnchorY = midY;
        setFishMood(a, FishMood::Grumpy, 1.6f);
        setFishMood(b, FishMood::Grumpy, 1.6f);
        ++socialMoments;
        return true;
    }
    if (kind == 3) {
        // 3: Curious Fish Teases Sand Crab -> Crab snaps both claws -> startled upward hop!
        if (swimCount < 1) return false;
        int chosen = swimIdx[0];
        for (int k = 0; k < swimCount; ++k) {
            const uint8_t sp = fish[swimIdx[k]].species;
            if (sp == 18 || sp == 4 || sp == 16 || sp == 5 || sp == 3) { chosen = swimIdx[k]; break; }
        }
        auto &f = fish[chosen];
        f.quirk = FishQuirk::CrabTease;
        f.quirkUntil = time + 3.2f;
        f.quirkMidFired = false;
        setFishMood(f, FishMood::Question, 1.6f);
        return true;
    }
    if (kind == 4) {
        // 4: Mischievous 3-star Baby Fish wanders off to inspect Crab/Clam -> Parent rescues!
        syncBabies();
        for (auto &b : babies) {
            if (!b.active || b.parentIdx >= activeFishCount) continue;
            if (fish[b.parentIdx].activity != FishActivity::Swim) continue;
            b.wandering = true;
            b.wanderUntil = time + 5.2f;
            b.wanderX = clampf(crabX, 34.0f, float(W - 34));
            b.wanderY = 178.0f;
            setFishMood(fish[b.parentIdx], FishMood::Surprised, 1.6f);
            return true;
        }
        return false;
    }
    if (kind == 5) {
        // 5: Playful Water-Plant Weave (threads through tall ribbon kelp making stems sway!)
        if (swimCount < 1) return false;
        auto &f = fish[swimIdx[0]];
        const int wp = fabsf(f.x - float(waterPlantX[0])) < fabsf(f.x - float(waterPlantX[1])) ? 0 : 1;
        f.quirk = FishQuirk::PlantWeave;
        f.quirkUntil = time + 2.4f;
        f.quirkAnchorX = float(waterPlantX[wp]);
        f.quirkAnchorY = clampf(waterPlantY[wp] - 54.0f, 74.0f, 154.0f);
        setFishMood(f, FishMood::Note, 1.6f);
        return true;
    }
    return false;
}

unsigned Scene::activeShockWaves() const {
    unsigned c = 0;
    for (const auto &w : shockWaves) c += w.active;
    return c;
}

unsigned Scene::activeBubbleRings() const {
    unsigned c = 0;
    for (const auto &r : bubbleRings) c += r.active;
    return c;
}

void Scene::triggerPufferBlast(int pufferIdx) {
    if (pufferIdx < 0 || pufferIdx >= activeFishCount) return;
    auto &puffer = fish[pufferIdx];
    const float dir = puffer.vx >= 0 ? 1.0f : -1.0f;
    puffer.puffBlastAt = 0.0f;
    puffer.puffLevel = 2;
    puffer.puff = std::max(puffer.puff, 1.50f);
    puffer.puffHold = 0.0f;
    puffer.puffJetUntil = time + 1.35f;
    puffer.dizzyUntil = time + 2.85f;
    puffer.reactionUntil = time + 2.2f;
    puffer.vx = -dir * 82.0f;
    puffer.vy = -16.0f;
    puffer.zTarget = std::min(0.94f, puffer.z + 0.14f);
    setFishMood(puffer, FishMood::Dizzy, 2.85f);

    // v40.0 Species-Differentiated Puffer Mega-Blast VFX (#6 Aqua burp, #12 Golden confetti+tumble, #13 Starlight sparks)!
    const uint8_t waveStyle = (puffer.species == 12) ? 1u : ((puffer.species == 13) ? 2u : 0u);
    spawnShockWave(puffer.x, puffer.y, 76.0f, 0.72f, waveStyle);
    spawnShockWave(puffer.x, puffer.y, 44.0f, 0.48f, waveStyle);
    if (puffer.species == 12) {
        puffer.rollAngle = -dir * 0.48f; // Golden Puffer cheerful tumble-roll!
    }
    for (int i = 0; i < 6; ++i) {
        const float a = i * 1.0471975f + 0.3f;
        spawnBigBubble(clampf(puffer.x + cosf(a) * 18.0f, 20.0f, float(W - 20)),
                       clampf(puffer.y + sinf(a) * 14.0f, 44.0f, 195.0f),
                       5.2f + float(i % 3) * 1.1f, uint8_t(i % 3));
        spawnTrailDot(puffer.x + cosf(a) * 14.0f, puffer.y + sinf(a) * 12.0f,
                      cosf(a) * 26.0f, sinf(a) * 18.0f - 10.0f, 3);
        if (puffer.species == 12 || puffer.species == 13) {
            spawnPetal(puffer.x + cosf(a) * 10.0f, puffer.y + sinf(a) * 8.0f,
                       cosf(a) * 18.0f, sinf(a) * 12.0f - 12.0f, puffer.species == 12 ? 1u : 2u);
        }
    }
    spawnPopBurst(puffer.x, puffer.y, 0);
    spawnPopBurst(puffer.x + 14.0f, puffer.y - 10.0f, 1);
    spawnPopBurst(puffer.x - 14.0f, puffer.y + 8.0f, 2);

    // Subtle water surface jolt + gentle comical knockback on nearby swimming fish!
    disturbance = std::max(disturbance, 0.22f);
    sloshVelocity += -dir * 32.0f;
    for (int j = 0; j < activeFishCount; ++j) {
        if (j == pufferIdx) continue;
        auto &other = fish[j];
        if (other.activity != FishActivity::Swim) continue;
        const float dx = other.x - puffer.x;
        const float dy = other.y - puffer.y;
        const float d2 = dx * dx + dy * dy;
        if (d2 < 96.0f * 96.0f) {
            const float d = std::max(6.0f, sqrtf(d2));
            const float falloff = 1.0f - d / 96.0f;
            other.vx += (dx / d) * (34.0f + 42.0f * falloff);
            other.vy += (dy / d) * (18.0f + 20.0f * falloff) - 8.0f;
            other.scareUntil = std::max(other.scareUntil, time + 1.15f);
            setFishMood(other, FishMood::Surprised, 1.65f);
            // Chain-reaction surprise puff if another puffer is right next door!
            if (isPuffer(other.species) && other.puff < 0.2f && d < 66.0f) {
                other.puffLevel = 1;
                other.puff = 0.22f;
                other.puffHold = 1.8f;
            }
        }
    }
    emitSoundAt(SoundEvent::PufferBlast, puffer.x);
}

bool Scene::tapAnemone(float x, float y) {
    if (!anemoneAtTouch(x, y)) return false;
    anemoneBounce = 1.0f;
    ++anemoneTaps;
    completeDailyGoal(DailyPlay);
    rippleX = anemoneX;
    rippleY = anemoneY - 12.0f;
    rippleTime = 0.42f;
    emitSoundAt(SoundEvent::TapWater, anemoneX);
    for (int i = 0; i < 3; ++i) {
        spawnTrailDot(anemoneX + (i - 1) * 7.0f, anemoneY - 16.0f - i * 3.0f, (i - 1) * 5.0f, -15.0f, 3);
    }
    // Invite any Clownfish (species 3) or nearby friendly fish to cuddle right into the swaying anemone!
    int snugglePick = -1;
    for (int i = 0; i < activeFishCount; ++i) {
        if (fish[i].activity != FishActivity::Swim) continue;
        if (fish[i].species == 3) {
            fish[i].reactionUntil = std::max(fish[i].reactionUntil, time + 2.4f);
            fish[i].vx = (anemoneX >= fish[i].x ? 26.0f : -26.0f);
            spawnHeart(fish[i].x, fish[i].y - 12.0f);
            rallyX = anemoneX;
            rallyY = anemoneY - 24.0f;
            rallyUntil = time + 3.2f;
            if (snugglePick < 0 && fabsf(fish[i].x - anemoneX) < 72.0f && fish[i].quirk == FishQuirk::None) {
                snugglePick = i;
            }
        } else if (snugglePick < 0 && fabsf(fish[i].x - anemoneX) < 58.0f && fish[i].y > 142.0f && fish[i].quirk == FishQuirk::None) {
            snugglePick = i;
        }
    }
    if (snugglePick >= 0) {
        triggerFishTrick(FishQuirk::AnemoneSnuggle, snugglePick);
    }
    return true;
}

uint8_t Scene::speciesGrowthValue(unsigned id) const {
    return id < TotalSpeciesCount ? speciesGrowth[id] : 0u;
}

uint8_t Scene::speciesPlumpValue(unsigned id) const {
    if (id >= TotalSpeciesCount) return 50u;
    const int v = int(speciesPlumpF[id] + 0.5f);
    return static_cast<uint8_t>(v < 0 ? 0 : (v > 100 ? 100 : v));
}

Scene::GrowthStage Scene::speciesGrowthStage(unsigned id) const {
    const uint8_t g = speciesGrowthValue(id);
    if (g >= 85u) return GrowthStage::Elder;
    if (g >= 50u) return GrowthStage::Adult;
    if (g >= 20u) return GrowthStage::Young;
    return GrowthStage::Juvenile;
}

Scene::BodyCondition Scene::speciesBodyCondition(unsigned id) const {
    const uint8_t p = speciesPlumpValue(id);
    if (p <= 32u) return BodyCondition::Slim;
    if (p >= 68u) return BodyCondition::Chubby;
    return BodyCondition::Balanced;
}

float Scene::speciesGrowthScale(unsigned id) const {
    const float g = float(speciesGrowthValue(id));
    if (g <= 20.0f) return 0.92f + (g / 20.0f) * 0.06f;            // 0.92 -> 0.98 (Juvenile)
    if (g <= 50.0f) return 0.98f + ((g - 20.0f) / 30.0f) * 0.07f;  // 0.98 -> 1.05 (Young)
    if (g <= 85.0f) return 1.05f + ((g - 50.0f) / 35.0f) * 0.07f;  // 1.05 -> 1.12 (Adult)
    return 1.12f + ((g - 85.0f) / 15.0f) * 0.05f;                  // 1.12 -> 1.17 (Elder)
}

float Scene::speciesPlumpScale(unsigned id) const {
    const float pf = (id < TotalSpeciesCount) ? clampf(speciesPlumpF[id], 0.0f, 100.0f) : 50.0f;
    return 0.93f + 0.14f * (pf * 0.01f); // 0.93x (slim) .. 1.00x (balanced) .. 1.07x (chubby)
}

float Scene::speciesBodyScale(unsigned id) const {
    return clampf(speciesGrowthScale(id) * speciesPlumpScale(id), 0.84f, 1.22f);
}

float Scene::speciesBellyPlump(unsigned id) const {
    const float pf = (id < TotalSpeciesCount) ? clampf(speciesPlumpF[id], 0.0f, 100.0f) : 50.0f;
    return clampf((pf - 50.0f) * 0.02f, -1.0f, 1.0f);
}

float Scene::speciesStageProgress(unsigned id) const {
    const uint8_t g = speciesGrowthValue(id);
    if (g >= 85u) return 1.0f;
    if (g >= 50u) return float(g - 50u) / 35.0f;
    if (g >= 20u) return float(g - 20u) / 30.0f;
    return float(g) / 20.0f;
}

void Scene::setSpeciesGrowthState(unsigned id, uint8_t growth, uint8_t plump) {
    if (id >= TotalSpeciesCount) return;
    speciesGrowth[id] = growth > 100u ? 100u : growth;
    speciesPlumpF[id] = float(plump > 100u ? 100u : plump);
}

void Scene::seedGrowthFromLegacyAffection() {
    // Seamless upgrade from pre-growth saves: seed species that already earned affection/stars
    // so long-time companions start at a fitting stage instead of shrinking to tiny juveniles!
    for (unsigned sp = 0; sp < TotalSpeciesCount; ++sp) {
        if (speciesGrowth[sp] == 0u && affection[sp] >= 12u) {
            const unsigned est = (unsigned(affection[sp]) * 88u) / 100u;
            speciesGrowth[sp] = static_cast<uint8_t>(est > 90u ? 90u : est);
        }
    }
    growthDirty = true;
}

bool Scene::addSpeciesGrowthAndPlump(unsigned id, uint8_t growthAdd, float plumpAdd, int fishIdx) {
    if (id >= TotalSpeciesCount) return false;
    const GrowthStage prevStage = speciesGrowthStage(id);
    const uint8_t prevG = speciesGrowth[id];
    const float prevP = speciesPlumpF[id];
    const unsigned nextG = std::min<unsigned>(100u, unsigned(prevG) + unsigned(growthAdd));
    const float nextP = clampf(prevP + plumpAdd, 0.0f, 100.0f);
    speciesGrowth[id] = static_cast<uint8_t>(nextG);
    speciesPlumpF[id] = nextP;
    if (speciesGrowth[id] != prevG || int(nextP) != int(prevP)) growthDirty = true;
    const GrowthStage nextStage = speciesGrowthStage(id);
    if (nextStage > prevStage) {
        int idx = fishIdx;
        if (idx < 0 || idx >= activeFishCount || fish[idx].species != id) {
            idx = -1;
            for (int k = 0; k < activeFishCount; ++k) {
                if (fish[k].species == id) { idx = k; break; }
            }
        }
        if (idx >= 0) {
            auto &f = fish[idx];
            f.reactionUntil = std::max(f.reactionUntil, time + 2.6f);
            setFishMood(f, FishMood::Heart, 2.6f);
            spawnShockWave(f.x, f.y, 40.0f, 0.78f, 3);
            spawnHeart(f.x - 8.0f, f.y - 16.0f);
            spawnHeart(f.x + 8.0f, f.y - 20.0f);
            for (int b = 0; b < 4; ++b) {
                spawnTrailDot(f.x + float(b - 1) * 5.0f, f.y - 4.0f - float(b) * 2.0f,
                              float(b - 1) * 5.0f, -18.0f - float(b) * 2.0f, 3 - (b & 1));
            }
            emitSoundAt(nextStage == GrowthStage::Elder ? SoundEvent::ChimeBell : SoundEvent::FishHappy, f.x);
        }
        ecoBannerKind = 11u;
        ecoBannerUntil = time + 3.2f;
        return true;
    }
    return false;
}

bool Scene::triggerJuvenileSchooling() {
    // Find the largest swimming Adult/Elder fish as the protective leader!
    int leader = -1;
    uint8_t leaderGrowth = 0u;
    for (int i = 0; i < activeFishCount; ++i) {
        const auto &f = fish[i];
        if (f.activity != FishActivity::Swim || f.quirk != FishQuirk::None ||
            f.puffHold > 0.0f || f.hunger >= 0.76f) continue;
        const uint8_t g = speciesGrowth[f.species];
        if (g >= 50u && g > leaderGrowth) {
            leaderGrowth = g;
            leader = i;
        }
    }
    if (leader < 0) return false;
    // Gather 1..3 younger/smaller swimming fish (Juvenile or Young, >=20 pts smaller than leader) to trail behind!
    int followers[3]{};
    int fCount = 0;
    for (int i = 0; i < activeFishCount && fCount < 3; ++i) {
        if (i == leader) continue;
        const auto &f = fish[i];
        if (f.activity != FishActivity::Swim || f.quirk != FishQuirk::None ||
            f.puffHold > 0.0f || f.hunger >= 0.72f) continue;
        const uint8_t g = speciesGrowth[f.species];
        if (g < 45u && unsigned(g) + 20u <= unsigned(leaderGrowth)) {
            followers[fCount++] = i;
        }
    }
    if (fCount == 0) return false;
    // Sort followers by growth descending so the train tapers naturally big -> medium -> tiny!
    for (int a = 0; a < fCount; ++a) {
        for (int b = a + 1; b < fCount; ++b) {
            if (speciesGrowth[fish[followers[b]].species] > speciesGrowth[fish[followers[a]].species]) {
                std::swap(followers[a], followers[b]);
            }
        }
    }
    auto &lead = fish[leader];
    lead.quirk = FishQuirk::DiscusParade;
    lead.quirkUntil = time + 5.8f;
    lead.vx = (lead.x > float(W / 2)) ? -24.0f : 24.0f;
    setFishMood(lead, FishMood::Heart, 2.0f);
    int prevIdx = leader;
    for (int c = 0; c < fCount; ++c) {
        auto &car = fish[followers[c]];
        car.quirk = FishQuirk::TrainFollow;
        car.quirkUntil = time + 5.8f;
        car.buddyIndex = static_cast<int8_t>(prevIdx);
        setFishMood(car, FishMood::Note, 2.0f);
        prevIdx = followers[c];
    }
    ++socialMoments;
    return true;
}

static uint32_t dateCodeToJulianDay(uint32_t code) {
    const int y = int(code / 10000u);
    const int m = int((code / 100u) % 100u);
    const int d = int(code % 100u);
    if (y < 2000 || m < 1 || m > 12 || d < 1 || d > 31) return 0;
    const int a = (14 - m) / 12;
    const int yy = y + 4800 - a;
    const int mm = m + 12 * a - 3;
    return uint32_t(d + (153 * mm + 2) / 5 + 365 * yy + yy / 4 - yy / 100 + yy / 400 - 32045);
}

void Scene::syncOfflineDigestion(bool skipPlumpDrop) {
    if (!calDate.valid() || clockMin < 0) return;
    const uint32_t code = calDate.code();
    if (lastDigestDateCode == 0 || lastDigestMin < 0) {
        lastDigestDateCode = code;
        lastDigestMin = static_cast<int16_t>(clockMin);
        digestStampDirty = true;
        return;
    }
    const uint32_t j0 = dateCodeToJulianDay(lastDigestDateCode);
    const uint32_t j1 = dateCodeToJulianDay(code);
    if (j0 == 0 || j1 == 0) return;
    const int32_t dayDiff = int32_t(j1) - int32_t(j0);
    const int32_t deltaMin = dayDiff * 1440 + (clockMin - int32_t(lastDigestMin));
    if (deltaMin >= 5 && deltaMin <= 2880) {
        // Gentle resting metabolism while powered off or screen-sleeping (45% of awake rate, capped at 0.86
        // so fish greet you eagerly hungry without ever stripping crowns during same-day breaks!).
        const float baseOffline = float(deltaMin) * 60.0f * 0.00034f * 0.45f;
        const bool applyShortPlumpDrop = !skipPlumpDrop && plumpDropSettledDate != code && deltaMin <= 1440;
        const float basePlumpDrop = applyShortPlumpDrop ? (float(deltaMin) * 0.020f) : 0.0f;
        uint32_t plumpUpdatedMask = 0u;
        for (int i = 0; i < activeFishCount; ++i) {
            const uint8_t sp = fish[i].species;
            const float add = baseOffline * species[sp].digestRate;
            fish[i].hunger = std::max(fish[i].hunger, std::min(0.86f, fish[i].hunger + add));
            if (applyShortPlumpDrop && sp < TotalSpeciesCount && (plumpUpdatedMask & (1u << sp)) == 0u) {
                plumpUpdatedMask |= (1u << sp);
                const float prevP = speciesPlumpF[sp];
                const float dropP = std::min(36.0f, basePlumpDrop * species[sp].digestRate);
                const float nextP = std::max(12.0f, prevP - dropP);
                if (int(nextP) != int(prevP)) growthDirty = true;
                speciesPlumpF[sp] = nextP;
            }
        }
        applyOfflineEcoElapsed(deltaMin);
    }
    if (plumpDropSettledDate == code) {
        plumpDropSettledDate = 0;
    }
    // v38.0 Ignore pre-date-rollover midnight wrap (deltaMin <= -720, e.g. 23:59 -> 00:00 before date advances)
    // so applyCalendarDate(tomorrow) sees +1 min instead of a false +1440 min starvation spike!
    if (deltaMin > 0 || (deltaMin < 0 && deltaMin > -720)) {
        lastDigestDateCode = code;
        lastDigestMin = static_cast<int16_t>(clockMin);
        digestStampDirty = true;
    }
}

void Scene::applyCalendarDate(const CalendarDate &date) {
    if (!date.valid()) return;
    calDate = date;
    const uint32_t code = date.code();
    rollFocusWeekToDate(code);
    if (lastDateCode == 0) {
        lastDateCode = code;
        if (companionDays == 0) companionDays = 1;
        statsDirty = true;
    } else if (code > lastDateCode) {
        const uint32_t dj0 = dateCodeToJulianDay(lastDateCode);
        const uint32_t dj1 = dateCodeToJulianDay(code);
        if (dj0 > 0 && dj1 > dj0) {
            offlineDaysGap = static_cast<uint16_t>(std::min<uint32_t>(999u, dj1 - dj0));
            if (offlineDaysGap >= 2) reunionGreeted = false;
        }
        lastDateCode = code;
        if (companionDays < 36500) ++companionDays;
        statsDirty = true;
        checkMilestoneBadges();
        // v27.0 Daily Seabed Auto-Rotate (enabled by default): gently refreshes critters, props & unlocked charms on a new day!
        if (dailySceneryRotate) {
            randomizeSceneryOnly(false);
        }
    }
    // Gentle multi-day neglect check: if 2+ real calendar days passed without feeding,
    // crowned besties softly lose some affection (down to 1-star floor 20) & swim eagerly to glass!
    bool appliedMultiDayPlumpDrop = false;
    if (lastFedDateCode == 0) {
        lastFedDateCode = code;
        lastFedDirty = true;
    } else if (code > lastFedDateCode) {
        const uint32_t j0 = dateCodeToJulianDay(lastFedDateCode);
        const uint32_t j1 = dateCodeToJulianDay(code);
        if (j0 > 0 && j1 > j0 + 1) {
            const uint32_t gapDays = j1 - j0;
            const uint8_t penalty = static_cast<uint8_t>(std::min<uint32_t>(55u, (gapDays - 1u) * 8u));
            // Strictly monotonic multi-day slimming: 2d -> -42, 3d -> -72, 4d+ -> -88 (permanent growth NEVER shrinks!)
            const float plumpDrop = float(std::min<uint32_t>(88u, 12u + (gapDays - 1u) * 30u));
            for (unsigned sp = 0; sp < TotalSpeciesCount; ++sp) {
                if (affection[sp] > 20) decayAffection(sp, penalty, 20);
                // Reversible short-term plumpness slims down when unfed for days, while permanent speciesGrowth NEVER shrinks!
                const float nextP = std::max(8.0f, speciesPlumpF[sp] - plumpDrop);
                if (int(nextP) != int(speciesPlumpF[sp])) growthDirty = true;
                speciesPlumpF[sp] = nextP;
            }
            appliedMultiDayPlumpDrop = true;
            plumpDropSettledDate = code;
            for (int i = 0; i < activeFishCount; ++i) {
                fish[i].hunger = std::max(fish[i].hunger, 0.84f);
            }
            syncBabies();
            lastFedDateCode = code;
            lastFedDirty = true;
        }
    }
    if (dailyGoalDateCode != 0 && code != dailyGoalDateCode) {
        dailyGoalDateCode = code;
        dailyGoals = 0;
        dailyGoalsDirty = true;
    } else if (dailyGoalDateCode == 0) {
        dailyGoalDateCode = code;
    }
    syncOfflineDigestion(appliedMultiDayPlumpDrop);
}

bool Scene::isPinned(unsigned id) const {
    return id < TotalSpeciesCount && (pinnedSpeciesMask & (1u << id)) != 0;
}

bool Scene::togglePinned(unsigned id) {
    if (id >= TotalSpeciesCount || !isInTank(id)) return false;
    const uint32_t bit = 1u << id;
    pinnedSpeciesMask ^= bit;
    pinnedDirty = true;
    emitSound((pinnedSpeciesMask & bit) ? SoundEvent::FishHappy : SoundEvent::TapWater);
    return true;
}

void Scene::restoreDailyGoals(uint32_t dateCode, uint8_t mask) {
    dailyGoalDateCode = dateCode;
    dailyGoals = mask & 0x0Fu;
    dailyGoalsDirty = false;
}

void Scene::triggerDailyFireworks() {
    dailyGoalBannerUntil = time + 4.8f;
    emitSound(SoundEvent::Discovery);
    for (int i = 0; i < 8; ++i) {
        spawnBigBubble(34.0f + i * 36.0f, 188.0f - (i % 3) * 18.0f, 5.8f + float(i % 2) * 1.4f, uint8_t(i % 3));
    }
    for (int i = 0; i < 6; ++i) {
        spawnHeart(52.0f + i * 43.0f, 92.0f + (i % 2) * 24.0f);
    }
    for (int i = 0; i < 10; ++i) {
        const float angle = float(i) * 0.6283f;
        spawnPetal(160.0f + cosf(angle) * 26.0f, 108.0f + sinf(angle) * 16.0f,
                   cosf(angle) * 16.0f, sinf(angle) * 12.0f - 10.0f, uint8_t(i & 1));
    }
    spawnShockWave(96.0f, 106.0f, 44.0f, 0.85f, 1);
    spawnShockWave(160.0f, 88.0f, 54.0f, 0.95f, 1);
    spawnShockWave(224.0f, 106.0f, 44.0f, 0.85f, 1);
    dropFairyTreat(160.0f, 46.0f); // Celebratory Rainbow Fairy Treat reward!
    for (int i = 0; i < activeFishCount; ++i) {
        addAffection(fish[i].species, 4);
        if (fish[i].activity == FishActivity::Swim) {
            fish[i].reactionUntil = std::max(fish[i].reactionUntil, time + 2.8f);
            setFishMood(fish[i], FishMood::Heart, 2.4f);
        }
    }
}

void Scene::completeDailyGoal(uint8_t bit) {
    const uint8_t cleanBit = bit & 0x07u;
    if (!cleanBit) return;
    if (calDate.valid()) {
        const uint32_t dc = calDate.code();
        if (dailyGoalDateCode != dc) {
            dailyGoalDateCode = dc;
            dailyGoals = 0;
        }
    }
    if ((dailyGoals & cleanBit) == cleanBit) return;
    dailyGoals |= cleanBit;
    dailyGoalsDirty = true;
    if ((dailyGoals & 0x07u) == 0x07u && !(dailyGoals & DailyFireworkDone)) {
        dailyGoals |= DailyFireworkDone;
        triggerDailyFireworks();
    }
}

bool Scene::isLateNightAwake() const {
    return clockMin >= 0 && (clockMin >= 23 * 60 || clockMin < 5 * 60) && !quiet;
}

void Scene::triggerDailyGreeting() {
    const HolidayKind hol = currentHoliday();
    if (hol == HolidayKind::Christmas) {
        greetingSlot = 7;
    } else if (hol == HolidayKind::NewYear || hol == HolidayKind::SpringFestival) {
        greetingSlot = 8;
    } else if (offlineDaysGap >= 2 && !reunionGreeted) {
        greetingSlot = 4; // Warm welcome back after 2+ days away (shown once per reunion)!
        reunionGreeted = true;
    } else if (liveWeather == WeatherKind::Snow || (hasRealTemp() && realTempC <= 0)) {
        greetingSlot = 5; // Cozy cold/snow care greeting
    } else if (liveWeather == WeatherKind::Rain) {
        greetingSlot = 6; // Cozy rainy day greeting
    } else if (needsUmbrellaToday()) {
        greetingSlot = 9; // Proactive daily forecast umbrella reminder!
    } else {
        if (clockMin < 0) return;
        const int hour = (clockMin / 60) % 24;
        if (hour >= 5 && hour < 11) greetingSlot = 0;       // Morning
        else if (hour >= 11 && hour < 17) greetingSlot = 1; // Noon/Afternoon
        else if (hour >= 17 && hour < 21) greetingSlot = 2; // Evening/Sunset
        else greetingSlot = 3;                              // Late Night
    }
    greetingUntil = time + 2.8f;
}

void Scene::setLiveWeather(int8_t tempC, WeatherKind kind) {
    realTempC = (tempC >= -60 && tempC <= 65) ? tempC : InvalidTempC;
    syncedWeather = kind;
    if (wxOverride == WeatherOverride::Auto) {
        liveWeather = syncedWeather;
    }
    // Mirror real outdoor rain gently when daytime & tank is idle!
    if (liveWeather == WeatherKind::Rain && !quiet && wonder.type == WonderType::None) {
        spawnWonder(WonderType::RainRainbow);
    }
}

void Scene::setWeatherOverride(WeatherOverride mode, bool userTriggered) {
    const uint8_t raw = static_cast<uint8_t>(mode);
    wxOverride = raw < WeatherOverrideCount ? mode : WeatherOverride::Auto;
    switch (wxOverride) {
        case WeatherOverride::Auto:  liveWeather = syncedWeather; break;
        case WeatherOverride::Clear: liveWeather = WeatherKind::Clear; break;
        case WeatherOverride::Rain:  liveWeather = WeatherKind::Rain; break;
        case WeatherOverride::Snow:  liveWeather = WeatherKind::Snow; break;
        case WeatherOverride::Windy: liveWeather = WeatherKind::Windy; break;
    }
    if (liveWeather == WeatherKind::Rain) {
        if (userTriggered && !quiet && wonder.type == WonderType::None) {
            spawnWonder(WonderType::RainRainbow);
        }
    } else if (userTriggered && wonder.type == WonderType::RainRainbow) {
        wonder.type = WonderType::None;
        wonder.elapsed = 0.0f;
        wonder.duration = 0.0f;
    }
    if (userTriggered) {
        emitSound(SoundEvent::TapWater);
    }
}

void Scene::cycleWeatherOverride() {
    const uint8_t next = static_cast<uint8_t>((static_cast<uint8_t>(wxOverride) + 1u) % WeatherOverrideCount);
    setWeatherOverride(static_cast<WeatherOverride>(next), true);
}

void Scene::showSyncBanner(SyncBanner b) {
    syncBanner = b;
    syncBannerUntil = (b == SyncBanner::None) ? 0.0f : (time + 3.8f);
}

void Scene::applyEcoPreset(EcoPreset preset) {
    if (preset == EcoPreset::Custom) {
        ecoPreset = EcoPreset::Custom;
        return;
    }
    cavePeekUntil = 0.0f;
    cavePeekFishIdx = -1;
    static constexpr uint8_t rosters[4][6] = {
        {3, 1, 17, 18, 6, 8},   // Reef: Clownfish, Blue Tang, Sea Turtle, Boxfish, Congo Puffer, Angelfish
        {19, 0, 2, 16, 4, 15},  // SakuraKoi: Koi, Goldfish, Betta, Coral Octopus, Gourami, Sakura Axolotl
        {7, 9, 16, 14, 20, 21}, // AuroraIce: Neon Tetra, Discus, Coral Octopus, Starlight Jelly, Beluga, Leafy Seadragon
        {0, 3, 19, 13, 10, 18}, // AmberCafe: Goldfish, Clownfish, Tancho Koi, Coral Puffer, Seahorse, Boxfish
    };
    static constexpr uint8_t fallbacks[4][3] = {
        {12, 11, 10},
        {5, 13, 18},
        {1, 17, 8},
        {2, 5, 17},
    };
    const uint8_t idx = preset == EcoPreset::AmberCafe ? 3u : (static_cast<uint8_t>(preset) % 3u);
    setTheme(static_cast<TankTheme>(idx));
    setAmbientMode(idx == 0 ? AmbientMode::OceanFlow
                 : idx == 2 ? AmbientMode::RainNight : AmbientMode::MusicBox);
    // Gently preserve up to 3 pinned residents or 3-star crowned friends so switching presets NEVER breaks emotional bonds!
    uint8_t chosen[6]{};
    bool keptExisting[6]{};
    int count = 0;
    const auto addUnique = [&](uint8_t sp, bool existing) {
        if (count >= 6 || sp >= TotalSpeciesCount || !isUnlocked(sp)) return;
        for (int k = 0; k < count; ++k) if (chosen[k] == sp) return;
        chosen[count] = sp;
        keptExisting[count] = existing;
        ++count;
    };
    int protectedKept = 0;
    for (int i = 0; i < activeFishCount && protectedKept < 3; ++i) {
        if (isPinned(fish[i].species) || affectionStars(fish[i].species) >= 3) {
            addUnique(fish[i].species, true);
            ++protectedKept;
        }
    }
    for (int i = 0; i < 6; ++i) addUnique(rosters[idx][i], isInTank(rosters[idx][i]));
    for (int i = 0; i < 3 && count < 6; ++i) addUnique(fallbacks[idx][i], isInTank(fallbacks[idx][i]));
    for (uint8_t sp = 0; sp < TotalSpeciesCount && count < 6; ++sp) addUnique(sp, isInTank(sp));

    // Wave goodbye gracefully to up to 3 departing fish that aren't in the new lineup!
    int waved = 0;
    for (int i = 0; i < activeFishCount && waved < 3; ++i) {
        bool stays = false;
        for (int k = 0; k < count; ++k) if (chosen[k] == fish[i].species) { stays = true; break; }
        if (!stays && fish[i].activity == FishActivity::Swim) {
            spawnLeavingFish(fish[i], FishMood::Note);
            ++waved;
        }
    }

    activeFishCount = static_cast<uint8_t>(count);
    for (int i = 0; i < count; ++i) {
        auto &f = fish[i];
        f.species = chosen[i];
        f.activity = FishActivity::Swim;
        f.grassPatch = -1;
        f.hiding = false;
        f.puff = f.puffHold = f.puffBlastAt = 0.0f;
        f.puffLevel = 0;
        f.hunger = 0.35f;
        f.starveTimer = 0.0f;
        f.fullUntil = 0.0f;
        const bool fromLeft = (i % 2) == 0;
        f.x = clampf(48.0f + i * 44.0f, 26.0f, float(W - 26));
        f.y = clampf(float(species[f.species].preferredDepth), 54.0f, 172.0f);
        f.vx = fromLeft ? 20.0f : -20.0f;
        f.vy = 0.0f;
        f.facing = fromLeft ? 1.0f : -1.0f;
        f.yaw3D = fromLeft ? 0.0f : 3.1415926f;
        f.bankRoll = f.zVel = f.smoothPitch = f.turnWhip = f.eatOpen = f.chompPulse = 0.0f;
        f.turnSide = 1;
        f.quirk = FishQuirk::None;
        f.quirkUntil = 0.0f;
        f.mood = FishMood::None;
        f.moodUntil = 0.0f;
        f.edgeOffset = keptExisting[i] ? 0.0f : (fromLeft ? -34.0f : 34.0f);
        f.reactionUntil = time + 2.0f;
        f.gaitPhase = float(i) * 0.93f;
        f.breathePhase = float(i) * 1.37f;
        f.finDrag = f.cStartTimer = f.napPose = 0.0f;
        f.glassPeekUntil = f.sipUntil = 0.0f;
        f.tapStreak = f.lastTouchZone = 0;
        f.rollAngle = f.giggleUntil = f.petBlissUntil = f.camoUntil = f.crownGlintUntil = f.tailLookBackAt = 0.0f;
        static constexpr float presetZ[N] = {0.24f, 0.56f, 0.82f, 0.30f, 0.66f, 0.88f, 0.44f, 0.74f};
        f.z = f.zTarget = presetZ[i % N];
        f.nextZChange = 3.2f + float(i) * 0.9f;
    }
    for (auto &pellet : food) pellet.owner = -1;
    nightShiftOutSpecies = nightShiftInSpecies = -1;
    ecoPreset = preset; // Restore clean preset label after setTheme/setAmbientMode!
    customRoster = true;
    collectionDirty = true;
    emitSound(SoundEvent::ChimeBell);
}

void Scene::cycleEcoPreset() {
    const EcoPreset next = ecoPreset == EcoPreset::Reef ? EcoPreset::SakuraKoi
                         : ecoPreset == EcoPreset::SakuraKoi ? EcoPreset::AuroraIce
                         : ecoPreset == EcoPreset::AuroraIce ? EcoPreset::AmberCafe
                         : EcoPreset::Reef;
    applyEcoPreset(next);
}

void Scene::resetDefaultLayout() {
    applySceneryLayout(260, 36, 208, 103, 293, 148.0f, 74.0f, 112.0f);
    static constexpr float defaultCharmX[SeabedCharmCount] = {112.0f, 146.0f, 212.0f, 258.0f};
    for (unsigned i = 0; i < SeabedCharmCount; ++i) {
        charms[i].x = defaultCharmX[i];
        const float landY = clampf(sandFrontLipY(charms[i].x) - 1.0f, sandMidSlopeY(charms[i].x) + 2.0f, 232.0f);
        charms[i].y = charms[i].targetY = landY;
        charms[i].fallVelocity = 0.0f;
        charms[i].settling = false;
        charms[i].settleBounce = 0.0f;
    }
    draggedCharmIdx = -1;
    chestX = 296.0f; chestY = chestTargetY = 222.0f; chestDragged = chestSettling = false; chestFallVelocity = 0.0f;
    airStoneX = AirStoneDefaultX; airStoneY = airStoneTargetY = AirStoneDefaultY; airStoneDragged = airStoneSettling = false; airStoneFallVelocity = 0.0f;
    triggerGardenEelRelocate();
    layoutDirty = true;
    sceneryDirty = true;
    emitSound(SoundEvent::TapWater);
}

void Scene::randomizeTank() {
    // 1. Switch to a DIFFERENT aquarium theme & randomly pick an active soundscape (strictly respecting manual mute!).
    const uint8_t curTheme = static_cast<uint8_t>(tankTheme);
    const uint8_t nextTheme = (curTheme + 1u + (random() % (TankThemeCount - 1u))) % TankThemeCount;
    setTheme(static_cast<TankTheme>(nextTheme));
    const uint8_t nextAmb = 1u + (random() % 3u); // OceanFlow / RainNight / MusicBox
    ambMode = static_cast<AmbientMode>(nextAmb);

    // 2. Build a fresh 6-fish lineup from UNLOCKED species, strictly protecting all pinned (★ 常驻) residents!
    uint8_t chosen[6]{};
    bool keptExisting[6]{};
    int count = 0;
    const auto addUnique = [&](uint8_t sp, bool existing) {
        if (count >= 6 || sp >= TotalSpeciesCount || !isUnlocked(sp)) return;
        for (int k = 0; k < count; ++k) if (chosen[k] == sp) return;
        chosen[count] = sp;
        keptExisting[count] = existing;
        ++count;
    };
    for (int i = 0; i < activeFishCount && count < 6; ++i) {
        if (isPinned(fish[i].species)) addUnique(fish[i].species, true);
    }
    // Prefer fresh unlocked species NOT currently in the tank, shuffled randomly!
    uint8_t freshPool[TotalSpeciesCount]{};
    int freshN = 0;
    uint8_t curPool[TotalSpeciesCount]{};
    int curN = 0;
    for (uint8_t sp = 0; sp < TotalSpeciesCount; ++sp) {
        if (!isUnlocked(sp)) continue;
        bool already = false;
        for (int k = 0; k < count; ++k) if (chosen[k] == sp) { already = true; break; }
        if (already) continue;
        if (isInTank(sp)) curPool[curN++] = sp;
        else freshPool[freshN++] = sp;
    }
    const auto shuffle = [&](uint8_t *arr, int n) {
        for (int i = n - 1; i > 0; --i) {
            const int j = int(random() % uint32_t(i + 1));
            std::swap(arr[i], arr[j]);
        }
    };
    shuffle(freshPool, freshN);
    shuffle(curPool, curN);
    // Ensure at least 1 puffer in the tank for playful puffing/explosion if room remains!
    bool hasPuffer = false;
    for (int k = 0; k < count; ++k) if (isPuffer(chosen[k])) { hasPuffer = true; break; }
    if (!hasPuffer && count < 6) {
        for (int i = 0; i < freshN; ++i) {
            if (isPuffer(freshPool[i])) { addUnique(freshPool[i], false); hasPuffer = true; break; }
        }
        if (!hasPuffer) {
            for (int i = 0; i < curN; ++i) {
                if (isPuffer(curPool[i])) { addUnique(curPool[i], true); hasPuffer = true; break; }
            }
        }
    }
    for (int i = 0; i < freshN && count < 6; ++i) addUnique(freshPool[i], false);
    for (int i = 0; i < curN && count < 6; ++i) addUnique(curPool[i], true);

    // Wave goodbye gracefully to departing residents!
    int waved = 0;
    for (int i = 0; i < activeFishCount && waved < 3; ++i) {
        bool stays = false;
        for (int k = 0; k < count; ++k) if (chosen[k] == fish[i].species) { stays = true; break; }
        if (!stays && fish[i].activity == FishActivity::Swim) {
            spawnLeavingFish(fish[i], FishMood::Note);
            ++waved;
        }
    }
    activeFishCount = static_cast<uint8_t>(count);
    for (int i = 0; i < count; ++i) {
        auto &f = fish[i];
        f.species = chosen[i];
        f.activity = FishActivity::Swim;
        f.grassPatch = -1;
        f.hiding = false;
        f.puff = f.puffHold = f.puffBlastAt = 0.0f;
        f.puffLevel = 0;
        f.hunger = 0.34f;
        f.starveTimer = 0.0f;
        f.fullUntil = 0.0f;
        const bool fromLeft = (i % 2) == 0;
        if (!keptExisting[i]) {
            f.x = clampf(44.0f + i * 45.0f, 26.0f, float(W - 26));
            f.y = clampf(float(species[f.species].preferredDepth), 54.0f, 172.0f);
            f.vx = fromLeft ? 24.0f : -24.0f;
            f.vy = 0.0f;
            f.facing = fromLeft ? 1.0f : -1.0f;
            f.yaw3D = fromLeft ? 0.0f : 3.1415926f;
            f.bankRoll = f.zVel = f.smoothPitch = f.turnWhip = f.eatOpen = f.chompPulse = 0.0f;
            f.turnSide = 1;
            f.quirk = FishQuirk::None;
            f.quirkUntil = 0.0f;
            f.mood = FishMood::None;
            f.moodUntil = 0.0f;
            f.edgeOffset = fromLeft ? -36.0f : 36.0f;
            f.gaitPhase = float(i) * 0.93f;
            f.breathePhase = float(i) * 1.37f;
            f.finDrag = f.cStartTimer = f.napPose = 0.0f;
            f.glassPeekUntil = f.sipUntil = 0.0f;
            f.tapStreak = f.lastTouchZone = 0;
            f.rollAngle = f.giggleUntil = f.petBlissUntil = f.camoUntil = f.crownGlintUntil = f.tailLookBackAt = 0.0f;
            static constexpr float randZ[N] = {0.22f, 0.55f, 0.84f, 0.30f, 0.64f, 0.88f, 0.42f, 0.75f};
            f.z = f.zTarget = randZ[i % N];
            f.nextZChange = 3.0f + float(i) * 0.8f;
        }
        f.reactionUntil = time + 2.4f;
    }
    for (auto &pellet : food) pellet.owner = -1;
    nightShiftOutSpecies = nightShiftInSpecies = -1;

    // 3. Randomize balanced, non-overlapping seabed scenery layout!
    const bool caveLeft = (random() & 1) == 0;
    const bool swapFg = (random() & 1) == 0;
    int newCave = 252, g0 = 44, g1 = 203, wp0 = 103, wp1 = 293;
    float newClam = 148.0f, newAnem = 76.0f, newCharm = 114.0f;
    if (caveLeft) {
        newCave = 56 + int(random() % 28);
        g0 = 248 + int(random() % 26);
        g1 = 122 + int(random() % 26);
        wp0 = 26 + int(random() % 22);
        wp1 = 208 + int(random() % 30);
        newClam = swapFg ? (136.0f + float(random() % 22)) : (188.0f + float(random() % 26));
        newAnem = swapFg ? (206.0f + float(random() % 24)) : (112.0f + float(random() % 20));
        newCharm = 256.0f + float(random() % 28);
    } else {
        newCave = 236 + int(random() % 28);
        g0 = 36 + int(random() % 28);
        g1 = 186 + int(random() % 26);
        wp0 = 86 + int(random() % 28);
        wp1 = 274 + int(random() % 22);
        newClam = swapFg ? (92.0f + float(random() % 22)) : (138.0f + float(random() % 24));
        newAnem = swapFg ? (148.0f + float(random() % 24)) : (70.0f + float(random() % 22));
        newCharm = 104.0f + float(random() % 28);
    }
    applySceneryLayout(newCave, g0, g1, wp0, wp1, newClam, newAnem, newCharm);
    chestX = (newCave < 160) ? (274.0f + float(random() % 24)) : (26.0f + float(random() % 20));
    chestY = chestTargetY = clampf(sandFrontLipY(chestX) - 2.5f, sandMidSlopeY(chestX) + 3.0f, 232.0f);
    chestDragged = chestSettling = false; chestFallVelocity = 0.0f;
    randomizeSceneryOnly(false);
    if (propEnabled(PropEels)) triggerGardenEelRelocate();
    for (int k = 0; k < 5; ++k) {
        spawnBigBubble(46.0f + k * 56.0f, 184.0f - (k % 2) * 16.0f, 5.8f, uint8_t(k % 3));
    }
    randomBannerUntil = time + 3.6f;
    ecoPreset = EcoPreset::Custom;
    customRoster = true;
    collectionDirty = true;
    layoutDirty = true;
    emitSound(SoundEvent::Discovery);
}

bool Scene::snowActive() const {
    if (wxOverride == WeatherOverride::Snow) return true;
    if (wxOverride != WeatherOverride::Auto) return false;
    return liveWeather == WeatherKind::Snow ||
           (hasRealTemp() && realTempC <= 0) ||
           (calDate.valid() && calDate.month == 12);
}

bool Scene::lanternActive() const {
    return calDate.valid() && (calDate.month == 1 || calDate.month == 2);
}
static bool inside(float x, float y) {
    return isfinite(x) && isfinite(y) && x >= 0 && x < W && y >= 0 && y < H;
}

bool Scene::addPellet(float x, float y, float drift, float sink, bool starlight, bool fairy) {
    for (int idx = 0; idx < MAX_FOOD; ++idx) {
        auto &pellet = food[idx];
        if (pellet.active) continue;
        // Match the fishes' reachable water volume; if dropped in open air above a tilted waterline, fall & plop in!
        const float px = clampf(x, 18.0f, 302.0f);
        const float surfY = waterSurfaceYAt(px);
        const bool aboveWater = (y < surfY - 2.0f);
        const float depth = aboveWater ? clampf(y, 6.0f, std::max(6.0f, surfY - 2.0f)) : clampf(y, 24.0f, 175.0f);
        // v40.0 Organic 3D depth Z scatter in [0.40..0.78] so feeding uses real tank depth instead of a flat 2D plane!
        v13Rng = v13Rng * 1664525u + 1013904223u;
        const float pz = 0.40f + float((v13Rng >> 16) % 39u) * 0.01f;
        const uint8_t pzQ = static_cast<uint8_t>(pz * 255.0f + 0.5f);
        pellet = {px, depth, true, -1, drift, sink, time, -1.0f, starlight || fairy, 0.0f, fairy, aboveWater, pzQ};
        return true;
    }
    return false;
}

bool Scene::dropFairyTreat(float x, float y) {
    if (!inside(x, y)) return false;
    return addPellet(x, y, 0.0f, 8.6f, true, true);
}

void Scene::splash(float x, float y) {
    rippleX = x;
    rippleY = y;
    rippleTime = .45f;
    int wakeRank = 0;
    for (int i = 0; i < activeFishCount; ++i) {
        auto &f = fish[i];
        if (f.activity == FishActivity::HiddenGrass) {
            f.wakeTime = std::min(f.wakeTime, time + .45f + wakeRank++ * .3f);
        } else if (f.activity == FishActivity::Hidden) {
            const float wake = time + .45f + wakeRank++ * .65f + (f.hiding ? 1.1f : 0.0f);
            f.wakeTime = std::min(f.wakeTime, wake);
        } else if (f.activity == FishActivity::EnterCave && !f.hiding) {
            if (f.x > caveX - 30 && fabsf(f.y - caveY) < 14) {
                f.activity = FishActivity::LeaveCave;
            } else {
                f.activity = FishActivity::Swim;
                f.nextRest = time + 12 + random() % 12;
            }
        }
    }
}

void Scene::emitSoundAt(SoundEvent ev, float x) {
    if (ev == SoundEvent::None) return;
    const uint8_t next = (soundHead + 1) % SoundEventCapacity;
    if (next == soundTail) soundTail = (soundTail + 1) % SoundEventCapacity;
    soundQueue[soundHead] = ev;
    const float pan = clampf((x - float(W) * 0.5f) / (float(W) * 0.5f), -1.0f, 1.0f);
    soundPanQueue[soundHead] = static_cast<int8_t>(pan * 100.0f);
    soundHead = next;
}

void Scene::emitSound(SoundEvent ev) {
    emitSoundAt(ev, float(W) * 0.5f);
}

SoundEvent Scene::guidePokeSound(uint8_t sp) {
    if (isPuffer(sp)) return SoundEvent::PufferPuff;
    switch (sp) {
        case 20: return SoundEvent::BelugaRing;
        case 18: return SoundEvent::BoxfishBubbles;
        case 10: return SoundEvent::GiggleBubbles;
        case 1:  return SoundEvent::TangZip;
        case 16: return SoundEvent::OctopusInk;
        case 17: return SoundEvent::BubblePop;
        case 0: case 2: case 5: case 8: case 9: case 19:
            return SoundEvent::FlipWhoosh;
        case 14: case 21:
            return SoundEvent::SurfaceKiss;
        default:
            return SoundEvent::FishHappy;
    }
}

SoundEvent Scene::popSoundEvent() {
    SoundEvent ev = SoundEvent::None;
    float pan = 0.0f;
    popSoundEventEx(ev, pan);
    return ev;
}

bool Scene::popSoundEventEx(SoundEvent &outEv, float &outPan) {
    if (soundHead == soundTail) {
        outEv = SoundEvent::None;
        outPan = 0.0f;
        return false;
    }
    outEv = soundQueue[soundTail];
    outPan = float(soundPanQueue[soundTail]) * 0.01f;
    soundTail = (soundTail + 1) % SoundEventCapacity;
    return true;
}

void Scene::spawnHeart(float x, float y) {
    MealHeart *heart = nullptr;
    for (auto &candidate : hearts) {
        if (!candidate.active) { heart = &candidate; break; }
    }
    if (!heart) {
        heart = &hearts[0];
        for (auto &candidate : hearts) {
            if (candidate.age > heart->age) heart = &candidate;
        }
    }
    const int offset = int(heartSequence % 5) - 2;
    *heart = {clampf(x + offset * 3.0f, 14, W - 15),
              clampf(y - int(heartSequence % 2) * 3, 24, H - 24), 0.0f, true};
    ++heartSequence;
}

void Scene::spawnBigBubble(float x, float y, float radius, uint8_t hue, int8_t note) {
    BigBubble *slot = nullptr;
    for (auto &b : bigBubbles) {
        if (!b.active) { slot = &b; break; }
    }
    if (!slot) {
        slot = &bigBubbles[0];
        for (auto &b : bigBubbles) {
            if (b.y < slot->y) slot = &b;
        }
    }
    *slot = {clampf(x, 16, W - 16), clampf(y, 44, 212), clampf(radius, 5.5f, 8.0f),
             note >= 0 ? 12.5f : (16.0f + (random() % 8)), 0.0f, float(random() % 628) * 0.01f,
             uint8_t(hue % 3), note, 0, false, 0.0f, true};
}

void Scene::spawnPopBurst(float x, float y, uint8_t hue) {
    PopBurst *slot = nullptr;
    for (auto &b : popBursts) {
        if (!b.active) { slot = &b; break; }
    }
    if (!slot) {
        slot = &popBursts[0];
        for (auto &b : popBursts) {
            if (b.age > slot->age) slot = &b;
        }
    }
    *slot = {x, y, 0.0f, uint8_t(hue % 3), true};
}

void Scene::spawnTrailDot(float x, float y, float vx, float vy, uint8_t size) {
    TrailDot *slot = nullptr;
    for (auto &d : trail) {
        if (!d.active) { slot = &d; break; }
    }
    if (!slot) {
        slot = &trail[0];
        for (auto &d : trail) {
            if (d.age > slot->age) slot = &d;
        }
    }
    *slot = {x, y, vx, vy, 0.0f, size, true};
}

unsigned Scene::activeBigBubbles() const {
    unsigned count = 0;
    for (const auto &b : bigBubbles) count += b.active;
    return count;
}

bool Scene::isUnlocked(unsigned id) const {
    if (id >= TotalSpeciesCount) return false;
    const int hSlot = hiddenSlotForSpecies(id);
    if (hSlot < 0) return true;
    return (unlockedHidden & (1u << hSlot)) != 0;
}

bool Scene::isInTank(unsigned id) const {
    for (int i = 0; i < activeFishCount; ++i) {
        if (fish[i].species == id) return true;
    }
    return false;
}

uint8_t Scene::affectionStars(unsigned id) const {
    if (id >= TotalSpeciesCount) return 0;
    const uint8_t score = affection[id];
    if (score >= 75) return 3;
    if (score >= 40) return 2;
    if (score >= 15) return 1;
    return 0;
}

void Scene::addAffection(unsigned id, uint8_t amount) {
    if (id >= TotalSpeciesCount || !amount) return;
    const unsigned next = std::min(100u, unsigned(affection[id]) + amount);
    if (next != affection[id]) {
        affection[id] = static_cast<uint8_t>(next);
        collectionDirty = true;
        checkMilestoneBadges();
    }
}

void Scene::decayAffection(unsigned id, uint8_t amount, uint8_t floorScore) {
    if (id >= TotalSpeciesCount || !amount || affection[id] <= floorScore) return;
    const uint8_t next = affection[id] > floorScore + amount
        ? static_cast<uint8_t>(affection[id] - amount) : floorScore;
    if (next != affection[id]) {
        affection[id] = next;
        collectionDirty = true;
    }
}

unsigned Scene::activeLeavingFish() const {
    unsigned c = 0;
    for (const auto &lf : leaving) c += lf.active;
    return c;
}

void Scene::spawnLeavingFish(const Fish &f, FishMood farewellMood) {
    LeavingFish *slot = &leaving[0];
    for (auto &lf : leaving) {
        if (!lf.active) { slot = &lf; break; }
        if (lf.age > slot->age) slot = &lf;
    }
    const float dir = f.x < float(W) * 0.5f ? -1.0f : 1.0f;
    *slot = {true, f.species, f.x, f.y, dir * 42.0f, -5.0f, f.phase, 0.0f, farewellMood};
    spawnBigBubble(clampf(f.x, 18.0f, float(W - 18)), clampf(f.y - 6.0f, 36.0f, 190.0f), 5.4f, uint8_t(f.species % 3));
}

int Scene::pickReplaceSlot(unsigned incomingSpecies, bool isAuto) const {
    int puffers = 0;
    for (int i = 0; i < activeFishCount; ++i) puffers += isPuffer(fish[i].species);
    int best = -1;
    uint16_t bestScore = 0xffff;
    // Pass 1: strictly protect pinned residents, 2-3 star beloved friends & unlocked hidden friends!
    for (int i = 0; i < activeFishCount; ++i) {
        const uint8_t cur = fish[i].species;
        if (isPuffer(cur) && puffers <= 1 && !isPuffer(incomingSpecies)) continue;
        if (isPinned(cur)) continue;
        if (hiddenSlotForSpecies(cur) >= 0) continue;
        if (affectionStars(cur) >= 2) continue;
        const uint16_t score = uint16_t(affection[cur]) * 4u + uint16_t((i + activeFishCount - (replaceCursor % activeFishCount)) % activeFishCount);
        if (score < bestScore) { bestScore = score; best = i; }
    }
    if (best >= 0 || isAuto) return best;
    // Pass 2 (manual invite/adopt only): if all residents are protected, retire unpinned lowest-affection non-hidden first.
    for (int i = 0; i < activeFishCount; ++i) {
        const uint8_t cur = fish[i].species;
        if (isPuffer(cur) && puffers <= 1 && !isPuffer(incomingSpecies)) continue;
        const uint16_t pinPenalty = isPinned(cur) ? 1000u : 0u;
        const uint16_t hiddenPenalty = hiddenSlotForSpecies(cur) >= 0 ? 500u : 0u;
        const uint16_t score = pinPenalty + hiddenPenalty + uint16_t(affection[cur]) * 4u;
        if (score < bestScore) { bestScore = score; best = i; }
    }
    return best >= 0 ? best : int(replaceCursor % activeFishCount);
}

int Scene::pickEcoAttractedGuest() {
    uint16_t weights[TotalSpeciesCount]{};
    uint32_t totalW = 0;
    for (unsigned sp = 0; sp < TotalSpeciesCount; ++sp) {
        if (!isUnlocked(sp) || isInTank(sp)) continue;
        uint16_t w = 10;
        // Environment & interaction eco-attraction preferences!
        if (anemoneTaps > 0 && (sp == 3 || sp == 13)) w += uint16_t(14u * std::min<uint32_t>(4, anemoneTaps));
        if (clamOpens > 0 && (sp == 4 || sp == 16 || sp == 14)) w += uint16_t(12u * std::min<uint32_t>(4, clamOpens));
        if (meals >= 3 && (sp == 0 || sp == 19 || sp == 17)) w += uint16_t(10u * std::min<uint32_t>(4, meals / 2));
        if (tankTheme == TankTheme::Sakura && (sp == 19 || sp == 0 || sp == 2 || sp == 16 || sp == 15)) w += 26;
        else if (tankTheme == TankTheme::Aurora && (sp == 7 || sp == 9 || sp == 14 || sp == 20 || sp == 21)) w += 26;
        else if (tankTheme == TankTheme::Sunlit && (sp == 1 || sp == 3 || sp == 18 || sp == 17 || sp == 10)) w += 16;
        weights[sp] = w;
        totalW += w;
    }
    if (!totalW) return -1;
    uint32_t roll = random() % totalW;
    for (unsigned sp = 0; sp < TotalSpeciesCount; ++sp) {
        if (!weights[sp]) continue;
        if (roll < weights[sp]) return int(sp);
        roll -= weights[sp];
    }
    return -1;
}

bool Scene::spawnDropInGuest(int forcedSpecies) {
    if (dropIn.active) return false;
    int chosen = forcedSpecies;
    if (chosen >= 0) {
        if (chosen >= TotalSpeciesCount || !isUnlocked(unsigned(chosen)) || isInTank(unsigned(chosen))) return false;
    } else {
        chosen = pickEcoAttractedGuest();
        if (chosen < 0) return false;
    }
    const bool fromLeft = (random() & 1) == 0;
    const float y = clampf(float(species[chosen].preferredDepth) + float(int(random() % 21) - 10), 54.0f, 168.0f);
    dropIn = {
        true, false, static_cast<uint8_t>(chosen),
        fromLeft ? -16.0f : float(W + 16), y,
        fromLeft ? 28.0f : -28.0f, 0.0f, 0.0f, 0.0f, 22.0f,
        fromLeft ? 1.0f : -1.0f,
        fromLeft ? int8_t(1) : int8_t(-1),
        FishMood::Question, time + 2.4f
    };
    nextGuestIn = 180.0f + float(random() % 120); // ~3-5 minutes natural drop-in cadence
    for (int i = 0; i < 3; ++i) {
        spawnTrailDot(fromLeft ? 8.0f + i * 4.0f : float(W - 8 - i * 4), y + (i - 1) * 3.0f,
                      dropIn.dir * 12.0f, -12.0f, 2);
    }
    return true;
}

bool Scene::tapDropInGuest(float x, float y) {
    if (!dropIn.active || !inside(x, y)) return false;
    const float dx = (x - dropIn.x) / 30.0f;
    const float dy = (y - dropIn.y) / 26.0f;
    if (dx * dx + dy * dy > 1.0f) return false;
    const uint8_t sp = dropIn.species;
    const float gx = clampf(dropIn.x, 22.0f, float(W - 22));
    const float gy = clampf(dropIn.y, 44.0f, 184.0f);
    const float gvx = dropIn.vx;
    dropIn.active = false;
    int slot = -1;
    if (activeFishCount < N) {
        slot = activeFishCount++;
    } else {
        slot = pickReplaceSlot(sp, false);
        if (slot >= 0) spawnLeavingFish(fish[slot], FishMood::Note);
    }
    if (slot < 0) return false;
    replaceCursor = static_cast<uint8_t>((slot + 1) % activeFishCount);
    auto &f = fish[slot];
    f.species = sp;
    f.activity = FishActivity::Swim;
    f.grassPatch = -1;
    f.hiding = false;
    f.puff = f.puffHold = f.puffBlastAt = 0.0f;
    f.puffLevel = 0;
    f.hunger = 0.30f;
    f.x = gx;
    f.y = gy;
    f.vx = fabsf(gvx) > 6.0f ? gvx : 18.0f;
    f.facing = f.vx >= 0 ? 1.0f : -1.0f;
    f.yaw3D = f.facing >= 0.0f ? 0.0f : 3.1415926f;
    f.bankRoll = f.zVel = f.smoothPitch = f.turnWhip = f.eatOpen = f.chompPulse = f.rollAngle = 0.0f;
    f.turnSide = 1;
    f.vy = -14.0f;
    f.edgeOffset = 0.0f;
    f.reactionUntil = time + 2.8f;
    f.nextRest = time + 28.0f;
    f.quirk = FishQuirk::None;
    f.quirkUntil = 0.0f;
    setFishMood(f, FishMood::Heart, 2.6f);
    addAffection(sp, 10);
    nightShiftOutSpecies = nightShiftInSpecies = -1;
    ecoPreset = EcoPreset::Custom;
    customRoster = true;
    collectionDirty = true;
    for (auto &pellet : food) pellet.owner = -1;
    spawnHeart(gx, gy - 12.0f);
    spawnHeart(gx + 10.0f, gy - 18.0f);
    spawnPopBurst(gx, gy, uint8_t(sp % 3));
    rippleX = gx; rippleY = gy; rippleTime = 0.48f;
    emitSoundAt(SoundEvent::Discovery, gx);
    return true;
}

void Scene::performDayNightShift(bool enteringNight) {
    if (enteringNight) {
        // Night falls: invite 1 unlocked nocturnal/luminous fish (Jellyfish/Octopus/Sea Angel) to take night shift!
        constexpr uint8_t nocturnal[3] = {14, 16, 21};
        int incoming = -1;
        for (uint8_t sp : nocturnal) {
            if (isUnlocked(sp) && !isInTank(sp)) { incoming = int(sp); break; }
        }
        if (incoming < 0) return;
        const int slot = pickReplaceSlot(unsigned(incoming), true);
        if (slot < 0) return; // All residents are beloved 2-3 star friends -> never auto-replace!
        const uint8_t outgoing = fish[slot].species;
        spawnLeavingFish(fish[slot], FishMood::Sleep);
        const bool fromLeft = (random() & 1) == 0;
        auto &f = fish[slot];
        f.species = static_cast<uint8_t>(incoming);
        f.activity = FishActivity::Swim;
        f.grassPatch = -1;
        f.hiding = false;
        f.puff = f.puffHold = f.puffBlastAt = 0.0f;
        f.puffLevel = 0;
        f.x = fromLeft ? 18.0f : 302.0f;
        f.y = clampf(float(species[incoming].preferredDepth), 54.0f, 168.0f);
        f.edgeOffset = fromLeft ? -34.0f : 34.0f;
        f.vx = fromLeft ? 30.0f : -30.0f;
        f.facing = fromLeft ? 1.0f : -1.0f;
        f.yaw3D = fromLeft ? 0.0f : 3.1415926f;
        f.bankRoll = f.zVel = f.smoothPitch = f.turnWhip = f.eatOpen = f.chompPulse = f.rollAngle = 0.0f;
        f.turnSide = 1;
        f.quirk = FishQuirk::None;
        f.quirkUntil = 0.0f;
        f.vy = 0.0f;
        f.reactionUntil = time + 2.2f;
        f.nextRest = time + 45.0f;
        setFishMood(f, FishMood::Note, 2.0f);
        nightShiftOutSpecies = static_cast<int8_t>(outgoing);
        nightShiftInSpecies = static_cast<int8_t>(incoming);
        for (auto &pellet : food) pellet.owner = -1;
    } else if (nightShiftOutSpecies >= 0 && nightShiftInSpecies >= 0) {
        // Morning returns: gently welcome the rested daytime fish back unless user bonded with night buddy to 2+ stars!
        const uint8_t inSp = static_cast<uint8_t>(nightShiftInSpecies);
        const uint8_t outSp = static_cast<uint8_t>(nightShiftOutSpecies);
        nightShiftOutSpecies = nightShiftInSpecies = -1;
        if (isInTank(outSp) || affectionStars(inSp) >= 2 || isPinned(inSp)) return;
        int slot = -1;
        for (int i = 0; i < activeFishCount; ++i) {
            if (fish[i].species == inSp) { slot = i; break; }
        }
        if (slot < 0) return;
        spawnLeavingFish(fish[slot], FishMood::Note);
        const bool fromLeft = (random() & 1) == 0;
        auto &f = fish[slot];
        f.species = outSp;
        f.activity = FishActivity::Swim;
        f.grassPatch = -1;
        f.hiding = false;
        f.puff = f.puffHold = f.puffBlastAt = 0.0f;
        f.puffLevel = 0;
        f.x = fromLeft ? 18.0f : 302.0f;
        f.y = clampf(float(species[outSp].preferredDepth), 54.0f, 168.0f);
        f.edgeOffset = fromLeft ? -34.0f : 34.0f;
        f.vx = fromLeft ? 32.0f : -32.0f;
        f.facing = fromLeft ? 1.0f : -1.0f;
        f.yaw3D = fromLeft ? 0.0f : 3.1415926f;
        f.bankRoll = f.zVel = f.smoothPitch = f.turnWhip = f.eatOpen = f.chompPulse = f.rollAngle = 0.0f;
        f.turnSide = 1;
        f.quirk = FishQuirk::None;
        f.quirkUntil = 0.0f;
        f.vy = -6.0f;
        f.reactionUntil = time + 2.2f;
        f.nextRest = time + 28.0f;
        setFishMood(f, FishMood::Note, 2.0f);
        for (auto &pellet : food) pellet.owner = -1;
    }
}

bool Scene::inviteSpecies(unsigned id) {
    if (id >= TotalSpeciesCount || !isUnlocked(id) || isInTank(id)) return false;
    int slot = -1;
    if (activeFishCount < N) {
        // Room available -> add directly without replacing any current fish!
        slot = activeFishCount++;
    } else {
        slot = pickReplaceSlot(id, false);
        if (slot >= 0) spawnLeavingFish(fish[slot], FishMood::Note);
        replaceCursor = static_cast<uint8_t>((slot + 1) % activeFishCount);
    }
    const bool fromLeft = (random() & 1) == 0;
    auto &f = fish[slot];
    f.species = static_cast<uint8_t>(id);
    f.activity = FishActivity::Swim;
    f.grassPatch = -1;
    f.hiding = false;
    f.puff = f.puffHold = f.puffBlastAt = 0;
    f.puffLevel = 0;
    f.hunger = 0.35f;
    f.x = fromLeft ? 18.0f : 302.0f;
    f.y = clampf(float(species[id].preferredDepth), 56.0f, 168.0f);
    f.edgeOffset = fromLeft ? -34.0f : 34.0f;
    f.vx = fromLeft ? 34.0f : -34.0f;
    f.facing = fromLeft ? 1.0f : -1.0f;
    f.yaw3D = fromLeft ? 0.0f : 3.1415926f;
    f.bankRoll = f.zVel = f.smoothPitch = f.turnWhip = f.eatOpen = f.chompPulse = f.rollAngle = 0.0f;
    f.turnSide = 1;
    f.vy = -8.0f;
    f.reactionUntil = time + 2.4f;
    f.nextRest = time + 24.0f;
    f.quirk = FishQuirk::None;
    f.quirkUntil = 0.0f;
    setFishMood(f, FishMood::Note, 2.0f);
    for (int b = 0; b < 3; ++b) {
        spawnTrailDot(fromLeft ? 10.0f + b * 4.0f : float(W - 10 - b * 4), f.y + (b - 1) * 3.0f,
                      fromLeft ? 12.0f : -12.0f, -14.0f, 3);
    }
    nightShiftOutSpecies = nightShiftInSpecies = -1;
    ecoPreset = EcoPreset::Custom;
    customRoster = true;
    collectionDirty = true;
    for (auto &pellet : food) pellet.owner = -1;
    syncBabies();
    emitSound(SoundEvent::FishHappy);
    return true;
}

bool Scene::removeSpecies(unsigned id) {
    if (activeFishCount <= MinFishCount) return false;
    int found = -1;
    for (int i = 0; i < activeFishCount; ++i) {
        if (fish[i].species == id) { found = i; break; }
    }
    if (found < 0) return false;
    cavePeekUntil = 0.0f;
    cavePeekFishIdx = -1;
    iceBoopFishIdx = -1;
    spawnLeavingFish(fish[found], FishMood::Note);
    for (int i = found; i + 1 < activeFishCount; ++i) {
        fish[i] = fish[i + 1];
    }
    --activeFishCount;
    if (id < TotalSpeciesCount && (pinnedSpeciesMask & (1u << id))) {
        pinnedSpeciesMask &= ~(1u << id);
        pinnedDirty = true;
    }
    // Reset pellet ownership & baby parent indices cleanly so indices never go stale.
    for (auto &pellet : food) pellet.owner = -1;
    syncBabies();
    nightShiftOutSpecies = nightShiftInSpecies = -1;
    ecoPreset = EcoPreset::Custom;
    customRoster = true;
    collectionDirty = true;
    emitSound(SoundEvent::TapWater);
    return true;
}

bool Scene::toggleSpeciesInTank(unsigned id) {
    if (isInTank(id)) return removeSpecies(id);
    return inviteSpecies(id);
}

void Scene::unlockHidden(unsigned hiddenIndex) {
    if (hiddenIndex >= HiddenSpeciesCount) return;
    const uint8_t bit = static_cast<uint8_t>(1u << hiddenIndex);
    const unsigned sp = speciesForHiddenSlot(hiddenIndex);
    const bool firstTime = !(unlockedHidden & bit);
    unlockedHidden |= bit;
    if (firstTime) unreadDiscovery = true;
    addAffection(sp, firstTime ? 25 : 6);
    discoverySpecies = static_cast<uint8_t>(sp);
    discoveryUntil = time + 3.8f;
    collectionDirty = true;
    emitSound(SoundEvent::Discovery);
}

bool Scene::spawnVisitor(unsigned hiddenIndex) {
    if (hiddenIndex >= HiddenSpeciesCount || visitor.active) return false;
    const uint8_t sp = speciesForHiddenSlot(hiddenIndex);
    if (isInTank(sp)) return false;
    const bool fromLeft = (random() & 1) == 0;
    const float vy = hiddenIndex == 0 ? 78.0f : hiddenIndex == 1 ? 148.0f
                   : hiddenIndex == 2 ? 96.0f : 84.0f;
    visitor = {
        true, sp,
        46u, // v40.0 Emerges smoothly from deep back tank (z=0.18 -> 0.80)!
        0u,
        fromLeft ? 28.0f : float(W - 28),
        vy,
        fromLeft ? 16.0f : -16.0f,
        0.0f, 18.0f, 0.25f
    };
    visitorCooldown = time + 45.0f;
    spawnPopBurst(visitor.x, visitor.y, uint8_t(hiddenIndex % 3));
    if (sp == 15) {
        for (int k = 0; k < 4; ++k) {
            spawnPetal(visitor.x + (k - 1.5f) * 6.0f, visitor.y - 4.0f, (k - 1.5f) * 7.0f, -11.0f, 0u);
        }
    } else if (sp == 21) {
        spawnShockWave(visitor.x, visitor.y, 40.0f, 0.80f, 2u);
        for (int k = 0; k < 4; ++k) {
            spawnPetal(visitor.x + (k - 1.5f) * 6.0f, visitor.y - 4.0f, (k - 1.5f) * 8.0f, -12.0f, 2u);
        }
    }
    return true;
}

bool Scene::tapVisitor(float x, float y) {
    if (!visitor.active || !inside(x, y)) return false;
    float vPx = 0.0f, vPy = 0.0f;
    const float vz = visitorDepthZ();
    fishParallaxOffset(vz, vPx, vPy);
    const float sc = std::max(0.85f, fishDepthScale(vz));
    const float dx = (x - (visitor.x + vPx)) / (30.0f * sc);
    const float dy = (y - (visitor.y + vPy)) / (28.0f * sc);
    if (dx * dx + dy * dy > 1.0f) return false;
    if (visitor.celebrateQ > 0u) {
        spawnHeart(clampf(visitor.x, 16.0f, float(W - 16)), std::max(36.0f, visitor.y - 16.0f));
        return true;
    }
    const int hSlot = hiddenSlotForSpecies(visitor.species);
    if (hSlot < 0) return false;
    unlockHidden(unsigned(hSlot));
    rippleX = visitor.x + vPx;
    rippleY = visitor.y + vPy;
    rippleTime = .52f;
    // v40.0 Species-Signature Celebratory 3D Unlock Finale (#15 Sakura Vortex, #21 Frost-Helix Ascension)!
    visitor.celebrateQ = 255u;
    visitor.ttl = 3.2f;
    visitor.zQ = std::max<uint8_t>(visitor.zQ, 200u);
    visitor.vx = copysignf(14.0f, visitor.vx == 0 ? 1.0f : visitor.vx);
    for (int i = 0; i < 3; ++i) {
        spawnPopBurst(visitor.x + (i - 1) * 14.0f, visitor.y + (i % 2 ? -8.0f : 6.0f), uint8_t(i));
        MealHeart *heart = &hearts[heartSequence % MealHeartCapacity];
        *heart = {clampf(visitor.x + (i - 1) * 10.0f, 16, W - 16),
                  std::max(36.0f, visitor.y - 14.0f - i * 4.0f), 0.0f, true};
        ++heartSequence;
    }
    if (visitor.species == 15) {
        for (int k = 0; k < 8; ++k) {
            const float ang = float(k) * 0.7854f;
            spawnPetal(visitor.x + cosf(ang) * 10.0f, visitor.y + sinf(ang) * 7.0f,
                       cosf(ang) * 15.0f, sinf(ang) * 9.0f - 12.0f, 0u);
        }
    } else if (visitor.species == 21) {
        spawnShockWave(visitor.x, visitor.y, 64.0f, 0.96f, 2u);
        for (int k = 0; k < 8; ++k) {
            const float ang = float(k) * 0.7854f;
            spawnPetal(visitor.x + cosf(ang) * 12.0f, visitor.y + sinf(ang) * 8.0f,
                       cosf(ang) * 16.0f, sinf(ang) * 10.0f - 13.0f, 2u);
        }
    } else if (visitor.species == 14) {
        spawnShockWave(visitor.x, visitor.y, 58.0f, 0.92f, 2u);
    } else if (visitor.species == 20) {
        const float dir = visitor.vx >= 0 ? 1.0f : -1.0f;
        spawnBubbleRing(visitor.x + dir * 16.0f, visitor.y - 6.0f, dir * 10.0f);
        spawnBubbleRing(visitor.x + dir * 24.0f, visitor.y - 15.0f, dir * 13.0f);
    }
    // Auto-invite straight into an open tank slot (keeps Discovery first in sound queue & preserves full-tank rosters)!
    if (activeFishCount < N && !isInTank(visitor.species)) {
        inviteSpecies(visitor.species);
    }
    return true;
}

bool Scene::feed(float x, float y) {
    if (!inside(x, y) || !addPellet(x, y, 0, 13)) return false;
    idleAttentionTimer = 0.0f;
    begAttentionIdx = -1;
    maybeTriggerDailyFortune(x, y);
    completeDailyGoal(DailyFeed);
    if (y >= waterSurfaceYAt(x) - 2.0f) {
        splash(x, y);
        emitSoundAt(SoundEvent::TapWater, x);
    }
    startleDeepSchool(x);
    return true;
}

bool Scene::popBubble(float x, float y, float extraRadius) {
    if (!inside(x, y)) return false;
    int selected = -1;
    float bestDist2 = 1e9f;
    for (int i = 0; i < BigBubbleCapacity; ++i) {
        const auto &b = bigBubbles[i];
        if (!b.active) continue;
        const float dx = x - b.x, dy = y - b.y;
        const float reach = b.r + extraRadius;
        const float d2 = dx * dx + dy * dy;
        if (d2 <= reach * reach && d2 < bestDist2) {
            selected = i;
            bestDist2 = d2;
        }
    }
    if (selected < 0) return false;
    auto &b = bigBubbles[selected];
    const int8_t note = b.note;
    b.active = false;
    spawnPopBurst(b.x, b.y, b.hue);
    ++bubblesPopped;
    if (quiet || daylight < 0.35f) ++nightBubblePops;
    if (!quiet && wonder.type == WonderType::None) {
        if (++dayPopStreak >= 3) {
            dayPopStreak = 0;
            nextWonderIn = std::min(nextWonderIn, 2.5f);
        }
    }
    if (note >= 0 && note < 8) {
        emitSoundAt(static_cast<SoundEvent>(static_cast<uint8_t>(SoundEvent::MusicNote0) + note), b.x);
        if (time <= musicSessionUntil && ++musicNotesHit == 6) {
            // Musical bubble box reward: golden double-affection starlight pellet + festive hearts!
            musicDoneUntil = time + 4.0f;
            addPellet(b.x, std::max(44.0f, b.y - 6.0f), 0.0f, 9.5f, true);
            spawnHeart(b.x - 8.0f, b.y - 12.0f);
            spawnHeart(b.x + 8.0f, b.y - 16.0f);
        }
    } else {
        // Pentatonic Harp Bubble-Pop Combo: rapid pops climb Do -> Re -> Mi -> So -> 5-Combo Rainbow Finale!
        if (time <= bubbleComboUntil) bubbleCombo = std::min<uint8_t>(5, bubbleCombo + 1);
        else bubbleCombo = 1;
        bubbleComboUntil = time + 3.2f;
        if (bubbleCombo == 1) {
            emitSoundAt(SoundEvent::BubblePop, b.x);
        } else if (bubbleCombo == 2) {
            emitSoundAt(SoundEvent::MusicNote1, b.x); // Re (D5)
        } else if (bubbleCombo == 3) {
            emitSoundAt(SoundEvent::MusicNote2, b.x); // Mi (E5)
            // v18.0 3-Combo Pop summons a shimmering hollow Bubble Ring for fish to dive through!
            if (activeBubbleRings() < 3) {
                spawnBubbleRing(clampf(b.x, 42.0f, float(W - 42)), clampf(b.y, 56.0f, 166.0f), 0.0f);
            }
        } else if (bubbleCombo == 4) {
            emitSoundAt(SoundEvent::MusicNote3, b.x); // So (G5)
        } else {
            // 5-Combo Rainbow Finale: shimmering rainbow multi-ring ripple + joyful cheering fish!
            bubbleCombo = 0;
            bubbleComboUntil = 0.0f;
            emitSoundAt(SoundEvent::BubbleComboMax, b.x);
            spawnShockWave(b.x, b.y, 64.0f, 0.96f, 3);
            spawnPopBurst(clampf(b.x - 14.0f, 16.0f, float(W - 16)), clampf(b.y - 8.0f, 36.0f, 190.0f), 1);
            spawnPopBurst(clampf(b.x + 14.0f, 16.0f, float(W - 16)), clampf(b.y + 6.0f, 36.0f, 190.0f), 2);
            for (int k = 0; k < 6; ++k) {
                const float ang = float(k) * 1.0472f;
                spawnPetal(b.x, b.y, cosf(ang) * 18.0f, sinf(ang) * 14.0f - 8.0f, uint8_t(k & 1));
            }
            spawnHeart(clampf(b.x - 9.0f, 18.0f, float(W - 18)), std::max(36.0f, b.y - 12.0f));
            spawnHeart(clampf(b.x + 9.0f, 18.0f, float(W - 18)), std::max(36.0f, b.y - 16.0f));
            for (int i = 0; i < activeFishCount; ++i) {
                if (fish[i].activity != FishActivity::Swim) continue;
                fish[i].vy -= 18.0f;
                fish[i].reactionUntil = std::max(fish[i].reactionUntil, time + 2.4f);
                setFishMood(fish[i], (i & 1) ? FishMood::Heart : FishMood::Note, 2.0f);
                addAffection(fish[i].species, 3);
            }
            completeDailyGoal(DailyPlay);
        }
    }
    rippleX = b.x;
    rippleY = b.y;
    rippleTime = .36f;
    for (int i = 0; i < activeFishCount; ++i) {
        auto &f = fish[i];
        if (f.activity != FishActivity::Swim) continue;
        const float dx = b.x - f.x, dy = b.y - f.y;
        const float d2 = dx * dx + dy * dy;
        if (d2 < 62 * 62) {
            f.phase += 2.6f;
            if (fabsf(dx) > 6) f.vx += copysignf(12.0f, dx);
            // Timid Golden Puffer gets startled into a cute puff if a big bubble pops right beside it!
            if (f.species == 12 && d2 < 44.0f * 44.0f && f.puff < 0.2f) {
                f.puffLevel = 1;
                f.puff = 0.25f;
                f.puffHold = 1.65f;
                setFishMood(f, FishMood::Surprised, 1.3f);
            }
        }
    }
    return true;
}

bool Scene::tapClam(float x, float y) {
    if (!propEnabled(PropClam) || !inside(x, y)) return false;
    if (fabsf(x - clamX) > 24.0f || y < clamY - 38.0f || y > clamY + 8.0f) return false;
    clamOpenUntil = time + ClamOpenDuration;
    clamBounce = 1.0f;
    clamBubbleTimer = 0.55f;
    ++clamOpens;
    completeDailyGoal(DailyFocusOrClam);
    if (clamOpens >= 3) unlockCharm(1); // 粉嫩扇贝 seabed charm unlocked!
    if ((quiet || daylight < 0.35f) && wonder.type == WonderType::None && time >= mermaidCooldown) {
        if (++nightClamStreak >= 2) {
            nightClamStreak = 0;
            spawnWonder(WonderType::Mermaid);
        }
    }
    bool lucky = false;
    if ((calDate.valid() && lastPearlDateCode != calDate.code()) || (!calDate.valid() && !dailyPearlClaimed)) {
        dailyPearlClaimed = true;
        if (calDate.valid()) { lastPearlDateCode = calDate.code(); lastPearlDirty = true; }
        luckyPearlFortune = uint8_t((calDate.valid() ? (calDate.day + calDate.month) : random()) & 3);
        luckyPearlBannerUntil = time + 4.8f;
        luckyPearlOrbAge = 0.0f;
        lucky = true;
        spawnPopBurst(clamX, clamY - 22.0f, 0);
        for (int i = 0; i < activeFishCount; ++i) {
            addAffection(fish[i].species, 4);
            if (fish[i].activity == FishActivity::Swim) {
                setFishMood(fish[i], FishMood::Heart, 2.0f);
                if (i % 2 == 0) spawnHeart(fish[i].x, fish[i].y - 12.0f);
            }
        }
    }
    emitSoundAt(lucky ? SoundEvent::LuckyPearl : SoundEvent::ClamOpen, clamX);
    rippleX = clamX;
    rippleY = clamY - 16.0f;
    rippleTime = .45f;
    for (int i = 0; i < 3; ++i) {
        spawnBigBubble(clamX + (i - 1) * 10.0f, clamY - 22.0f - i * 8.0f,
                       6.0f + (i == 1 ? 1.5f : 0.0f), uint8_t(clamOpens + i));
    }
    // v10.0: Roll out a tactile gravity-rolling iridescent pearl marble onto the sandbed!
    spawnRollingPearl(clamX);
    return true;
}

bool Scene::tapCrab(float x, float y) {
    if (!propEnabled(PropCrab) || !inside(x, y)) return false;
    if (fabsf(x - crabX) > 22.0f || y < crabY - 24.0f || y > crabY + 6.0f) return false;
    // Consume taps on the mound without teleporting the crab back above the sand.
    if (isCrabShy()) return true;
    crabSleeping = false;
    crabWakeUntil = time + 12.0f;
    crabShyUntil = time + CrabShyDuration;
    crabWaveUntil = time + CrabShyDuration + 1.5f;
    crabHop = 1.0f;
    ++crabTaps;
    completeDailyGoal(DailyPlay);
    emitSoundAt(SoundEvent::CrabShy, crabX);
    rippleX = crabX;
    rippleY = crabY - 10.0f;
    rippleTime = .42f;
    for (int i = 0; i < 3; ++i) {
        spawnTrailDot(crabX + (i - 1) * 6.0f, crabY - 14.0f - i * 3.0f,
                      (i - 1) * 8.0f, -14.0f - i * 4.0f, 3);
    }
    spawnSandPuff(crabX - 6.0f, crabY - 3.0f, -10.0f, -15.0f);
    spawnSandPuff(crabX + 6.0f, crabY - 3.0f, 10.0f, -13.0f);
    return true;
}

bool Scene::inflatePufferByIndex(int idx, float x, float y) {
    (void)x; (void)y;
    if (idx < 0 || idx >= activeFishCount) return false;
    auto &puffer = fish[idx];
    if (!isPuffer(puffer.species)) return false;
    const float dir = puffer.vx >= 0 ? 1.0f : -1.0f;
    const float mCos = fastCos(puffer.yaw3D);
    const float mDir = (fabsf(mCos) > 0.22f) ? (mCos >= 0.0f ? 1.0f : -1.0f) : dir;
    if (puffer.puffBlastAt > time) {
        // 3rd tap while already mega-inflated -> instant BOOM detonation!
        triggerPufferBlast(idx);
    } else if (puffer.puff > 0.35f && puffer.puffLevel < 2) {
        // 2nd tap while puffed -> MEGA-INFLATION balloon charge (2.3x!) then shockwave BOOM!
        puffer.puffLevel = 2;
        puffer.puff = std::max(puffer.puff, 1.05f);
        puffer.puffHold = 0.56f;
        puffer.puffBlastAt = time + 0.42f;
        puffer.fedUntil = std::max(puffer.fedUntil, time + 3.0f);
        puffer.reactionUntil = time + 2.2f;
        puffer.zTarget = std::min(0.95f, puffer.z + 0.20f);
        puffer.vx = -dir * 14.0f;
        puffer.vy = -6.0f;
        setFishMood(puffer, FishMood::Surprised, 0.55f);
        for (int i = 0; i < 4; ++i) {
            spawnTrailDot(puffer.x + mCos * float(12 + i * 3), puffer.y + (i - 1.5f) * 4.0f,
                          mDir * float(16 + i * 4), -6.0f - i * 3.0f, 3);
        }
        emitSoundAt(SoundEvent::PufferPuff, puffer.x);
    } else {
        // 1st tap -> big chubby round puffer (1.88x!) popping closer to front glass!
        puffer.puffLevel = 1;
        puffer.puff = std::max(puffer.puff, .14f);
        puffer.puffHold = (puffer.species == 13) ? 2.45f : 1.95f;
        puffer.puffBlastAt = 0.0f;
        puffer.fedUntil = std::max(puffer.fedUntil, time + 2.8f);
        puffer.reactionUntil = time + 1.8f;
        puffer.zTarget = std::min(0.94f, puffer.z + 0.18f);
        setFishMood(puffer, FishMood::Surprised, 1.25f);
        emitSoundAt(SoundEvent::PufferPuff, puffer.x);
    }
    addAffection(puffer.species, 3);
    float fPx = 0.0f, fPy = 0.0f;
    if (puffer.activity == FishActivity::Swim) fishParallaxOffset(puffer.z, fPx, fPy);
    rippleX = puffer.x + fPx;
    rippleY = puffer.y + fPy;
    rippleTime = .48f;
    return true;
}

bool Scene::inflatePuffer(float x, float y) {
    if (!inside(x, y)) return false;
    int selected = -1;
    float closest = 1.20f;
    float bestZ = -1.0f;
    for (int i = 0; i < activeFishCount; ++i) {
        const auto &f = fish[i];
        if (!isPuffer(f.species) || f.activity == FishActivity::Hidden ||
            f.activity == FishActivity::HiddenGrass || f.activity == FishActivity::PeekGrass) continue;
        const bool atCave = inCave(f.activity) && f.x > caveX - 30 && fabsf(f.y - caveY) < 14;
        const bool isPeek = (f.activity == FishActivity::Swim && time < f.glassPeekUntil);
        const float dScale = f.activity == FishActivity::Swim ? (fishDepthScale(f.z) + (isPeek ? 0.07f : 0.0f)) : 1.0f;
        const float visualScale = atCave ? clampf((caveX - f.x) / 25, .24f, 1.0f) : dScale;
        const float radiusScale = 1.0f + 0.78f * f.puff;
        float fPx = 0.0f, fPy = 0.0f;
        if (f.activity == FishActivity::Swim) fishParallaxOffset(f.z, fPx, fPy);
        const float rx = f.x + fPx;
        const float ry = f.y + fPy;
        const float dx = (x - rx) / std::max(14.0f, 19.0f * visualScale * radiusScale);
        const float dy = (y - ry) / std::max(13.0f, 17.0f * visualScale * radiusScale);
        const float distance = dx * dx + dy * dy;
        if (distance <= 1.20f && (selected < 0 || f.z > bestZ + 0.14f || (fabsf(f.z - bestZ) <= 0.14f && distance < closest))) {
            selected = i;
            closest = distance;
            bestZ = f.z;
        }
    }
    if (selected < 0) return false;
    return inflatePufferByIndex(selected, x, y);
}

bool Scene::interactFish(float x, float y) {
    if (!inside(x, y)) return false;
    // Playfully poking a fish peeking out of the seagrass makes it blush & hop out!
    for (int i = 0; i < activeFishCount; ++i) {
        auto &f = fish[i];
        if (f.activity != FishActivity::PeekGrass || f.grassPatch < 0) continue;
        const int patchX = grassX[f.grassPatch];
        const float px = f.peekFront ? float(patchX + (f.grassSlot ? 6 : -5))
                                     : (f.x + Grass[f.grassPatch].exitDirection * 7.0f);
        const float py = f.peekFront ? (grassY[f.grassPatch] - 11.0f) : (f.y - 6.0f);
        const float dx = x - px, dy = y - py;
        if (dx * dx + dy * dy <= 22.0f * 22.0f) {
            f.activity = FishActivity::LeaveGrass;
            f.reactionUntil = time + 2.2f;
            setFishMood(f, FishMood::Heart, 1.8f);
            spawnHeart(px, py - 12.0f);
            addAffection(f.species, 3);
            rippleX = px;
            rippleY = py;
            rippleTime = 0.45f;
            completeDailyGoal(DailyPlay);
            emitSoundAt(SoundEvent::FishHappy, px);
            return true;
        }
    }
    int selected = -1;
    float closest = 1.25f;
    float bestZ = -1.0f;
    for (int i = 0; i < activeFishCount; ++i) {
        const auto &f = fish[i];
        if (f.activity == FishActivity::Hidden || f.activity == FishActivity::HiddenGrass ||
            f.activity == FishActivity::PeekGrass) continue;
        const auto &sprite = fish_sprites::sprites[f.species];
        const bool atCave = inCave(f.activity) && f.x > caveX - 30 && fabsf(f.y - caveY) < 14;
        const bool isPeek = (f.activity == FishActivity::Swim && time < f.glassPeekUntil);
        const float dScale = f.activity == FishActivity::Swim ? (fishDepthScale(f.z) + (isPeek ? 0.07f : 0.0f)) : 1.0f;
        const float bodySc = clampf(dScale * speciesBodyScale(f.species), 0.72f, 1.24f);
        const float scale = (atCave ? clampf((caveX - f.x) / 25, .24f, 1) : bodySc)
                          * (isPuffer(f.species) ? 1.0f + 0.78f * f.puff : 1.0f);
        float fPx = 0.0f, fPy = 0.0f;
        if (f.activity == FishActivity::Swim) fishParallaxOffset(f.z, fPx, fPy);
        const float rx = f.x + fPx;
        const float ry = f.y + fPy;
        const float height = sprite.displayHeight * scale;
        const float yawForeshorten = 0.62f + 0.38f * fabsf(fastCos(f.yaw3D));
        const float width = (sprite.width * height / sprite.height) * yawForeshorten;
        const float dx = (x - rx) / std::max(14.0f, width * .58f);
        const float dy = (y - ry) / std::max(12.0f, height * .58f);
        const float distance = dx * dx + dy * dy;
        // Prefer the front-most (highest z) fish when overlapping under your fingertip!
        if (distance < 1.25f && (selected < 0 || f.z > bestZ + 0.14f || (fabsf(f.z - bestZ) <= 0.14f && distance < closest))) {
            selected = i;
            closest = distance;
            bestZ = f.z;
        }
    }
    if (selected < 0) return false;
    auto &f = fish[selected];
    if (fishNicknameForSpecies(f.species)) {
        namePopupFishIdx = int8_t(selected);
        namePopupUntil = time + 2.8f;
    }
    completeDailyGoal(DailyPlay);
    if (isPuffer(f.species)) return inflatePufferByIndex(selected, x, y);
    const bool doubleTap = (time - f.lastTapAt) <= 1.35f;
    const bool fastDoubleTap = (time - f.lastTapAt) <= 0.62f;
    if (time - f.lastTapAt <= 1.55f) f.tapStreak = static_cast<uint8_t>(std::min<unsigned>(f.tapStreak + 1u, 6u));
    else f.tapStreak = 1;
    f.lastTapAt = time;
    f.reactionUntil = time + 2.6f;
    const bool selPeek = (f.activity == FishActivity::Swim && time < f.glassPeekUntil);
    const float selScale = f.activity == FishActivity::Swim ? (fishDepthScale(f.z) + (selPeek ? 0.07f : 0.0f)) : 1.0f;
    float selPx = 0.0f, selPy = 0.0f;
    if (f.activity == FishActivity::Swim) fishParallaxOffset(f.z, selPx, selPy);
    const float selRx = f.x + selPx;
    const float selRy = f.y + selPy;
    rippleX = selRx;
    rippleY = selRy;
    rippleTime = .48f;
    const float dir = f.vx >= 0 ? 1.0f : -1.0f;
    const float faceDir = f.facing >= 0.0f ? 1.0f : -1.0f;
    const auto &selSprite = fish_sprites::sprites[f.species];
    const float selH = float(selSprite.displayHeight) * selScale;
    const float selW = float(selSprite.width) * selH / float(selSprite.height);
    const float hw = std::max(8.0f, selW * 0.50f);
    const float hh = std::max(6.0f, selH * 0.50f);
    const float lx = (x - selRx) * faceDir;
    const float ly = y - selRy;
    // v40.0 Prioritize species signature reactions across the body & front-facing views (~80% of hitbox!),
    // reserving HeadPet / BellyTickle / TailBoop for deliberate forehead, lower-belly & outer tail-tip touches!
    const float yawCosAbs = fabsf(fastCos(f.yaw3D));
    const bool sideEnough = (yawCosAbs >= 0.45f);
    TouchZone zone = TouchZone::Body;
    if (sideEnough && lx >= hw * 0.46f && ly <= hh * 0.25f) zone = TouchZone::Head;
    else if (lx > -hw * 0.34f && lx < hw * 0.34f && ly >= hh * 0.38f) zone = TouchZone::Belly;
    else if (sideEnough && lx <= -hw * 0.55f) zone = TouchZone::Tail;
    f.lastTouchZone = static_cast<uint8_t>(zone);
    lastFishZone = f.lastTouchZone;
    const uint8_t stars = affectionStars(f.species);
    if (stars >= 3) f.crownGlintUntil = time + 1.65f;

    // 3-Tap Rapid Combo Easter Egg: haughty/shy species pout "Hmph!" (Octopus goes translucent camo!),
    // while playful species break into an excited 360° underwater somersault!
    if (f.tapStreak >= 3) {
        f.tapStreak = 0;
        const bool haughty = (f.species == 2 || f.species == 4 || f.species == 8 || f.species == 11 || f.species == 16);
        if (haughty) {
            f.quirk = FishQuirk::SulkyPout;
            f.quirkUntil = time + 2.4f;
            f.vx = (f.x >= x ? 26.0f : -26.0f);
            f.vy = -8.0f;
            f.glassPeekUntil = 0.0f;
            setFishMood(f, FishMood::Grumpy, 2.2f);
            if (f.species == 16) {
                f.camoUntil = time + 2.6f;
                spawnInkPuff(f.x, f.y);
                emitSoundAt(SoundEvent::OctopusInk, f.x);
            } else {
                spawnTrailDot(f.x - faceDir * 8.0f, f.y - 6.0f, -faceDir * 10.0f, -14.0f, 2);
                emitSoundAt(SoundEvent::HuffPout, f.x);
            }
            addAffection(f.species, 2);
            return true;
        }
        triggerFishLoopRoll(selected);
        addAffection(f.species, 4);
        emitSoundAt(SoundEvent::FlipWhoosh, f.x);
        return true;
    }

    // v29.0 / v29.7 Fast Double-Tap Single Fish -> Instant Show-Off Swim Pose Showcase (rotates through 8 dazzling moves!)
    if (f.tapStreak == 2 && fastDoubleTap && time >= f.glassPeekUntil && f.activity == FishActivity::Swim) {
        static constexpr FishQuirk showPool[8] = {
            FishQuirk::SpyHop, FishQuirk::SpiralClimb, FishQuirk::SideWaveDance, FishQuirk::TailSplash,
            FishQuirk::DolphinArc, FishQuirk::FigureEight, FishQuirk::HorizontalTwirl, FishQuirk::LoopRoll
        };
        const FishQuirk chosenTrick = showPool[nextShowOffTrick % 8u];
        nextShowOffTrick = uint8_t((nextShowOffTrick + 1u) % 8u);
        triggerFishTrick(chosenTrick, selected);
        f.reactionUntil = std::max(f.reactionUntil, time + 2.2f);
        spawnPopBurst(selRx, selRy - 6.0f, 0);
        if (f.species == 20) {
            // Preserve Beluga's beloved twin Aquarium Bubble Ring while showing off!
            spawnBubbleRing(f.x + dir * 18.0f, f.y - 6.0f, dir * 10.0f);
            spawnBubbleRing(f.x + dir * 26.0f, f.y - 16.0f, dir * 13.0f);
        }
        if (stars >= 3 && speciesHat(f.species) == 1) {
            spawnTrailDot(selRx, selRy - 10.0f, faceDir * 4.0f, -18.0f, 1); // Pink Bow sparkle bubble!
        }
        addAffection(f.species, 3);
        emitSoundAt(f.species == 20 ? SoundEvent::BelugaRing
                    : (chosenTrick == FishQuirk::SideWaveDance ? SoundEvent::FishHappy : SoundEvent::FlipWhoosh), selRx);
        return true;
    }

    // v17.0 Front-Glass Nose-Boop Easter Egg: tapping a fish while it's pressed up close peeking through the glass!
    if (time < f.glassPeekUntil) {
        f.glassPeekUntil = time + 1.15f;
        f.petBlissUntil = time + 2.4f;
        f.giggleUntil = time + 1.8f;
        f.scareUntil = 0.0f;
        f.quirk = FishQuirk::HeadPet;
        f.quirkUntil = time + 1.6f;
        f.quirkAnchorX = selRx;
        f.quirkAnchorY = selRy;
        setFishMood(f, FishMood::Heart, 2.2f);
        spawnHeart(selRx - 5.0f, selRy - 14.0f);
        spawnHeart(selRx + 7.0f, selRy - 20.0f);
        spawnPopBurst(selRx, selRy, 1);
        for (int b = 0; b < 3; ++b) {
            spawnTrailDot(selRx + float(b - 1) * 6.0f, selRy - 6.0f, float(b - 1) * 5.0f, -18.0f - float(b) * 2.5f, 2);
        }
        addAffection(f.species, 6);
        emitSoundAt(SoundEvent::FishHappy, selRx);
        return true;
    }

    // v43.0 Devoted Nest-Guardian Protective Reaction: tapping a parent fish near its active egg/bubble nest
    // makes it proudly flare & fan water over the clutch with a warm heart instead of darting away!
    if (!doubleTap && eggs.active && eggs.parentFishIdx == selected) {
        float ex = 0.0f, ey = 0.0f;
        eggClusterPos(ex, ey);
        const float nd = hypotf(f.x - ex, f.y - ey);
        if (nd <= 76.0f) {
            f.giggleUntil = std::max(f.giggleUntil, time + 1.15f);
            f.glassPeekUntil = std::max(f.glassPeekUntil, time + 1.45f);
            f.swimEffort = 0.88f;
            f.reactionUntil = time + 1.55f;
            f.scareUntil = 0.0f;
            f.vx = clampf((ex - f.x) * 0.45f, -14.0f, 14.0f);
            f.vy = clampf(((ey - 10.0f) - f.y) * 0.35f, -10.0f, 10.0f);
            setFishMood(f, FishMood::Heart, 2.2f);
            spawnHeart(selRx, std::max(28.0f, selRy - 14.0f));
            for (int k = 0; k < 3; ++k) {
                spawnTrailDot(ex + float(k - 1) * 5.0f, std::max(30.0f, ey - 3.0f),
                              float(k - 1) * 4.0f, -15.0f - float(k) * 2.0f, 1);
            }
            eggs.jiggleUntil = std::max(eggs.jiggleUntil, time + 0.95f);
            if (eggs.careCd <= 0.0f && eggs.progress < 0.94f) {
                eggs.progress = std::min(0.94f, eggs.progress + 0.04f);
                eggs.careCd = 3.0f;
                ecoDirty = true;
            }
            addAffection(f.species, 4);
            emitSoundAt(SoundEvent::GiggleBubbles, selRx);
            return true;
        }
    }

    // Body-Zone Tactile Reactions: Head Pet / Belly Tickle / Tail Boop!
    if (zone == TouchZone::Head) {
        f.quirk = FishQuirk::HeadPet;
        f.quirkUntil = time + (stars >= 2 ? 1.95f : 1.50f);
        f.quirkAnchorX = clampf(x, 28.0f, float(W - 28));
        f.quirkAnchorY = clampf(y + 4.0f, 44.0f, 184.0f);
        f.petBlissUntil = time + (stars >= 2 ? 2.15f : 1.65f);
        f.vx *= 0.25f;
        f.vy = -5.0f;
        f.scareUntil = 0.0f;
        setFishMood(f, FishMood::Heart, 1.85f);
        spawnHeart(f.x, f.y - 12.0f);
        spawnTrailDot(f.x + faceDir * 6.0f, f.y - 7.0f, faceDir * 3.0f, -14.0f, 2);
        if (stars >= 3 && speciesHat(f.species) == 1) {
            spawnTrailDot(f.x - faceDir * 4.0f, f.y - 11.0f, -faceDir * 3.0f, -18.0f, 1);
            spawnTrailDot(f.x + faceDir * 8.0f, f.y - 13.0f, faceDir * 5.0f, -20.0f, 1);
        }
        if (stars >= 3) {
            f.glassPeekUntil = std::max(f.glassPeekUntil, time + 2.5f);
            f.quirkAnchorX = clampf(f.x, 82.0f, 238.0f);
            f.quirkAnchorY = clampf(f.y, 76.0f, 152.0f);
        }
        ++pets;
        addAffection(f.species, 4);
        emitSoundAt(SoundEvent::PetPurr, f.x);
        return true;
    }
    if (zone == TouchZone::Belly) {
        f.quirk = FishQuirk::BellyTickle;
        f.quirkUntil = time + 1.45f;
        f.giggleUntil = time + 1.45f;
        f.petBlissUntil = std::max(f.petBlissUntil, time + 1.45f);
        f.vx *= 0.30f;
        f.vy = -12.0f;
        f.scareUntil = 0.0f;
        setFishMood(f, FishMood::Note, 1.65f);
        spawnTrailDot(f.x + faceDir * 9.0f, f.y - 3.0f, faceDir * 8.0f, -18.0f, 3);
        spawnTrailDot(f.x + faceDir * 13.0f, f.y - 8.0f, faceDir * 5.0f, -22.0f, 2);
        if (stars >= 3 && speciesHat(f.species) == 1) {
            spawnTrailDot(f.x, f.y - 10.0f, -faceDir * 4.0f, -19.0f, 1);
        }
        spawnPopBurst(f.x, f.y + 4.0f, 0);
        ++pets;
        addAffection(f.species, 4);
        emitSoundAt(SoundEvent::GiggleBubbles, f.x);
        return true;
    }
    if (zone == TouchZone::Tail) {
        f.quirk = FishQuirk::TailBoop;
        f.quirkUntil = time + 1.65f;
        f.tailLookBackAt = time + 0.42f;
        f.vx = faceDir * (stars >= 3 ? 38.0f : 56.0f);
        f.vy = -9.0f;
        f.cStartTimer = 0.14f;
        f.cStartDir = faceDir;
        f.scareUntil = time + 0.42f;
        f.glassPeekUntil = 0.0f;
        setFishMood(f, FishMood::Surprised, 0.44f);
        for (int k = 0; k < 3; ++k) {
            spawnTrailDot(f.x - faceDir * (10.0f + k * 3.0f), f.y + float(k - 1) * 3.0f,
                          -faceDir * (14.0f + k * 4.0f), -12.0f - k * 3.0f, k == 0 ? 3 : 2);
        }
        addAffection(f.species, 3);
        emitSoundAt(SoundEvent::TangZip, f.x);
        return true;
    }

    SoundEvent sfx = SoundEvent::FishHappy;
    const float mouthCos = fastCos(f.yaw3D);
    const float mouthDir = (fabsf(mouthCos) > 0.22f) ? (mouthCos >= 0.0f ? 1.0f : -1.0f) : faceDir;
    if (f.species == 0) {
        // #0 Goldfish: 3D forward-pop eased 360-deg barrel-twirl + golden sparkles + happy heart!
        f.quirk = FishQuirk::GoldfishSpin;
        f.quirkUntil = time + 1.65f;
        f.trickAnchorZ = f.z;
        f.trickStartDir = faceDir;
        f.quirkAnchorX = f.x;
        f.quirkAnchorY = std::max(54.0f, f.y - 6.0f);
        f.zTarget = std::min(0.92f, f.z + 0.18f);
        f.vy = -26.0f;
        setFishMood(f, FishMood::Heart, 1.7f);
        spawnTrailDot(f.x + mouthCos * 6.0f, f.y - 6.0f, mouthDir * 6.0f, -16.0f, 3);
        spawnTrailDot(f.x + mouthCos * 9.0f, f.y - 11.0f, mouthDir * 4.0f, -20.0f, 2);
        spawnPopBurst(f.x, f.y - 6.0f, 0);
    } else if (f.species == 1) {
        // #1 Blue Tang: playful zigzag coral-peek S-burst + golden tail-flash sparkle flourish!
        const float zipDir = doubleTap ? -dir : dir;
        f.quirk = FishQuirk::SideWaveDance;
        f.quirkUntil = time + 1.35f;
        f.quirkAnchorX = clampf(f.x + zipDir * 44.0f, 34.0f, float(W - 34));
        f.quirkAnchorY = clampf(f.y - 8.0f, 48.0f, 174.0f);
        f.trickStartDir = zipDir;
        f.vx = zipDir * 78.0f;
        f.vy = -12.0f;
        f.zTarget = (f.z < 0.56f) ? 0.88f : 0.26f;
        f.turnSide = (f.z < 0.56f) ? 1 : -1;
        f.turnWhip = zipDir * 0.95f;
        f.reactionUntil = std::max(f.reactionUntil, time + 1.55f);
        setFishMood(f, FishMood::Note, 1.6f);
        spawnPopBurst(f.x - mouthCos * 8.0f, f.y, 0);
        for (int i = 0; i < 6; ++i)
            spawnTrailDot(f.x - mouthCos * float(7 + i * 4), f.y + (i - 2.5f) * 2.4f, -zipDir * 15.0f, -10.0f, i < 3 ? 3 : 2);
        sfx = SoundEvent::TangZip;
    } else if (f.species == 2) {
        // #2 Betta: sweeps closer to front glass, turning dramatic 3/4-front to flare full baroque silk veil!
        f.quirk = FishQuirk::TerritorialFlare;
        f.quirkUntil = time + 2.1f;
        f.trickStartDir = faceDir;
        f.zTarget = 0.88f;
        f.vx *= 0.15f;
        f.vy = -8.0f;
        setFishMood(f, FishMood::Surprised, 1.4f);
        spawnPetal(f.x + mouthCos * 5.0f, f.y - 6.0f, -mouthDir * 5.0f, -11.0f, 0u);
        spawnPetal(f.x - mouthCos * 5.0f, f.y - 2.0f,  mouthDir * 4.0f, -13.0f, 0u);
    } else if (f.species == 3) {
        // #3 Clownfish: weaves smoothly into anemone's foreground Z-plane to cuddle & wiggle with hearts!
        f.quirk = FishQuirk::ClownAnemone;
        f.quirkUntil = time + 3.0f;
        f.trickStartDir = faceDir;
        f.zTarget = 0.84f;
        f.vx = (anemoneX >= f.x ? 38.0f : -38.0f);
        f.vy = -12.0f;
        spawnHeart(f.x, f.y - 12.0f);
        setFishMood(f, FishMood::Heart, 1.8f);
        spawnTrailDot(f.x + mouthCos * 6.0f, f.y - 6.0f, mouthDir * 6.0f, -16.0f, 3);
    } else if (f.species == 4) {
        // #4 Pearl Gourami: turns gracefully 3/4 toward viewer, sweeps twin pearl feelers forward & blows iridescent pearl bubbles!
        f.quirk = FishQuirk::GouramiExplore;
        f.quirkUntil = time + 2.1f;
        f.quirkAnchorX = f.x;
        f.quirkAnchorY = std::max(54.0f, f.y - 6.0f);
        f.trickStartDir = faceDir;
        f.zTarget = std::min(0.90f, f.z + 0.16f);
        f.vx *= 0.30f;
        f.vy = -10.0f;
        f.reactionUntil = std::max(f.reactionUntil, time + 2.1f);
        setFishMood(f, FishMood::Note, 1.7f);
        spawnBigBubble(clampf(f.x + mouthCos * 11.0f, 18.0f, float(W - 18)), f.y - 4.0f, 5.4f, 1);
        spawnTrailDot(f.x + mouthCos * 14.0f, f.y - 9.0f, mouthDir * 5.0f, -18.0f, 3);
        spawnTrailDot(f.x + mouthCos * 9.0f, f.y - 2.0f, mouthDir * 3.0f, -14.0f, 2);
    } else if (f.species == 5) {
        // #5 Fancy Guppy: true 3D ribbon-tail corkscrew pirouette scattering shimmering sparkles!
        f.quirk = FishQuirk::GuppyWaltz;
        f.quirkUntil = time + 2.0f;
        f.trickAnchorZ = f.z;
        f.trickStartDir = faceDir;
        f.quirkAnchorX = f.x;
        f.quirkAnchorY = std::max(52.0f, f.y - 4.0f);
        f.zTarget = std::min(0.90f, f.z + 0.14f);
        f.vy = -14.0f;
        setFishMood(f, FishMood::Note, 1.9f);
        spawnPopBurst(f.x, f.y - 4.0f, 2);
        for (int i = 0; i < 3; ++i)
            spawnTrailDot(f.x - mouthCos * float(6 + i * 4), f.y + (i - 1) * 4.0f, -mouthDir * 8.0f, -14.0f, 2);
    } else if (f.species == 7) {
        // #7 Neon Tetra: dazzling electric-cyan stripe flash + synchronized 3D schooling Z+X V-sweep!
        f.quirk = FishQuirk::NeonFlash;
        f.quirkUntil = time + 2.1f;
        f.trickAnchorZ = f.z;
        const float sweepZ = (f.z < 0.56f) ? 0.86f : 0.28f;
        f.zTarget = sweepZ;
        f.vx = dir * 56.0f;
        f.reactionUntil = std::max(f.reactionUntil, time + 2.1f);
        setFishMood(f, FishMood::Note, 1.7f);
        spawnPopBurst(f.x, f.y, 1);
        for (int k = 0; k < 4; ++k)
            spawnTrailDot(f.x - mouthCos * float(5 + k * 4), f.y + (k - 1.5f) * 2.0f, -dir * 10.0f, -11.0f, 1);
        for (int j = 0; j < activeFishCount; ++j) {
            if (j == selected || fish[j].activity != FishActivity::Swim) continue;
            if (species[fish[j].species].schooling < 0.35f) continue;
            const float dx = fish[j].x - f.x, dy = fish[j].y - f.y;
            if (dx * dx + dy * dy < 92.0f * 92.0f) {
                fish[j].vx = dir * 48.0f;
                fish[j].zTarget = clampf(sweepZ + (float(j % 3) - 1.0f) * 0.08f, 0.18f, 0.92f);
                fish[j].reactionUntil = std::max(fish[j].reactionUntil, time + 1.8f);
            }
        }
    } else if (f.species == 8) {
        // #8 Angelfish: regal slow-mo 3D vertical sail-display turn + trailing silver veil bubbles!
        f.quirk = FishQuirk::AngelGlide;
        f.quirkUntil = time + 2.1f;
        f.trickAnchorZ = f.z;
        f.trickStartDir = faceDir;
        f.quirkAnchorX = f.x;
        f.quirkAnchorY = std::max(58.0f, f.y - 10.0f);
        f.zTarget = std::min(0.90f, f.z + 0.16f);
        f.vy = -18.0f;
        f.vx *= 0.45f;
        setFishMood(f, FishMood::Note, 1.8f);
        for (int i = 0; i < 3; ++i)
            spawnTrailDot(f.x - mouthCos * float(4 + i * 3), f.y - 10.0f - i * 3.0f, 0.0f, -16.0f - i * 2.0f, i == 0 ? 3 : 2);
        spawnPopBurst(f.x, f.y - 8.0f, 1);
    } else if (f.species == 9) {
        // #9 Discus: stately 3D crescent glide rallying buddies into matching-Z parade & calming startled fish!
        f.quirk = FishQuirk::DiscusParade;
        f.quirkUntil = time + 3.4f;
        f.trickAnchorZ = f.z;
        f.trickStartDir = faceDir;
        f.zTarget = std::min(0.88f, f.z + 0.14f);
        f.vx = dir * 24.0f;
        rallyX = clampf(f.x + dir * 48.0f, 44.0f, float(W - 44));
        rallyY = f.y;
        rallyUntil = time + 3.6f;
        setFishMood(f, FishMood::Heart, 1.8f);
        spawnShockWave(f.x, f.y, 42.0f, 0.78f, 1);
        for (int j = 0; j < activeFishCount; ++j) {
            if (j == selected || fish[j].activity != FishActivity::Swim) continue;
            if (fish[j].scareUntil > time) {
                fish[j].scareUntil = 0.0f;
                setFishMood(fish[j], FishMood::Heart, 1.2f);
            }
            const float dx = fish[j].x - f.x, dy = fish[j].y - f.y;
            if (dx * dx + dy * dy < 92.0f * 92.0f) {
                fish[j].zTarget = clampf(f.zTarget - 0.06f, 0.24f, 0.90f);
            }
        }
    } else if (f.species == 10) {
        // #10 Seahorse: wakes from cling & performs joyful 3D vertical 360-deg spiral twirl + bubble tower!
        f.quirk = FishQuirk::SeahorseTwirl;
        f.quirkUntil = time + 1.9f;
        f.trickAnchorZ = f.z;
        f.trickStartDir = faceDir;
        f.quirkAnchorX = f.x;
        f.quirkAnchorY = std::max(54.0f, f.y - 10.0f);
        f.zTarget = std::min(0.88f, f.z + 0.14f);
        f.vy = -24.0f;
        setFishMood(f, FishMood::Note, 1.9f);
        const int count = doubleTap ? 6 : 4;
        for (int i = 0; i < count; ++i)
            spawnTrailDot(f.x + sinf(i * 1.4f) * 7.0f, f.y - 8.0f - i * 4.0f, 0, -18.0f - i * 3.0f, i < 2 ? 3 : 2);
    } else if (f.species == 11) {
        // #11 Lionfish: startled majestic candy-cane feathered fan flare + poised 1.4s front-glass hover!
        f.quirk = FishQuirk::TerritorialFlare;
        f.quirkUntil = time + 2.2f;
        f.trickStartDir = faceDir;
        f.zTarget = 0.88f;
        f.vx = -dir * 12.0f;
        f.vy = -7.0f;
        f.reactionUntil = std::max(f.reactionUntil, time + 2.2f);
        setFishMood(f, FishMood::Surprised, 1.5f);
        spawnShockWave(f.x, f.y, 38.0f, 0.68f, 1);
        spawnPopBurst(f.x, f.y - 6.0f, 2);
        for (int j = 0; j < activeFishCount; ++j) {
            if (j == selected || fish[j].activity != FishActivity::Swim) continue;
            const float dx = fish[j].x - f.x, dy = fish[j].y - f.y;
            if (dx * dx + dy * dy < 62.0f * 62.0f) {
                fish[j].vx += (dx >= 0 ? 24.0f : -24.0f);
            }
        }
    } else if (f.species == 14) {
        // #14 Starlight Jellyfish: 2-beat glowing pastel bell-pulse + lantern wave + rising starlight!
        f.quirk = FishQuirk::JellyPulse;
        f.quirkUntil = time + 2.1f;
        f.trickAnchorZ = f.z;
        f.zTarget = std::min(0.90f, f.z + 0.14f);
        f.vy = -24.0f;
        spawnShockWave(f.x, f.y, 58.0f, 0.92f, 2);
        spawnPopBurst(f.x, f.y - 8.0f, 0);
        for (int k = 0; k < 3; ++k)
            spawnPetal(f.x + (k - 1) * 7.0f, f.y - 4.0f, (k - 1) * 6.0f, -12.0f, 2u);
        setFishMood(f, FishMood::Note, 1.8f);
    } else if (f.species == 15) {
        // #15 Sakura Axolotl: scampers to front glass, turns cute smile +90 deg toward user, flutters pink gills & scatters sakura petals!
        f.quirk = FishQuirk::AxolotlStroll;
        f.quirkUntil = time + 2.4f;
        f.zTarget = 0.86f;
        f.vy = -12.0f;
        setFishMood(f, FishMood::Heart, 2.0f);
        spawnHeart(f.x, f.y - 12.0f);
        for (int i = 0; i < 5; ++i)
            spawnPetal(f.x + (i - 2.0f) * 6.5f, f.y - 6.0f, (i - 2.0f) * 8.5f, -12.0f - (i % 2) * 5.0f, 0u);
    } else if (f.species == 16) {
        // #16 Coral Octopus: tentacles-first jet hop holding 3/4-front eye contact + dreamy pastel galaxy ink ring!
        spawnInkPuff(f.x, f.y);
        f.zTarget = std::min(0.90f, f.z + 0.14f);
        if (doubleTap) {
            f.quirk = FishQuirk::HeadPet;
            f.quirkUntil = time + 1.5f;
            f.quirkAnchorX = f.x;
            f.quirkAnchorY = f.y;
            f.petBlissUntil = time + 1.8f;
            f.vx *= 0.25f;
            f.vy = -10.0f;
            setFishMood(f, FishMood::Heart, 1.8f);
            spawnHeart(f.x, f.y - 12.0f);
        } else {
            f.quirk = FishQuirk::OctoJetPeek;
            f.quirkUntil = time + 1.35f;
            f.trickStartDir = faceDir;
            f.vx = -dir * 48.0f;
            f.vy = -14.0f;
            setFishMood(f, FishMood::Surprised, 1.2f);
        }
        addAffection(f.species, 3);
        emitSoundAt(SoundEvent::OctopusInk, f.x);
        return true;
    } else if (f.species == 17) {
        // #17 Baby Sea Turtle: 1st tap 3/4 emerald-shell showcase tuck + rainbow bubbles; 2nd tap 3D Z-arc Ocean Current Surf!
        if (doubleTap) {
            f.quirk = FishQuirk::None;
            f.quirkUntil = 0.0f;
            f.vx = dir * 56.0f;
            f.vy = -16.0f;
            f.zTarget = (f.z < 0.55f) ? 0.88f : 0.28f;
            setFishMood(f, FishMood::Note, 1.8f);
            for (int i = 0; i < 5; ++i)
                spawnTrailDot(f.x - mouthCos * float(10 + i * 5), f.y + (i % 2 ? -3.0f : 3.0f), -dir * 16.0f, -10.0f, 3);
        } else {
            f.quirk = FishQuirk::TurtleTuck;
            f.quirkUntil = time + 0.78f;
            f.trickStartDir = faceDir;
            f.zTarget = std::min(0.88f, f.z + 0.12f);
            f.vx *= 0.15f;
            f.vy = -6.0f;
            setFishMood(f, FishMood::Surprised, 0.8f);
        }
        for (int i = 0; i < 3; ++i)
            spawnBigBubble(clampf(f.x + mouthCos * float(10 + i * 5), 18.0f, float(W - 18)), f.y - 4 - i * 4, 5.8f, uint8_t(i));
    } else if (f.species == 18) {
        // #18 Yellow Boxfish: silky front-glass hover-kiss (+90 deg face-viewer) puckering lips & firing 3 staccato bubbles!
        f.quirk = FishQuirk::BoxfishHover;
        f.quirkUntil = time + 1.55f;
        f.trickStartDir = faceDir;
        f.zTarget = 0.92f;
        f.eatOpen = 0.80f;
        f.vx *= 0.20f;
        f.vy = -8.0f;
        setFishMood(f, FishMood::Note, 1.6f);
        for (int i = 0; i < 3; ++i)
            spawnTrailDot(f.x + mouthCos * float(11 + i * 6), f.y - 2 - i * 3, mouthDir * float(14.0f + i * 4.0f), -14.0f - i * 3.0f, 3);
        sfx = SoundEvent::BoxfishBubbles;
    } else if (f.species == 19) {
        // #19 Tancho Koi: serene 3D Zen S-circle + double golden ripples + petals + cheers nearby buddies (+2 affection)!
        f.quirk = FishQuirk::KoiZen;
        f.quirkUntil = time + 2.4f;
        f.trickAnchorZ = f.z;
        f.trickStartDir = faceDir;
        f.zTarget = std::min(0.88f, f.z + 0.14f);
        f.vx = dir * 24.0f;
        spawnShockWave(f.x, f.y, 54.0f, 0.95f, 1);
        spawnShockWave(f.x, f.y, 32.0f, 0.68f, 1);
        for (int i = 0; i < 4; ++i)
            spawnPetal(f.x + (i - 1.5f) * 8.0f, f.y - 4.0f, (i - 1.5f) * 7.0f, -10.0f, 1u);
        for (int j = 0; j < activeFishCount; ++j) {
            if (j == selected || fish[j].activity != FishActivity::Swim) continue;
            const float dx = fish[j].x - f.x, dy = fish[j].y - f.y;
            if (dx * dx + dy * dy < 84.0f * 84.0f) {
                addAffection(fish[j].species, 2);
                setFishMood(fish[j], FishMood::Note, 1.4f);
            }
        }
        setFishMood(f, FishMood::Note, 1.8f);
    } else if (f.species == 20) {
        // #20 Smiling Baby Beluga: front-glass 3D pitch bow + mouth pucker blowing expanding Aquarium Bubble Ring!
        f.quirk = FishQuirk::BelugaRingBow;
        f.quirkUntil = time + 1.85f;
        f.trickStartDir = faceDir;
        f.zTarget = 0.88f;
        f.eatOpen = 0.78f;
        f.vy = -18.0f;
        spawnBubbleRing(clampf(f.x + mouthCos * 18.0f, 20.0f, float(W - 20)), f.y - 6.0f, mouthDir * 10.0f);
        if (doubleTap) spawnBubbleRing(clampf(f.x + mouthCos * 25.0f, 20.0f, float(W - 20)), f.y - 16.0f, mouthDir * 13.0f);
        spawnPopBurst(f.x + mouthCos * 10.0f, f.y - 6.0f, 1);
        setFishMood(f, FishMood::Note, 1.9f);
        sfx = SoundEvent::BelugaRing;
    } else if (f.species == 21) {
        // #21 Ice Leafy Seadragon: mythical 3D Frost-Helix Flourish displaying all 7 leaf-wings + icy crystal stars!
        f.quirk = FishQuirk::AngelHeart;
        f.quirkUntil = time + 2.4f;
        f.trickAnchorZ = f.z;
        f.trickStartDir = faceDir;
        f.quirkAnchorX = f.x;
        f.quirkAnchorY = std::max(58.0f, f.y - 8.0f);
        f.zTarget = std::min(0.88f, f.z + 0.14f);
        f.vy = -20.0f;
        spawnHeart(f.x, f.y - 12.0f);
        spawnShockWave(f.x, f.y, 44.0f, 0.84f, 2);
        for (int i = 0; i < 5; ++i)
            spawnPetal(f.x + (i - 2.0f) * 7.5f, f.y - 5.0f, (i - 2.0f) * 9.5f, -11.0f, 2u);
        setFishMood(f, FishMood::Heart, 2.0f);
    }
    if (species[f.species].schooling >= .45f) {
        rallyX = f.x;
        rallyY = f.y;
        rallyUntil = time + 3.0f;
    }
    // Snappy C-Start coil-and-launch recoil on playful tap + Affection-Tier Attitude!
    // Never overwrite active species-signature quirks so newcomers still showcase every species' unique 3D personality!
    if (stars == 0 && f.quirk == FishQuirk::None && f.species != 14) {
        const float dodge = (f.x >= x) ? 1.0f : -1.0f;
        f.vx = dodge * std::max(fabsf(f.vx), 34.0f);
        if (f.mood == FishMood::None) setFishMood(f, FishMood::Question, 1.2f);
    } else if (stars >= 3 && f.quirk == FishQuirk::None && f.species != 14) {
        f.glassPeekUntil = std::max(f.glassPeekUntil, time + 2.2f);
        f.quirkAnchorX = clampf(f.x, 78.0f, 242.0f);
        f.quirkAnchorY = clampf(f.y, 72.0f, 152.0f);
    }
    if (stars < 3 && f.species != 14 && f.quirk != FishQuirk::TurtleTuck && f.quirk != FishQuirk::TerritorialFlare) {
        f.cStartTimer = 0.14f;
        f.cStartDir = f.vx >= 0.0f ? 1.0f : -1.0f;
        f.glassPeekUntil = 0.0f;
        int spooked = 0;
        for (int j = 0; j < activeFishCount && spooked < 2; ++j) {
            if (j == selected || fish[j].activity != FishActivity::Swim) continue;
            if (species[fish[j].species].schooling < 0.35f) continue;
            const float sdx = fish[j].x - f.x, sdy = fish[j].y - f.y;
            if (sdx * sdx + sdy * sdy < 56.0f * 56.0f) {
                fish[j].cStartTimer = 0.11f;
                fish[j].cStartDir = f.cStartDir;
                fish[j].vx += f.cStartDir * 16.0f;
                ++spooked;
            }
        }
    }
    addAffection(f.species, 3);
    emitSoundAt(sfx, f.x);
    return true;
}

bool Scene::tapMermaid(float x, float y) {
    if (wonder.type != WonderType::Mermaid || wonder.stage >= 2 || !inside(x, y)) return false;
    const float dx = (x - wonder.x) / 38.0f;
    const float dy = (y - wonder.y) / 34.0f;
    if (dx * dx + dy * dy > 1.0f) return false;
    wonder.stage = 2; // happy blush & kiss hearts -> graceful swim away
    wonder.stageTime = 0.0f;
    ++mermaidGreets;
    unlockCharm(3); // 小漂流瓶 charm unlocked by greeting the mermaid!
    rippleX = wonder.x;
    rippleY = wonder.y;
    rippleTime = .52f;
    emitSoundAt(SoundEvent::MermaidChime, wonder.x);
    for (int i = 0; i < 3; ++i) {
        spawnHeart(wonder.x + wonder.dir * (10.0f + i * 7.0f), wonder.y - 10.0f - i * 5.0f);
        spawnPopBurst(wonder.x + (i - 1) * 14.0f, wonder.y - 6.0f + (i % 2) * 10.0f, uint8_t(i));
        spawnBigBubble(wonder.x + wonder.dir * (12.0f + i * 6.0f), wonder.y - 4.0f, 6.2f, uint8_t(i));
    }
    return true;
}

bool Scene::tapBottle(float x, float y) {
    if (wonder.type != WonderType::Bottle || !inside(x, y)) return false;
    const float dx = x - wonder.x, dy = y - wonder.y;
    if (dx * dx + dy * dy > 26.0f * 26.0f) return false;
    const float bx = wonder.x, by = wonder.y;
    wonder.type = WonderType::None;
    nextWonderIn = 120.0f + float(random() % 110);
    ++bottlesOpened;
    checkMilestoneBadges();
    // Every opened drift bottle unlocks its souvenir charm (and 2nd+ bottle unlocks the mini bottle too!).
    unlockCharm(uint8_t(bottlesOpened % 3));
    if (bottlesOpened >= 2) unlockCharm(3);
    rippleX = bx;
    rippleY = by;
    rippleTime = .52f;
    emitSoundAt(SoundEvent::BottleOpen, bx);
    spawnPopBurst(bx, by - 6.0f, 0);
    spawnPopBurst(bx - 12.0f, by + 2.0f, 2);
    spawnPopBurst(bx + 12.0f, by + 2.0f, 1);
    // Floating surprise charm rises gently from the uncorked bottle!
    charm = {true, uint8_t(bottlesOpened % 3), bx, by - 8.0f, 0.0f};
    // Scatter 3 golden starlight double-affection pellets + 1 special Rainbow Fairy Treat!
    constexpr float offsets[4] = {-24.0f, -8.0f, 9.0f, 25.0f};
    for (int i = 0; i < 4; ++i) {
        addPellet(bx + offsets[i] * 0.6f, std::max(36.0f, by - 8.0f),
                  offsets[i] * 0.55f, 8.5f + i * 0.9f, true, i == 1);
    }
    // If the user wrote custom whisper note(s) from Phone Studio, unroll the next parchment note card!
    if (customBottleNoteCount() > 0) {
        for (int tries = 0; tries < MaxBottleNotes; ++tries) {
            const int idx = int((bottleNoteReadCursor + tries) % MaxBottleNotes);
            if (bottleNotes[idx].active) {
                bottleNoteReadCursor = uint8_t((idx + 1) % MaxBottleNotes);
                showBottleNoteCard(idx, 6.8f);
                break;
            }
        }
    }
    splash(bx, by);
    return true;
}

bool Scene::tapSubmarine(float x, float y) {
    if (wonder.type != WonderType::Submarine || wonder.stage != 0) return false;
    const float dx = x - wonder.x, dy = y - wonder.y;
    if (dx * dx + dy * dy > 36.0f * 36.0f) return false;
    // Playful interactive retro submarine: 2-flash Morse headlamp signal + porthole heart + speed burst + 2 starlight pellets!
    wonder.stage = 1;
    wonder.stageTime = 0.0f;
    wonder.vx = wonder.dir * 32.0f;
    rippleX = wonder.x;
    rippleY = wonder.y;
    rippleTime = 0.45f;
    spawnHeart(wonder.x + wonder.dir * 4.0f, wonder.y - 16.0f);
    spawnPopBurst(wonder.x + wonder.dir * 20.0f, wonder.y - 3.0f, 0);
    for (int i = 0; i < 4; ++i) {
        spawnTrailDot(wonder.x - wonder.dir * (20.0f + i * 5.0f), wonder.y + 4.0f + (i % 2) * 3.0f,
                      -wonder.dir * 16.0f, -13.0f - i * 2.0f, 3);
    }
    addPellet(clampf(wonder.x - 10.0f, 24.0f, float(W - 24)), clampf(wonder.y + 12.0f, 38.0f, 156.0f), -6.0f, 8.8f, true);
    addPellet(clampf(wonder.x + 10.0f, 24.0f, float(W - 24)), clampf(wonder.y + 14.0f, 38.0f, 156.0f),  6.0f, 9.6f, true);
    emitSoundAt(SoundEvent::WonderSub, wonder.x);
    emitSoundAt(SoundEvent::FishHappy, wonder.x);
    return true;
}

bool Scene::spawnSandTreasure(float atX) {
    float tx = atX;
    if (tx < 36.0f || tx > float(W - 36)) {
        // Pick an open sandy clearing away from cave & clam so the buried glint is easy to spot & brush!
        for (int tries = 0; tries < 8; ++tries) {
            const float cand = 68.0f + float(random() % 184);
            if (fabsf(cand - float(caveX)) > 36.0f && fabsf(cand - clamX) > 22.0f && fabsf(cand - anemoneX) > 22.0f) {
                tx = cand;
                break;
            }
        }
        if (tx < 36.0f || tx > float(W - 36)) tx = 118.0f;
    }
    treasure = {true, false, clampf(tx, 38.0f, float(W - 38)), 225.0f, 0.0f, uint8_t(random() % 3)};
    return true;
}

bool Scene::brushSandTreasure(float x, float y) {
    if (!treasure.active || treasure.revealed) return false;
    const float dx = x - treasure.x, dy = y - treasure.y;
    if (dx * dx + dy * dy > 28.0f * 28.0f) return false;
    treasure.revealed = true;
    treasure.age = 0.0f;
    treasureBannerUntil = time + 3.2f;
    rippleX = treasure.x;
    rippleY = treasure.y - 6.0f;
    rippleTime = 0.45f;
    spawnPopBurst(treasure.x, treasure.y - 8.0f, treasure.kind);
    spawnBigBubble(treasure.x - 6.0f, treasure.y - 12.0f, 5.8f, 0);
    spawnBigBubble(treasure.x + 7.0f, treasure.y - 16.0f, 6.4f, 1);
    for (int i = 0; i < 4; ++i) {
        spawnTrailDot(treasure.x + float(i - 1.5f) * 5.0f, treasure.y - 6.0f,
                      float(i - 1.5f) * 9.0f, -15.0f - (i & 1) * 4.0f, 2);
    }
    // Sand crab excitedly hops & waves claws toward the newly unearthed treasure!
    if (time >= crabShyUntil && !crabDragged && !crabSettling) {
        crabDir = (treasure.x >= crabX) ? 1.0f : -1.0f;
        crabHop = 0.92f;
        crabWaveUntil = std::max(crabWaveUntil, time + 3.2f);
        crabPause = 0.0f;
    }
    for (int i = 0; i < activeFishCount; ++i) {
        if (fish[i].activity == FishActivity::Swim) {
            addAffection(fish[i].species, 4);
            fish[i].reactionUntil = std::max(fish[i].reactionUntil, time + 1.6f);
        }
    }
    emitSoundAt(SoundEvent::LuckyPearl, treasure.x);
    dropFairyTreat(clampf(treasure.x, 36.0f, float(W - 36)), 54.0f); // Bonus Rainbow Fairy Treat surprise!
    completeDailyGoal(DailyPlay);
    return true;
}

bool Scene::spawnWonder(WonderType type) {
    if (type == WonderType::None) return false;
    if (type == WonderType::Lanternfish) return spawnLanternfish();
    wonder = {};
    wonder.type = type;
    wonder.dir = (random() & 1) ? 1 : -1;
    wonder.elapsed = 0.0f;
    wonder.stage = 0;
    wonder.stageTime = 0.0f;
    wonder.auxTimer = 0.0f;
    wonder.cuePlayed = false;
    lastWonder = type;
    ++wondersSeen;
    const unsigned wIdx = static_cast<unsigned>(type) - 1;
    if (wIdx < WonderKindCount) {
        if (wonderCounts[wIdx] == 0) unreadDiscovery = true;
        if (wonderCounts[wIdx] < 99) ++wonderCounts[wIdx];
        wonderDirty = true;
        checkMilestoneBadges();
    }
    if (type == WonderType::Whale || type == WonderType::Manta) unlockCharm(0); // 幸运海星
    else if (type == WonderType::RainRainbow) unlockCharm(2);                    // 四叶海草
    switch (type) {
        case WonderType::Whale:
            // v31.0 Colossal Realistic Blue Whale (60%) & Realistic Humpback Whale (40%), randomly alternating!
            v13Rng = (v13Rng ^ randomState) * 1664525u + 1013904223u;
            wonder.variant = uint8_t(((v13Rng >> 16) % 5u) < 3u ? 0u : 1u);
            wonder.x = wonder.dir > 0 ? -212.0f : float(W + 212);
            wonder.baseY = (wonder.variant == 1u ? 108.0f : 102.0f) + float(random() % 18);
            wonder.y = wonder.baseY;
            wonder.vx = wonder.dir * 13.0f;
            wonder.duration = 60.0f;
            queueFfatSfx(0); // Lush FFat deep-sea whale choir!
            break;
        case WonderType::Manta:
            // Giant Manta Squadron (151x84 lead manta + 2 trailing deep-sea escort mantas in graceful V-formation!)
            wonder.x = wonder.dir > 0 ? -105.0f : float(W + 105);
            wonder.baseY = 82.0f + float(random() % 28);
            wonder.y = wonder.baseY;
            wonder.vx = wonder.dir * 16.0f;
            wonder.duration = 36.0f;
            break;
        case WonderType::Submarine:
            wonder.x = wonder.dir > 0 ? -40.0f : float(W + 40);
            wonder.baseY = 86.0f + float(random() % 34);
            wonder.y = wonder.baseY;
            wonder.vx = wonder.dir * 20.0f;
            wonder.duration = 24.0f;
            break;
        case WonderType::Mermaid:
            // Approaches gracefully from one side and peeks curiously near the glass!
            wonder.x = wonder.dir > 0 ? -38.0f : float(W + 38);
            wonder.baseY = 114.0f + float(random() % 20);
            wonder.y = wonder.baseY;
            wonder.vx = wonder.dir * 38.0f;
            wonder.duration = 16.0f;
            mermaidCooldown = time + 75.0f;
            // Lead-in starlight bubbles announce her arrival!
            for (int i = 0; i < 3; ++i) {
                spawnBigBubble(wonder.dir > 0 ? 18.0f + i * 8.0f : float(W - 18 - i * 8),
                               wonder.baseY + 20.0f - i * 7.0f, 5.8f, uint8_t(i));
            }
            break;
        case WonderType::MoonJellies:
            wonder.x = float(W / 2);
            wonder.baseY = 120.0f;
            wonder.y = 120.0f;
            wonder.duration = 26.0f;
            break;
        case WonderType::Bottle:
            wonder.x = 76.0f + float(random() % 168);
            wonder.baseY = wonder.x; // reuse baseY as horizontal sway anchor!
            wonder.y = 26.0f;
            wonder.vx = 0.0f;
            wonder.duration = 26.0f;
            break;
        case WonderType::RainRainbow:
            wonder.duration = 38.0f; // 0..24s gentle rain, 24..38s warm sunbeam + underwater rainbow!
            nextRainIn = 1500.0f + float(random() % 600); // ~25-35 min until next natural shower
            break;
        case WonderType::BlueTears:
            // Nighttime bioluminescent ice-cyan wave (~26s): glowing surf + fish/finger starlight wake trails!
            wonder.x = float(W / 2);
            wonder.baseY = 34.0f;
            wonder.y = 34.0f;
            wonder.duration = 26.0f;
            for (int i = 0; i < 10; ++i) {
                spawnBioGlow(22.0f + i * 30.0f, 32.0f + float((i % 3) * 6),
                             float(int(random() % 11) - 5), 4.0f + float(i % 3) * 2.0f);
            }
            emitSound(SoundEvent::BlueTears);
            break;
        default:
            wonder.type = WonderType::None;
            return false;
    }
    return true;
}

float Scene::liveRainAmbientLevel() const {
    return (liveWeather == WeatherKind::Rain) ? 0.56f : 0.0f;
}

float Scene::snowAudioLevel() const {
    return (liveWeather == WeatherKind::Snow) ? 0.62f : 0.0f;
}

float Scene::windAudioLevel() const {
    return (liveWeather == WeatherKind::Windy) ? 0.58f : 0.0f;
}

float Scene::rainAudioLevel() const {
    float lvl = liveRainAmbientLevel();
    if (wonder.type == WonderType::RainRainbow && wonder.stage == 0) {
        const float t = wonder.elapsed;
        float wLvl = 1.0f;
        if (t < 2.0f) wLvl = clampf(t * 0.5f, 0.0f, 1.0f);
        else if (t > 21.5f) wLvl = clampf((24.0f - t) / 2.5f, 0.0f, 1.0f);
        if (wLvl > lvl) lvl = wLvl;
    }
    return lvl;
}

float Scene::whaleAudioPresence() const {
    if (wonder.type != WonderType::Whale) return 0.0f;
    const float dist = fabsf(wonder.x - float(W) * 0.5f);
    return clampf(1.0f - (dist - 140.0f) / 140.0f, 0.0f, 1.0f);
}

bool Scene::rainbowActive() const {
    return wonder.type == WonderType::RainRainbow && wonder.stage == 1;
}

bool Scene::spawnLanternfish() {
    const bool fromLeft = (random() & 1) == 0;
    lantern.active = true;
    lantern.x = fromLeft ? -26.0f : float(W + 26);
    // v31.0 Full-depth random cruising height across upper, mid, and deep water (64..167, safely below tilted waterline!)
    v13Rng = (v13Rng ^ randomState) * 1664525u + 1013904223u;
    const float minSurf = std::max(60.0f, waterSurfaceYAt(fromLeft ? 32.0f : float(W - 32)) + 16.0f);
    lantern.y = clampf(64.0f + float((v13Rng >> 16) % 104u), minSurf, 168.0f);
    v13Rng = v13Rng * 1664525u + 1013904223u;
    lantern.targetY = clampf(62.0f + float((v13Rng >> 16) % 106u), minSurf, 168.0f);
    lantern.nextDepthAt = time + 4.5f + float((v13Rng >> 24) % 4u);
    lantern.vx = fromLeft ? 13.5f : -13.5f;
    lantern.phase = 0.0f;
    lantern.bulbColor = uint8_t(random() % 3);
    lantern.pulseUntil = time + 1.1f;
    lantern.stayUntil = time + 24.0f;
    lantern.nextIn = 54.0f + float(random() % 34);
    ++wondersSeen;
    if (wonderCounts[8] == 0) unreadDiscovery = true;
    if (wonderCounts[8] < 99) ++wonderCounts[8];
    wonderDirty = true;
    checkMilestoneBadges();
    emitSoundAt(SoundEvent::MusicNote3, lantern.x);
    return true;
}

bool Scene::tapLanternfish(float x, float y) {
    if (!lantern.active || !inside(x, y)) return false;
    const float dir = lantern.vx >= 0.0f ? 1.0f : -1.0f;
    const float bx = lantern.x + dir * 20.0f;
    const float by = lantern.y - 4.0f;
    const float dBody = (x - lantern.x) * (x - lantern.x) + (y - lantern.y) * (y - lantern.y);
    const float dBulb = (x - bx) * (x - bx) + (y - by) * (y - by);
    if (dBody > 24.0f * 24.0f && dBulb > 20.0f * 20.0f) return false;
    lantern.bulbColor = uint8_t((lantern.bulbColor + 1) % 3);
    lantern.pulseUntil = time + 1.4f;
    lantern.stayUntil = std::max(lantern.stayUntil, time + 10.0f);
    emitSoundAt(SoundEvent::MusicNote5, bx);
    spawnShockWave(bx, by, 44.0f, 0.72f, lantern.bulbColor == 1 ? 2 : (lantern.bulbColor == 0 ? 1 : 0));
    spawnPopBurst(bx, by, lantern.bulbColor);
    for (int i = 0; i < 3; ++i) {
        spawnTrailDot(bx + (i - 1) * 5.0f, by - 4.0f, (i - 1) * 8.0f, -15.0f, 2);
    }
    completeDailyGoal(DailyPlay);
    return true;
}

bool Scene::tapChest(float x, float y) {
    if (!propEnabled(PropChest) || !inside(x, y)) return false;
    if (fabsf(x - chestX) > 22.0f || y < chestY - 26.0f || y > chestY + 14.0f) return false;
    chestOpenUntil = time + 5.8f;
    chestBannerUntil = time + 3.2f;
    emitSoundAt(SoundEvent::BottleOpen, chestX);
    emitSoundAt(SoundEvent::LuckyPearl, chestX);
    rippleX = chestX;
    rippleY = chestY - 12.0f;
    rippleTime = 0.50f;
    spawnShockWave(chestX, chestY - 10.0f, 40.0f, 0.72f, 1);
    spawnPopBurst(chestX, chestY - 14.0f, 0);
    for (int i = 0; i < 4; ++i) {
        spawnBigBubble(chestX + (i - 1.5f) * 6.5f, chestY - 16.0f - i * 6.0f, 5.2f + (i & 1) * 1.3f, uint8_t(i % 3));
    }
    for (int i = 0; i < 5; ++i) {
        spawnTrailDot(chestX + (i - 2) * 5.0f, chestY - 12.0f, (i - 2) * 7.0f, -20.0f - i * 3.0f, 3);
    }
    for (int i = 0; i < activeFishCount; ++i) {
        addAffection(fish[i].species, 2);
        if (fish[i].activity == FishActivity::Swim && fabsf(fish[i].x - chestX) < 96.0f) {
            setFishMood(fish[i], FishMood::Note, 1.8f);
        }
    }
    hermit.danceUntil = std::max(hermit.danceUntil, time + 2.0f);
    completeDailyGoal(DailyFocusOrClam);
    return true;
}

bool Scene::chestAtTouch(float x, float y) const {
    return propEnabled(PropChest) && inside(x, y) && fabsf(x - chestX) <= 20.0f && y >= chestY - 26.0f && y <= chestY + 12.0f;
}

bool Scene::beginChestDrag(int touchX, int touchY) {
    if (chestDragged || airStoneDragged || snail.dragged || caveDragged || clamDragged || anemoneDragged ||
        crabDragged || draggedCharmIdx >= 0 || draggedGrass >= 0 || draggedWaterPlant >= 0 ||
        !chestAtTouch(float(touchX), float(touchY))) return false;
    chestDragged = true;
    chestSettling = false;
    chestFallVelocity = 0.0f;
    chestDragOffsetX = int(chestX) - touchX;
    chestDragOffsetY = int(chestY) - touchY;
    return true;
}

void Scene::dragChestTo(int touchX, int touchY) {
    if (!chestDragged) return;
    chestX = clampf(float(touchX + chestDragOffsetX), 24.0f, float(W - 24));
    chestY = clampf(float(touchY + chestDragOffsetY), 76.0f, 234.0f);
}

void Scene::endChestDrag() {
    if (!chestDragged) return;
    chestDragged = false;
    const float minY = sandMidSlopeY(chestX) + 2.0f;
    const float defY = clampf(sandFrontLipY(chestX) - 3.2f, minY + 3.0f, 234.0f);
    chestTargetY = planASeabedTargetY(chestY, minY, defY, 234.0f);
    if (fabsf(chestY - chestTargetY) > 0.5f) {
        chestSettling = true;
        chestFallVelocity = 0.0f;
    } else {
        chestY = chestTargetY;
        chestSettling = false;
        emitSoundAt(SoundEvent::SandDrop, chestX);
        spawnSandBurst(chestX, chestY + 2.0f, 3, 14.0f);
    }
    layoutDirty = true;
}

void Scene::setChestPositionX(float x) {
    chestX = clampf(x, 24.0f, float(W - 24));
    const float minY = sandMidSlopeY(chestX) + 2.0f;
    chestY = chestTargetY = clampf(sandFrontLipY(chestX) - 3.2f, minY + 3.0f, 234.0f);
    chestDragged = chestSettling = false;
    chestFallVelocity = 0.0f;
}

// v6.0 Seabed Air Stone Bubbler (draggable + 3-mode soft/rich/off!)
bool Scene::airStoneAtTouch(float x, float y) const {
    return propEnabled(PropAirStone) && inside(x, y) && fabsf(x - airStoneX) <= 18.0f && y >= airStoneY - 18.0f && y <= airStoneY + 10.0f;
}

void Scene::setAirStoneMode(uint8_t mode) {
    airStoneMode = mode <= 2 ? mode : 1;
    if (airStoneMode == 0) {
        for (auto &b : airBubbles) b.active = false;
    }
}

void Scene::cycleAirStoneMode() {
    airStoneMode = (airStoneMode + 1u) % 3u;
    airBannerUntil = time + 2.6f;
    if (airStoneMode == 0) {
        emitSoundAt(SoundEvent::TapWater, airStoneX);
    } else {
        emitSoundAt(airStoneMode == 2 ? SoundEvent::BoxfishBubbles : SoundEvent::BubblePop, airStoneX);
        for (int k = 0; k < (airStoneMode == 2 ? 5 : 3); ++k) {
            spawnTrailDot(airStoneX + (k - 2) * 3.0f, airStoneY - 8.0f, (k - 2) * 5.0f, -22.0f - k * 3.0f, 2);
        }
    }
    rippleX = airStoneX;
    rippleY = airStoneY - 6.0f;
    rippleTime = 0.36f;
    completeDailyGoal(DailyPlay);
    layoutDirty = true;
}

bool Scene::tapAirStone(float x, float y) {
    if (!airStoneAtTouch(x, y)) return false;
    cycleAirStoneMode();
    return true;
}

bool Scene::beginAirStoneDrag(int touchX, int touchY) {
    if (airStoneDragged || chestDragged || snail.dragged || caveDragged || clamDragged || anemoneDragged ||
        crabDragged || draggedCharmIdx >= 0 || draggedGrass >= 0 || draggedWaterPlant >= 0 ||
        !airStoneAtTouch(float(touchX), float(touchY))) return false;
    airStoneDragged = true;
    airStoneSettling = false;
    airStoneFallVelocity = 0.0f;
    airStoneDragOffsetX = int(airStoneX) - touchX;
    airStoneDragOffsetY = int(airStoneY) - touchY;
    return true;
}

void Scene::dragAirStoneTo(int touchX, int touchY) {
    if (!airStoneDragged) return;
    airStoneX = clampf(float(touchX + airStoneDragOffsetX), 26.0f, float(W - 26));
    airStoneY = clampf(float(touchY + airStoneDragOffsetY), 84.0f, 235.0f);
}

void Scene::endAirStoneDrag() {
    if (!airStoneDragged) return;
    airStoneDragged = false;
    const float minY = sandMidSlopeY(airStoneX) + 2.0f;
    const float defY = clampf(sandFrontLipY(airStoneX) + 6.8f, minY + 5.0f, 234.0f);
    airStoneTargetY = planASeabedTargetY(airStoneY, minY, defY, 234.0f);
    if (fabsf(airStoneY - airStoneTargetY) > 0.5f) {
        airStoneSettling = true;
        airStoneFallVelocity = 0.0f;
    } else {
        airStoneY = airStoneTargetY;
        airStoneSettling = false;
        emitSoundAt(SoundEvent::SandDrop, airStoneX);
        spawnSandBurst(airStoneX, airStoneY + 1.0f, 3, 12.0f);
    }
    layoutDirty = true;
}

void Scene::setAirStonePositionX(float x) {
    airStoneX = clampf(x, 26.0f, float(W - 26));
    const float minY = sandMidSlopeY(airStoneX) + 2.0f;
    airStoneY = airStoneTargetY = clampf(sandFrontLipY(airStoneX) + 6.8f, minY + 5.0f, 234.0f);
    airStoneDragged = airStoneSettling = false;
    airStoneFallVelocity = 0.0f;
}

// v6.0 Hidden Pentatonic Underwater Wind-Chime Play (5 notes within 6.5s -> Mini Fish Concert!)
void Scene::playWindChimeAt(float x, float y) {
    const int noteIdx = std::max(0, std::min(4, int((x * 5.0f) / float(W))));
    emitSoundAt(static_cast<SoundEvent>(static_cast<int>(SoundEvent::MusicNote0) + noteIdx), x);
    if (time <= chimeWindowUntil) {
        ++chimeStreak;
    } else {
        chimeStreak = 1;
    }
    chimeWindowUntil = time + 6.5f;
    spawnTrailDot(x, std::max(32.0f, y - 8.0f), 0.0f, -14.0f, 3);
    if (chimeStreak >= 5) {
        chimeStreak = 0;
        chimeWindowUntil = -1.0f;
        chimeConcertUntil = time + 4.2f;
        emitSound(SoundEvent::ChimeConcert);
        // Invite up to 4 swimming fish into a delighted listening semicircle around the chime!
        int invited = 0;
        for (int i = 0; i < activeFishCount && invited < 4; ++i) {
            auto &f = fish[i];
            if (f.activity != FishActivity::Swim) continue;
            const float dx = x - f.x;
            f.vx = dx >= 0.0f ? 26.0f : -26.0f;
            f.reactionUntil = std::max(f.reactionUntil, time + 2.6f);
            setFishMood(f, (invited & 1) ? FishMood::Heart : FishMood::Note, 2.8f);
            addAffection(f.species, 3);
            spawnHeart(f.x, f.y - 12.0f);
            ++invited;
        }
        completeDailyGoal(DailyPlay);
    }
}

// v6.0 Gentle Bedside Sunrise Wake-Up Alarm!
void Scene::setAlarm(bool enabled, uint8_t hour, uint8_t minute) {
    alarmEnabled = enabled;
    alarmHour = hour % 24;
    alarmMinute = minute % 60;
    if (!alarmEnabled) {
        alarmRinging = false;
        sunriseGlow = 0.0f;
        alarmRingElapsed = 0.0f;
    }
    alarmDismissMin = -1;
}

void Scene::cycleAlarmPreset() {
    static constexpr uint8_t presetH[6] = {6, 7, 7, 8, 8, 9};
    static constexpr uint8_t presetM[6] = {30, 0, 30, 0, 30, 0};
    if (!alarmEnabled) {
        setAlarm(true, presetH[0], presetM[0]);
    } else {
        int cur = -1;
        for (int i = 0; i < 6; ++i) {
            if (alarmHour == presetH[i] && alarmMinute == presetM[i]) { cur = i; break; }
        }
        if (cur >= 0 && cur < 5) {
            setAlarm(true, presetH[cur + 1], presetM[cur + 1]);
        } else {
            setAlarm(false, 7, 30);
        }
    }
    emitSound(alarmEnabled ? SoundEvent::ChimeBell : SoundEvent::TapWater);
}

bool Scene::dismissAlarm() {
    if (!alarmRinging && sunriseGlow <= 0.02f) return false;
    const bool wasRinging = alarmRinging;
    alarmRinging = false;
    sunriseGlow = 0.0f;
    alarmRingElapsed = 0.0f;
    alarmDismissDay = calDate.valid() ? calDate.code() : 1u;
    alarmDismissMin = int16_t(alarmMinutesOfDay());
    if (wasRinging) {
        alarmWakeBannerUntil = time + 4.5f;
        emitSound(SoundEvent::ChimeBell);
        for (int i = 0; i < activeFishCount && i < 3; ++i) {
            if (fish[i].activity == FishActivity::Swim) {
                setFishMood(fish[i], FishMood::Heart, 2.4f);
                spawnHeart(fish[i].x, fish[i].y - 12.0f);
            }
        }
    }
    return true;
}

void Scene::triggerAlarmNow() {
    alarmRinging = true;
    sunriseGlow = 1.0f;
    alarmRingElapsed = 0.0f;
    alarmChimeNext = 0.0f;
    // Gently wake sleeping fish out of the cave to greet the morning!
    for (int i = 0; i < activeFishCount; ++i) {
        if (fish[i].activity == FishActivity::Hidden || fish[i].activity == FishActivity::HiddenGrass) {
            fish[i].wakeTime = std::min(fish[i].wakeTime, time + 0.4f + float(i) * 0.35f);
        }
    }
}

// v7.0 Wall-Crawling Golden Mystery Snail, Origami Paper Boat, 3 Desk Clock Watchfaces & Fish Life Rhythms!
bool Scene::snailAtTouch(float x, float y) const {
    return propEnabled(PropSnail) && inside(x, y) && fabsf(x - snail.x) <= 18.0f && fabsf(y - snail.y) <= 18.0f;
}

bool Scene::tapSnail(float x, float y) {
    if (!snailAtTouch(x, y)) return false;
    snail.dragged = false;
    snail.tuckedUntil = time + 3.6f;
    if (snail.surface != 1) {
        // Shyly loses grip on the glass wall or front glass and floats down on a bubble-parachute!
        snail.falling = true;
        snail.vy = 18.0f;
        snail.fallSpin = 0.0f;
        snail.chuteBubbleCd = 0.0f;
    }
    rippleX = snail.x;
    rippleY = snail.y;
    rippleTime = 0.36f;
    const float bvx = snail.surface == 0 ? 12.0f : (snail.surface == 2 ? -12.0f : 0.0f);
    spawnTrailDot(snail.x, snail.y - 6.0f, bvx, -16.0f, 2);
    spawnTrailDot(snail.x + 3.0f, snail.y - 10.0f, 0.0f, -20.0f, 1);
    emitSoundAt(SoundEvent::BubblePop, snail.x);
    completeDailyGoal(DailyPlay);
    return true;
}

bool Scene::beginSnailDrag(int touchX, int touchY) {
    if (snail.dragged || chestDragged || airStoneDragged || caveDragged || clamDragged || anemoneDragged ||
        crabDragged || draggedCharmIdx >= 0 || draggedGrass >= 0 || draggedWaterPlant >= 0 ||
        !snailAtTouch(float(touchX), float(touchY))) return false;
    snail.dragged = true;
    snail.falling = false;
    snail.tuckedUntil = std::max(snail.tuckedUntil, time + 1.2f);
    snail.dragOffsetX = int(snail.x + 0.5f) - touchX;
    snail.dragOffsetY = int(snail.y + 0.5f) - touchY;
    emitSoundAt(SoundEvent::TapWater, snail.x);
    return true;
}

void Scene::dragSnailTo(int touchX, int touchY) {
    if (!snail.dragged) return;
    snail.x = clampf(float(touchX + snail.dragOffsetX), 11.0f, float(W - 11));
    snail.y = clampf(float(touchY + snail.dragOffsetY), 44.0f, 231.0f);
    snail.tuckedUntil = std::max(snail.tuckedUntil, time + 0.8f);
}

void Scene::endSnailDrag() {
    if (!snail.dragged) return;
    snail.dragged = false;
    if (snail.x <= 24.0f && snail.y < 216.0f) {
        snail.surface = 0;
        snail.x = 11.0f;
        snail.dir = -1;
        snail.falling = false;
        snail.tuckedUntil = time + 0.7f;
        emitSoundAt(SoundEvent::SurfaceKiss, snail.x);
    } else if (snail.x >= float(W - 24) && snail.y < 216.0f) {
        snail.surface = 2;
        snail.x = float(W - 11);
        snail.dir = 1;
        snail.falling = false;
        snail.tuckedUntil = time + 0.7f;
        emitSoundAt(SoundEvent::SurfaceKiss, snail.x);
    } else if (snail.y >= 216.0f) {
        snail.surface = 1;
        snail.y = 231.0f;
        snail.falling = false;
        snail.tuckedUntil = time + 0.8f;
        spawnSandBurst(snail.x, 232.0f, 3, 12.0f);
        emitSoundAt(SoundEvent::SandDrop, snail.x);
    } else {
        // Released in mid-water -> gentle spiral bubble-parachute descent to the sand floor!
        snail.falling = true;
        snail.vy = 14.0f;
        snail.fallSpin = 0.0f;
        snail.chuteBubbleCd = 0.0f;
        snail.tuckedUntil = time + 2.8f;
        spawnTrailDot(snail.x, snail.y - 8.0f, -4.0f, -18.0f, 2);
        spawnTrailDot(snail.x, snail.y - 10.0f, 4.0f, -20.0f, 1);
        emitSoundAt(SoundEvent::BubblePop, snail.x);
    }
    completeDailyGoal(DailyPlay);
}

void Scene::summonSnailToWall(uint8_t wall) {
    snail.falling = false;
    snail.dragged = false;
    snail.tuckedUntil = -1.0f;
    if (wall == 0) {
        snail.surface = 0;
        snail.x = 11.0f;
        snail.y = 148.0f;
        snail.dir = -1;
    } else if (wall == 2) {
        snail.surface = 2;
        snail.x = float(W - 11);
        snail.y = 148.0f;
        snail.dir = 1;
    } else if (wall == 3) {
        summonSnailToFrontGlass();
    } else {
        snail.surface = 1;
        snail.x = 120.0f;
        snail.y = 231.0f;
        snail.dir = 1;
    }
}

void Scene::summonSnailToFrontGlass() {
    snail.falling = false;
    snail.dragged = false;
    snail.tuckedUntil = -1.0f;
    snail.surface = 3;
    snail.x = clampf(snail.x, 48.0f, float(W - 48));
    snail.y = clampf(snail.y, 82.0f, 186.0f);
    v7Rng = v7Rng * 1664525u + 1013904223u;
    snail.frontVx = ((v7Rng >> 16) & 1u) ? 7.6f : -7.6f;
    snail.frontVy = -4.6f;
    snail.frontStayUntil = time + 17.0f + float((v7Rng >> 20) % 8u);
    snail.frontCooldown = 52.0f;
}

bool Scene::triggerWaveGreeting(float x, float y) {
    if (!inside(x, y)) return false;
    waveGreetUntil = time + 4.4f;
    int greeted = 0;
    for (int i = 0; i < activeFishCount && greeted < 3; ++i) {
        auto &f = fish[i];
        if (f.activity != FishActivity::Swim) continue;
        f.glassPeekUntil = std::max(f.glassPeekUntil, time + 4.2f);
        f.zTarget = 0.96f;
        f.reactionUntil = std::max(f.reactionUntil, time + 2.4f);
        const float dx = x - f.x;
        f.vx = clampf(dx * 0.65f, -38.0f, 38.0f);
        f.vy = clampf((y - f.y) * 0.45f, -20.0f, 20.0f);
        setFishMood(f, (greeted == 0) ? FishMood::Heart : FishMood::Question, 2.4f);
        ++greeted;
    }
    if (greeted == 0) return false;
    spawnHeart(clampf(x, 24.0f, float(W - 24)), clampf(y - 10.0f, 36.0f, 180.0f));
    spawnTrailDot(x - 6.0f, y, -6.0f, -16.0f, 2);
    spawnTrailDot(x + 6.0f, y, 6.0f, -15.0f, 2);
    emitSoundAt(SoundEvent::SurfaceKiss, x);
    completeDailyGoal(DailyPlay);
    return true;
}

bool Scene::pokeSandAt(float x, float y) {
    if (!inside(x, y)) return false;
    const float sy = clampf(y, 212.0f, 234.0f);
    spawnSandBurst(x, sy, 4, 18.0f);
    rippleX = x;
    rippleY = sy - 6.0f;
    rippleTime = 0.38f;
    emitSoundAt(SoundEvent::SandDrop, x);
    // Nearby idle fish swims over curiously to inspect the poked sand spot!
    int best = -1;
    float bestD2 = 135.0f * 135.0f;
    for (int i = 0; i < activeFishCount; ++i) {
        const auto &f = fish[i];
        if (f.activity != FishActivity::Swim || f.quirk != FishQuirk::None) continue;
        const float dx = x - f.x, dy = 184.0f - f.y;
        const float d2 = dx * dx + dy * dy;
        if (d2 < bestD2) { bestD2 = d2; best = i; }
    }
    if (best >= 0) {
        auto &f = fish[best];
        f.quirk = FishQuirk::GouramiExplore;
        f.quirkUntil = time + 2.3f;
        f.quirkAnchorX = clampf(x, 26.0f, float(W - 26));
        f.quirkAnchorY = 184.0f;
        setFishMood(f, FishMood::Question, 1.8f);
    }
    // 1-in-3 joyful seabed surprise: gleaming pearl micro-bubble + heart!
    v13Rng = v13Rng * 1664525u + 1013904223u;
    if (((v13Rng >> 16) % 3u) == 0u) {
        spawnTrailDot(x, sy - 4.0f, 0.0f, -22.0f, 3);
        spawnHeart(x, sy - 12.0f);
    }
    completeDailyGoal(DailyPlay);
    return true;
}

bool Scene::spawnPaperBoat() {
    boat.active = true;
    v7Rng = v7Rng * 1664525u + 1013904223u;
    const bool fromLeft = ((v7Rng >> 16) & 1u) == 0u;
    boat.x = fromLeft ? 28.0f : float(W - 28);
    boat.vx = fromLeft ? 9.5f : -9.5f;
    boat.phase = 0.0f;
    boat.rock = 0.6f;
    boat.elapsed = 0.0f;
    boat.duration = 42.0f;
    boat.hopY = 0.0f;
    boat.hopVy = 0.0f;
    boat.waveCharge = 0.0f;
    boat.lastTiltSign = 0;
    boat.bannerUntil = time + 3.2f;
    boat.nextBoatIn = 380.0f + float((v7Rng >> 20) % 200u);
    emitSoundAt(SoundEvent::TapWater, boat.x);
    return true;
}

bool Scene::triggerBoatWaveHop() {
    if (!boat.active) return false;
    boat.hopVy = 76.0f;
    boat.hopY = std::max(boat.hopY, 1.5f);
    boat.rock = 1.0f;
    boat.waveCharge = 0.0f;
    rippleX = boat.x;
    rippleY = 38.0f;
    rippleTime = 0.56f;
    emitSoundAt(SoundEvent::BubblePop, boat.x);
    spawnPopBurst(boat.x, 36.0f, 2);
    spawnTrailDot(boat.x - 9.0f, 40.0f, -14.0f, -12.0f, 2);
    spawnTrailDot(boat.x + 9.0f, 40.0f, 14.0f, -12.0f, 2);
    for (int i = 0; i < activeFishCount; ++i) {
        auto &f = fish[i];
        if (f.activity == FishActivity::Swim && fabsf(f.x - boat.x) < 120.0f) {
            f.reactionUntil = std::max(f.reactionUntil, time + 1.8f);
            setFishMood(f, FishMood::Note, 1.8f);
        }
    }
    return true;
}

bool Scene::spawnRollingPearl(float x) {
    v10Rng = v10Rng * 1664525u + 1013904223u;
    const float sx = x >= 0.0f ? clampf(x, 26.0f, float(W - 26)) : clampf(clamX, 26.0f, float(W - 26));
    const float dir = (fabsf(tiltX) > 0.08f) ? (tiltX >= 0.0f ? 1.0f : -1.0f)
                                             : (((v10Rng >> 16) & 1u) ? 1.0f : -1.0f);
    const float startFloor = clampf(clamY + 7.0f, 224.0f, 232.0f);
    pearl.active = true;
    pearl.x = sx;
    pearl.floorY = startFloor;
    pearl.vFloor = clampf(-tiltY * 18.0f, -14.0f, 14.0f);
    pearl.y = startFloor - 15.0f;
    pearl.vx = dir * 34.0f;
    pearl.vy = -56.0f;
    pearl.age = 0.0f;
    pearl.ttl = 14.0f;
    pearl.rot = 0.0f;
    pearl.boopCd = 0.5f;
    if (!luckyPearlBannerActive()) pearlBannerUntil = time + 3.2f;
    return true;
}

bool Scene::tapRollingPearl(float x, float y) {
    if (!pearl.active || !inside(x, y)) return false;
    const float dx = x - pearl.x, dy = y - pearl.y;
    if (dx * dx + dy * dy > 18.0f * 18.0f) return false;
    pearl.vy = -78.0f;
    pearl.vx = clampf(pearl.vx + (x < pearl.x ? 32.0f : -32.0f), -95.0f, 95.0f);
    pearl.ttl = std::min(22.0f, pearl.age + 10.0f);
    ++pearlBounces;
    emitSoundAt(SoundEvent::MusicNote2, pearl.x);
    spawnPopBurst(pearl.x, pearl.y - 6.0f, 0);
    spawnTrailDot(pearl.x, pearl.y - 6.0f, 0.0f, -18.0f, 2);
    return true;
}

void Scene::spawnBioSand(float x, float y, float r) {
    if (!(quiet || daylight < 0.38f) || y < 186.0f) return;
    BioSand *slot = nullptr;
    for (auto &b : bioSand) {
        if (!b.active) { slot = &b; break; }
    }
    if (!slot) {
        slot = &bioSand[0];
        for (auto &b : bioSand) {
            if (b.age > slot->age) slot = &b;
        }
    }
    *slot = {true, clampf(x, 12.0f, float(W - 12)), clampf(y, 206.0f, 236.0f), 0.0f, r};
}

unsigned Scene::activeBioSandCount() const {
    unsigned n = 0;
    for (const auto &b : bioSand) if (b.active) ++n;
    return n;
}

bool Scene::spawnDragonfly() {
    v10Rng = v10Rng * 1664525u + 1013904223u;
    const bool fromLeft = ((v10Rng >> 17) & 1u) == 0u;
    dfly.active = true;
    dfly.dir = fromLeft ? 1 : -1;
    dfly.kissed = false;
    dfly.x = fromLeft ? -16.0f : float(W + 16);
    dfly.y = 35.0f;
    dfly.vx = float(dfly.dir) * 44.0f;
    dfly.age = 0.0f;
    dfly.wingPhase = 0.0f;
    dfly.kissX = 96.0f + float((v10Rng >> 20) % 128u);
    dfly.nextIn = 38.0f + float((v10Rng >> 12) % 28u);
    return true;
}

uint8_t Scene::favoriteSpecies() const {
    uint8_t bestSp = activeFishCount > 0 ? fish[0].species : 0;
    int bestScore = -1;
    for (int i = 0; i < activeFishCount; ++i) {
        const uint8_t sp = fish[i].species;
        const int aff = sp < TotalSpeciesCount ? int(affection[sp]) : 0;
        const int score = aff * 2 + (isPinned(sp) ? 1 : 0);
        if (score > bestScore) {
            bestScore = score;
            bestSp = sp;
        }
    }
    return bestSp;
}

bool Scene::greetOwnerOnWake() {
    if (activeFishCount == 0) return false;
    const uint8_t favSp = favoriteSpecies();
    int favIdx = -1;
    for (int i = 0; i < activeFishCount; ++i) {
        if (fish[i].species == favSp) { favIdx = i; break; }
    }
    if (favIdx < 0) favIdx = 0;
    auto &f = fish[favIdx];
    if (f.activity != FishActivity::Swim) {
        // Pick the highest-affection swimming fish if favorite is tucked deeply asleep in cave
        for (int i = 0; i < activeFishCount; ++i) {
            if (fish[i].activity == FishActivity::Swim) { favIdx = i; break; }
        }
    }
    auto &g = fish[favIdx];
    g.zTarget = 0.96f;
    g.glassPeekUntil = std::max(g.glassPeekUntil, time + 4.2f);
    g.reactionUntil = std::max(g.reactionUntil, time + 3.2f);
    g.napPose = 0.0f;
    g.vx = clampf((160.0f - g.x) * 0.9f, -34.0f, 34.0f);
    setFishMood(g, FishMood::Heart, 3.2f);
    spawnHeart(g.x, g.y - 12.0f);
    favGreetBannerUntil = time + 3.6f;
    emitSoundAt(SoundEvent::FishHappy, g.x);
    queueFfatSfx(3); // Play user's custom FFat greeting clip if uploaded!
    return true;
}

void Scene::prepareNaturalWake(float awaySeconds) {
    if (!isfinite(awaySeconds) || awaySeconds < 0.0f) return;
    // v28.1 Snap sky/night/lotus blend immediately after >=30s sleep so Frame 1 on wake never flashes stale colors!
    if (awaySeconds >= 30.0f) {
        quietBlend = quiet ? 1.0f : 0.0f;
        daylight = daylightTarget;
        warmGlow = warmGlowTarget;
        lotusOpenBlend = (!quiet && daylight > 0.35f) ? 1.0f : 0.0f;
    }
    // After >=3 min sleep (when no timed session/game/wonder/alarm is mid-flight), silently fast-forward
    // 32..68 swim ticks (<0.8 ms CPU) so fish, snail & crabs appear naturally in motion rather than frozen!
    if (awaySeconds < 180.0f || pomoRemaining > 0.0f || pomoBreakRemaining > 0.0f ||
        hideSeek.active || alarmRinging || wonder.type != WonderType::None) {
        return;
    }
    const float oldTime = time;
    const float savedNextWonder = nextWonderIn;
    const float savedVisitorCd = visitorCooldown;
    const bool hadEgg = eggs.active;
    const float savedEggProg = eggs.progress;
    const float savedAwayDiaryUntil = awayDiaryUntil;
    const uint8_t savedSoundHead = soundHead;
    const uint8_t savedSoundTail = soundTail;
    float savedMorningYawn[N]{};
    for (int i = 0; i < activeFishCount; ++i) {
        if (fish[i].morningYawnAt > oldTime) {
            savedMorningYawn[i] = fish[i].morningYawnAt;
            fish[i].morningYawnAt = 0.0f; // Pause morning yawn ritual until user actually sees the screen!
        }
    }
    const int steps = std::min(68, std::max(32, int(awaySeconds / 15.0f)));
    for (int i = 0; i < steps; ++i) {
        if (wonder.type == WonderType::None && nextWonderIn < 18.0f) nextWonderIn = 18.0f;
        if (!visitor.active && visitorCooldown < 24.0f) visitorCooldown = 24.0f;
        step(0.12f);
        if (hadEgg && eggs.active && savedEggProg <= 0.94f && eggs.progress > 0.94f) {
            eggs.progress = 0.94f; // Always let owner witness egg hatching live!
        }
    }
    const float simDt = time - oldTime;
    if (wonder.type == WonderType::None) nextWonderIn = savedNextWonder;
    if (!visitor.active) visitorCooldown = savedVisitorCd;
    if (savedAwayDiaryUntil > oldTime) awayDiaryUntil = savedAwayDiaryUntil + simDt;
    for (int i = 0; i < activeFishCount; ++i) {
        if (savedMorningYawn[i] > oldTime) fish[i].morningYawnAt = savedMorningYawn[i] + simDt;
    }
    soundHead = savedSoundHead;
    soundTail = savedSoundTail;
}

void Scene::anticipateFeed(float x, float y) {
    if (!isfinite(x) || !isfinite(y) || hideSeek.active || alarmRinging || isNightlightMode()) return;
    feedAnticipateX = clampf(x, 22.0f, float(W - 22));
    feedAnticipateY = clampf(y, 34.0f, 175.0f);
    feedAnticipateUntil = time + 0.24f;
}

void Scene::triggerInstantSnap() {
    if (snapPending || polaroidFrameActive()) return;
    snapPending = true;
    photoFrameAge = 0.0f;
    ++photoCalls;
    completeDailyGoal(DailyPlay);
    emitSound(SoundEvent::ShutterClick);
    snapSavedBannerUntil = -1.0f; // Only the storage transaction can confirm a save.
}

bool Scene::spawnGlassDewdrop(float x, float y) {
    GlassDewdrop *slot = nullptr;
    for (auto &d : dewdrops) {
        if (!d.active) { slot = &d; break; }
    }
    if (!slot) {
        slot = &dewdrops[0];
        for (auto &d : dewdrops) if (d.age > slot->age) slot = &d;
    }
    v11Rng = v11Rng * 1664525u + 1013904223u;
    const float sx = x >= 0.0f ? clampf(x, 28.0f, float(W - 28)) : (34.0f + float((v11Rng >> 16) % 252u));
    const float sy = clampf(y, 34.0f, 110.0f);
    *slot = {true, sx, sy, 0.0f, 8.5f + float((v11Rng >> 12) % 5u), 0.35f, 0.0f};
    slot->r = 2.8f + float((v11Rng >> 8) % 3u) * 0.45f;
    return true;
}

bool Scene::tapGlassDewdrop(float x, float y) {
    if (!inside(x, y)) return false;
    for (auto &d : dewdrops) {
        if (!d.active) continue;
        const float dx = x - d.x, dy = y - d.y;
        if (dx * dx + dy * dy <= 16.0f * 16.0f) {
            d.active = false;
            emitSoundAt(SoundEvent::TapWater, d.x);
            spawnTrailDot(d.x - 4.0f, d.y, -10.0f, -8.0f, 2);
            spawnTrailDot(d.x + 4.0f, d.y + 2.0f, 10.0f, -6.0f, 2);
            spawnTrailDot(d.x, d.y - 3.0f, 0.0f, -14.0f, 1);
            return true;
        }
    }
    return false;
}

unsigned Scene::activeGlassDewdrops() const {
    unsigned n = 0;
    for (const auto &d : dewdrops) if (d.active) ++n;
    return n;
}

bool Scene::popBubbleRing(float x, float y) {
    if (!inside(x, y)) return false;
    for (auto &br : bubbleRings) {
        if (!br.active) continue;
        const float dx = x - br.x, dy = y - br.y;
        const float reach = br.r + 14.0f;
        if (dx * dx + dy * dy <= reach * reach) {
            br.active = false;
            ++bubblesPopped;
            spawnPopBurst(br.x, br.y, 1);
            emitSoundAt(SoundEvent::MusicNote2, br.x);
            return true;
        }
    }
    return false;
}

__attribute__((noinline)) float Scene::surfacePlaneDepth() const {
    const float posPitch = pitchSlosh > 0.0f ? pitchSlosh : 0.0f;
    return clampf(2.6f + posPitch * 0.82f, 1.4f, 29.0f);
}

float Scene::surfaceOpenAmount() const {
    return clampf((surfacePlaneDepth() - 2.6f) / 24.0f, 0.0f, 1.0f);
}

__attribute__((noinline)) float Scene::waterSurfaceYAtDepth(float x, float depthZ) const {
    const float absSlosh = fabsf(slosh);
    const float baseY = clampf(11.0f + pitchSlosh + absSlosh * 0.24f, 4.0f, 56.0f);
    const float slope = (1.0f - 2.0f * clampf(x, 0.0f, float(W - 1)) / float(W - 1)) * slosh;
    const float syFront = clampf(baseY + slope, 2.0f, 108.0f);
    const float syBack = clampf(baseY - surfacePlaneDepth() + slope * 0.85f, 1.0f, syFront - 1.0f);
    return syBack + clampf(depthZ, 0.0f, 1.0f) * (syFront - syBack);
}

float Scene::surfacePerspectiveX(float x, float depthZ) const {
    const float z = clampf(depthZ, 0.0f, 1.0f);
    const float shrinkX = 1.0f - surfaceOpenAmount() * (1.0f - z) * 0.12f;
    return 160.0f + (x - 160.0f) * shrinkX;
}

float Scene::surfacePerspectiveScale(float depthZ) const {
    const float z = clampf(depthZ, 0.0f, 1.0f);
    const float open = surfaceOpenAmount();
    if (open > 0.005f) return 1.0f - open * (1.0f - z) * 0.26f;
    if (pitchSlosh < -1.5f) {
        return 1.0f + clampf((-pitchSlosh - 1.5f) / 16.5f, 0.0f, 1.0f) * z * 0.06f;
    }
    return 1.0f;
}

bool Scene::paperBoatAtTouch(float x, float y) const {
    if (!boat.active || !inside(x, y)) return false;
    const float bx = surfacePerspectiveX(boat.x, floaterZ);
    if (fabsf(x - bx) > 24.0f) return false;
    const float surfY = waterSurfaceYAtDepth(boat.x, floaterZ);
    const float yMin = std::max(0.0f, std::min(22.0f, surfY - 18.0f));
    const float yMax = std::min(float(H - 1), std::max(42.0f, surfY + 26.0f));
    return y >= yMin && y <= yMax;
}

bool Scene::tapPaperBoat(float x, float y) {
    if (!paperBoatAtTouch(x, y)) return false;
    const float bx = surfacePerspectiveX(boat.x, floaterZ);
    const float surfY = waterSurfaceYAtDepth(boat.x, floaterZ);
    boat.rock = 1.0f;
    boat.vx = clampf(boat.vx + (x < bx ? 16.0f : -16.0f), -26.0f, 26.0f);
    floaterZv = clampf(floaterZv - 0.35f, -1.2f, 1.2f);
    boat.duration = std::max(boat.duration, boat.elapsed + 18.0f);
    rippleX = bx;
    rippleY = clampf(surfY + 4.0f, 12.0f, 108.0f);
    rippleTime = 0.52f;
    spawnTrailDot(bx - 8.0f, clampf(surfY + 6.0f, 14.0f, 110.0f), -12.0f, 12.0f, 2);
    spawnTrailDot(bx + 8.0f, clampf(surfY + 6.0f, 14.0f, 110.0f), 12.0f, 10.0f, 2);
    spawnPopBurst(bx, clampf(surfY + 2.0f, 10.0f, 106.0f), 1);
    emitSoundAt(SoundEvent::BubblePop, bx);
    // Nearby swimming fish swim up happily to boop the paper boat hull!
    for (int i = 0; i < activeFishCount; ++i) {
        auto &f = fish[i];
        if (f.activity != FishActivity::Swim) continue;
        if (fabsf(f.x - boat.x) < 110.0f) {
            f.reactionUntil = std::max(f.reactionUntil, time + 1.8f);
            setFishMood(f, FishMood::Note, 1.8f);
        }
    }
    completeDailyGoal(DailyPlay);
    return true;
}

void Scene::cycleBigClockStyle(int8_t delta) {
    const int next = (int(static_cast<uint8_t>(clockStyle)) + (delta < 0 ? 3 : 1)) % 4;
    clockStyle = static_cast<BigClockStyle>(next);
    emitSound(SoundEvent::TapWater);
}

void Scene::triggerClockFlipAnim(int fromMinutes) {
    flipFromMin = (fromMinutes >= 0 && fromMinutes < 1440)
        ? fromMinutes
        : (clockMin > 0 ? (clockMin - 1) : 1439);
    flipAnimAge = 0.0f;
}

void Scene::triggerDistantThunder() {
    stormFlashAge = 0.0f;
    stormThunderAt = time + 0.62f;
}

void Scene::onUsbPowerChanged(bool nowUsb, uint16_t estBatteryMinutes) {
    usbBannerPlugged = nowUsb;
    usbBannerEstMin = estBatteryMinutes;
    usbBannerUntil = time + (nowUsb ? 3.8f : 4.4f);
    if (nowUsb) {
        emitSound(SoundEvent::MusicNote3);
        spawnShockWave(160.0f, 196.0f, 72.0f, 0.85f, 2);
        for (int k = 0; k < 4; ++k) {
            spawnBigBubble(58.0f + float(k) * 68.0f, 212.0f - float(k % 2) * 14.0f, 5.4f, uint8_t(k % 3));
        }
        for (int k = 0; k < 10; ++k) {
            spawnTrailDot(34.0f + float(k) * 28.0f, 224.0f, 0.0f, -26.0f - float(k % 3) * 8.0f, (k & 1) ? 3 : 2);
        }
    } else {
        emitSound(SoundEvent::TapWater);
    }
}

bool Scene::bestFriendsPair(int &idxA, int &idxB) const {
    idxA = idxB = -1;
    uint8_t bestA = 44, bestB = 44;
    for (int i = 0; i < activeFishCount; ++i) {
        const uint8_t sp = fish[i].species;
        const uint8_t aff = sp < TotalSpeciesCount ? affection[sp] : 0;
        if (aff > bestA) {
            bestB = bestA; idxB = idxA;
            bestA = aff; idxA = i;
        } else if (aff > bestB) {
            bestB = aff; idxB = i;
        }
    }
    return idxA >= 0 && idxB >= 0;
}

bool Scene::isMiddaySunbatheHour() const {
    return !quiet && daylight > 0.65f && (clockMin < 0 || (clockMin >= 690 && clockMin <= 870));
}

// v8.0 Zero-UI Hidden Micro-Game: Underwater Hide-and-Seek (long-press stone cave ~0.55s!)
bool Scene::startHideSeekGame() {
    if (hideSeek.active || activeFishCount == 0) return false;
    stopLaserToy();
    stopBreathingGuide();
    hideSeek = {};
    // Collect up to 4 active fish to scatter into 4 iconic hiding spots:
    // Spot 0: Stone Cave, Spot 1: Left Seagrass, Spot 2: Right Seagrass, Spot 3: Coral Anemone!
    int8_t pool[N]{};
    uint8_t poolCnt = 0;
    for (int i = 0; i < activeFishCount && poolCnt < 4; ++i) {
        if (fish[i].activity == FishActivity::Swim) pool[poolCnt++] = int8_t(i);
    }
    if (poolCnt < 2) {
        for (int i = 0; i < activeFishCount && poolCnt < 4; ++i) {
            bool dup = false;
            for (uint8_t k = 0; k < poolCnt; ++k) if (pool[k] == i) dup = true;
            if (!dup) pool[poolCnt++] = int8_t(i);
        }
    }
    if (poolCnt == 0) return false;
    hideSeek.active = true;
    hideSeek.totalCount = poolCnt;
    hideSeek.foundCount = 0;
    hideSeek.endAt = time + 18.0f;
    hideSeek.bannerKind = 0;
    hideSeek.bannerUntil = time + 3.2f;
    hideSeek.nextClueBubble = time + 0.6f;
    const float spotX[4] = {float(caveX), float(grassX[0]), float(grassX[1]), anemoneX};
    const float spotY[4] = {206.0f, float(grassY[0]) + 4.0f, float(grassY[1]) + 22.0f, anemoneY - 8.0f};
    for (uint8_t s = 0; s < poolCnt; ++s) {
        hideSeek.fishIdx[s] = pool[s];
        hideSeek.spotFound[s] = false;
        auto &f = fish[pool[s]];
        f.activity = (s == 1 || s == 2) ? FishActivity::HiddenGrass : FishActivity::Hidden;
        f.hiding = true;
        f.grassPatch = (s == 1) ? 0 : (s == 2) ? 1 : -2;
        f.grassSlot = 0;
        f.wakeTime = time + 24.0f;
        f.x = spotX[s];
        f.y = spotY[s];
        f.quirk = FishQuirk::None;
        spawnTrailDot(spotX[s], spotY[s] - 10.0f, (s & 1) ? -8.0f : 8.0f, -18.0f, 2);
        spawnTrailDot(spotX[s] + 4.0f, spotY[s] - 14.0f, 0.0f, -22.0f, 1);
    }
    emitSound(SoundEvent::ChimeBell);
    rippleX = float(caveX);
    rippleY = 200.0f;
    rippleTime = 0.55f;
    return true;
}

bool Scene::tapHideSeekSpot(float x, float y) {
    if (!hideSeek.active || !inside(x, y)) return false;
    const float spotX[4] = {float(caveX), float(grassX[0]), float(grassX[1]), anemoneX};
    const float spotY[4] = {200.0f, float(grassY[0]) + 4.0f, float(grassY[1]) + 22.0f, anemoneY - 10.0f};
    const int ix = int(x + 0.5f), iy = int(y + 0.5f);
    int bestS = -1;
    float bestD2 = 1e9f;
    for (uint8_t s = 0; s < hideSeek.totalCount; ++s) {
        if (hideSeek.spotFound[s]) continue;
        const float dx = x - spotX[s], dy = y - spotY[s];
        const float d2 = dx * dx + dy * dy;
        const bool hitProp = (s == 0 && caveAtTouch(ix, iy)) ||
                             (s == 1 && grassAtTouch(ix, iy) == 0) ||
                             (s == 2 && grassAtTouch(ix, iy) == 1) ||
                             (s == 3 && anemoneAtTouch(ix, iy));
        if ((d2 <= 36.0f * 36.0f || hitProp) && d2 < bestD2) {
            bestD2 = d2;
            bestS = int(s);
        }
    }
    if (bestS >= 0) {
        const uint8_t s = uint8_t(bestS);
        hideSeek.spotFound[s] = true;
        ++hideSeek.foundCount;
        const int idx = hideSeek.fishIdx[s];
        if (idx >= 0 && idx < activeFishCount) {
            auto &f = fish[idx];
            f.activity = FishActivity::Swim;
            f.hiding = false;
            f.grassPatch = -1;
            f.x = clampf(spotX[s], 28.0f, float(W - 28));
            f.y = clampf(spotY[s] - 18.0f, 48.0f, 178.0f);
            f.vx = (s & 1) ? 32.0f : -32.0f;
            f.vy = -24.0f;
            f.quirk = FishQuirk::LoopRoll;
            f.quirkUntil = time + 1.15f;
            f.rollAngle = 0.0f;
            f.quirkMidFired = false;
            f.reactionUntil = time + 2.2f;
            f.nextRest = time + 25.0f;
            setFishMood(f, FishMood::Heart, 2.4f);
            addAffection(f.species, 5);
            spawnHeart(f.x, f.y - 12.0f);
        }
        spawnPopBurst(spotX[s], spotY[s] - 10.0f, s % 3);
        rippleX = spotX[s];
        rippleY = spotY[s] - 8.0f;
        rippleTime = 0.45f;
        if (hideSeek.foundCount >= hideSeek.totalCount) {
            hideSeek.active = false;
            hideSeek.bannerKind = 2;
            hideSeek.bannerUntil = time + 4.4f;
            emitSound(SoundEvent::ChimeConcert);
            triggerDailyFireworks();
            dropFairyTreat(160.0f, 44.0f);
            completeDailyGoal(DailyPlay);
        } else {
            hideSeek.bannerKind = 1;
            hideSeek.bannerUntil = time + 1.9f;
            emitSound(SoundEvent::FishHappy);
        }
        return true;
    }
    return false;
}

// v9.0 Horizontal Ocean Current Wave, Hourly Fish Parade & Daily First-Meal Fortune Slip!
void Scene::triggerCurrentWave(int8_t dir, float y) {
    currentWaveDir = dir >= 0 ? 1 : -1;
    currentWaveY = clampf(y, 52.0f, 178.0f);
    currentWaveTimer = 2.8f;
    currentWaveBannerUntil = time + 2.4f;
    sloshVelocity = clampf(sloshVelocity + float(currentWaveDir) * 32.0f, -55.0f, 55.0f);
    emitSound(SoundEvent::Shake);
    completeDailyGoal(DailyPlay);
    for (int k = 0; k < 5; ++k) {
        const float sx = currentWaveDir > 0 ? (26.0f + float(k) * 34.0f) : (float(W - 26) - float(k) * 34.0f);
        const float sy = clampf(currentWaveY + float((k % 3) - 1) * 18.0f, 44.0f, 186.0f);
        spawnTrailDot(sx, sy, float(currentWaveDir) * 36.0f, -8.0f, (k & 1) ? 3 : 2);
    }
    for (int i = 0; i < activeFishCount; ++i) {
        auto &f = fish[i];
        if (f.activity != FishActivity::Swim) continue;
        f.vx = clampf(f.vx + float(currentWaveDir) * 34.0f, -72.0f, 72.0f);
        f.reactionUntil = std::max(f.reactionUntil, time + 1.5f);
        setFishMood(f, FishMood::Note, 1.8f);
    }
}

bool Scene::triggerVerticalWave(int8_t dirY, float atX) {
    const float cx = clampf(atX, 34.0f, float(W - 34));
    const bool upward = dirY < 0;
    completeDailyGoal(DailyPlay);
    rippleX = cx;
    rippleY = upward ? 128.0f : 72.0f;
    rippleTime = 0.52f;
    // Gently disturb water surface slosh & spawn vertical bubble stream!
    sloshVelocity = clampf(sloshVelocity + (upward ? -18.0f : 18.0f), -55.0f, 55.0f);
    for (int k = 0; k < 6; ++k) {
        const float bx = clampf(cx + float((k % 3) - 1) * 12.0f + float((k & 1) ? 4 : -4), 20.0f, float(W - 20));
        const float by = upward ? (184.0f - float(k) * 20.0f) : (56.0f + float(k) * 18.0f);
        spawnTrailDot(bx, by, float((k % 3) - 1) * 5.0f, upward ? (-24.0f - float(k) * 2.5f) : (-10.0f - float(k) * 1.5f), (k & 1) ? 3 : 2);
    }
    if (upward) spawnBigBubble(cx, 152.0f, 5.2f, 1);
    int moved = 0;
    for (int pass = 0; pass < 2 && moved < 3; ++pass) {
        for (int i = 0; i < activeFishCount && moved < 3; ++i) {
            auto &f = fish[i];
            if (f.activity != FishActivity::Swim) continue;
            if (pass == 0 && fabsf(f.x - cx) > 96.0f) continue;
            if (f.quirk == FishQuirk::SpiralClimb || f.quirk == FishQuirk::SpyHop || f.quirk == FishQuirk::DolphinArc) continue;
            if (upward) {
                const FishQuirk q = (moved & 1) == 0 ? FishQuirk::SpiralClimb : FishQuirk::SpyHop;
                if (triggerFishTrick(q, i)) {
                    f.reactionUntil = std::max(f.reactionUntil, time + 1.8f);
                    ++moved;
                }
            } else {
                if (triggerFishTrick(FishQuirk::DolphinArc, i)) {
                    f.trickVariant = 1; // playful downward swoop wave!
                    f.reactionUntil = std::max(f.reactionUntil, time + 1.8f);
                    ++moved;
                }
            }
        }
    }
    emitSoundAt(upward ? SoundEvent::BubblePop : SoundEvent::Shake, cx);
    return moved > 0;
}

bool Scene::triggerHourlyParade(int hour) {
    if (activeFishCount == 0 || hideSeek.active) return false;
    (void)hour;
    paradeTimer = 7.2f;
    paradeBannerUntil = time + 3.8f;
    paradeNextBubble = time + 0.1f;
    emitSound(SoundEvent::ChimeBell);
    uint8_t rank = 0;
    for (int i = 0; i < activeFishCount; ++i) {
        auto &f = fish[i];
        if (f.activity != FishActivity::Swim) continue;
        f.quirk = FishQuirk::ParadeSwim;
        f.quirkUntil = time + 7.2f;
        f.buddyIndex = int8_t(rank++);
        f.reactionUntil = std::max(f.reactionUntil, time + 2.0f);
        setFishMood(f, FishMood::Note, 2.4f);
        spawnTrailDot(f.x, f.y - 10.0f, 0.0f, -15.0f, 3);
        if ((i % 2) == 0) spawnBigBubble(f.x, f.y - 12.0f, 5.6f, uint8_t(i % 3));
    }
    return rank > 0;
}

void Scene::maybeTriggerDailyFortune(float x, float y) {
    if (!calDate.valid()) return;
    const uint32_t code = calDate.code();
    if ((dailyGoals & DailyFeed) != 0 || fortuneDateCode == code) return;
    fortuneDateCode = code;
    fortuneIdx = static_cast<uint8_t>((calDate.year * 7u + calDate.month * 31u + calDate.day * 13u) % 8u);
    fortuneBannerUntil = time + 4.8f;
    emitSound(SoundEvent::LuckyPearl);
    spawnBigBubble(clampf(x, 36.0f, float(W - 36)), clampf(y + 6.0f, 44.0f, 165.0f), 6.2f, 2);
    spawnHeart(clampf(x, 36.0f, float(W - 36)), clampf(y - 6.0f, 36.0f, 150.0f));
}

uint8_t Scene::speciesMoodCode(unsigned sp) const {
    if (sp >= TotalSpeciesCount) return 0;
    int bA = -1, bB = -1;
    const bool hasBesties = bestFriendsPair(bA, bB);
    for (int i = 0; i < activeFishCount; ++i) {
        const auto &f = fish[i];
        if (f.species != sp) continue;
        if (f.activity == FishActivity::Hidden || f.activity == FishActivity::HiddenGrass ||
            f.activity == FishActivity::PeekGrass) return 5; // Hiding in grass/cave!
        if (time < f.glassPeekUntil || time < f.petBlissUntil) return 6; // Peeking at you / being petted!
        if (f.quirk == FishQuirk::BubbleElevator || f.quirk == FishQuirk::ParadeSwim) return 7; // Parade / Bubble ride!
        if (f.napPose > 0.35f) return 2; // Sleepy nap!
        if (f.quirk == FishQuirk::Sunbathe) return 4; // Sunbathing!
        if (f.quirk == FishQuirk::BestieSwim || (hasBesties && (i == bA || i == bB))) return 3; // Best friends!
        if (f.hunger >= 0.72f) return 1; // Hungry (matches Guide Row 4 '饿啦')
        if (f.hunger > 0.30f) return 8;  // Slightly peckish / relaxed cruising (matches Guide Row 4 '微饿', never contradicts!)
        return 0; // Happy & full (matches Guide Row 4 '饱饱')
    }
    return 0;
}

void Scene::startleDeepSchool(float fromX) {
    if (school.turnCd > 0.0f) return;
    school.dir = (school.cx >= fromX) ? 1 : -1;
    school.boost = 1.0f;
    school.turnCd = 0.85f;
}

void Scene::spawnSandPuff(float x, float y, float vx, float vy) {
    SandPuff *slot = nullptr;
    for (auto &sp : sandPuffs) {
        if (!sp.active) { slot = &sp; break; }
    }
    if (!slot) {
        slot = &sandPuffs[0];
        for (auto &sp : sandPuffs) if (sp.age > slot->age) slot = &sp;
    }
    v13Rng = v13Rng * 1664525u + 1013904223u;
    const float rr = 2.6f + float((v13Rng >> 16) % 3u) * 0.7f;
    *slot = {true, clampf(x, 12.0f, float(W - 12)), clampf(y, 206.0f, 236.0f), vx, vy, rr, 0.0f};
}

void Scene::spawnSandBurst(float x, float y, int count, float spreadVx) {
    const int n = std::max(1, std::min(6, count));
    for (int k = 0; k < n; ++k) {
        const float frac = (n == 1) ? 0.0f : (float(k) / float(n - 1) * 2.0f - 1.0f);
        v13Rng = v13Rng * 1664525u + 1013904223u;
        const float jitX = (float((v13Rng >> 16) % 11u) - 5.0f) * 0.7f;
        const float vy = -11.5f - float((v13Rng >> 20) % 7u);
        spawnSandPuff(x + frac * 11.0f + jitX, y, frac * spreadVx + jitX * 0.6f, vy);
    }
}

unsigned Scene::activeSandPuffs() const {
    unsigned n = 0;
    for (const auto &sp : sandPuffs) if (sp.active) ++n;
    return n;
}

bool Scene::tapHermit(float x, float y) {
    if (!propEnabled(PropHermit) || !inside(x, y)) return false;
    if (fabsf(x - hermit.x) > 18.0f || y < hermit.y - 20.0f || y > hermit.y + 8.0f) return false;
    hermitSleeping = false;
    hermitWakeUntil = time + 12.0f;
    hermit.hideUntil = time + 3.6f;
    hermit.inspectUntil = -1.0f;
    emitSoundAt(SoundEvent::CrabShy, hermit.x);
    rippleX = hermit.x;
    rippleY = hermit.y - 8.0f;
    rippleTime = 0.38f;
    spawnTrailDot(hermit.x - 4.0f, hermit.y - 10.0f, -6.0f, -14.0f, 2);
    spawnTrailDot(hermit.x + 4.0f, hermit.y - 10.0f, 6.0f, -16.0f, 2);
    completeDailyGoal(DailyPlay);
    return true;
}

bool Scene::spawnSpareHermitShell(float atX) {
    hermit.spareActive = true;
    hermit.spareStyle = uint8_t((hermit.shellStyle + 1 + (random() & 1)) % 3);
    if (atX >= 54.0f && atX <= 122.0f) {
        hermit.spareX = atX;
    } else {
        float cand = (hermit.x < 88.0f) ? (104.0f + float(random() % 18)) : (56.0f + float(random() % 20));
        hermit.spareX = clampf(cand, 54.0f, 122.0f);
    }
    hermit.spareY = 231.0f;
    hermit.nextSpareIn = 48.0f + float(random() % 32);
    return true;
}

bool Scene::spawnShootingStar() {
    star.active = true;
    star.wished = false;
    star.age = 0.0f;
    star.duration = 2.6f;
    const bool goRight = (random() & 1) == 0;
    star.startX = goRight ? (34.0f + float(random() % 56)) : (230.0f + float(random() % 54));
    star.startY = 14.0f + float(random() % 14);
    star.vx = goRight ? 76.0f : -76.0f;
    star.vy = 14.5f;
    star.nextIn = 34.0f + float(random() % 28);
    return true;
}

bool Scene::wishOnShootingStar(float x, float y) {
    if (!shootingStarActive() || !inside(x, y)) return false;
    star.wished = true;
    star.active = false;
    starWishBannerUntil = time + 4.2f;
    emitSoundAt(SoundEvent::MermaidChime, x);
    spawnShockWave(x, clampf(y, 44.0f, 180.0f), 64.0f, 0.95f, 1);
    spawnPopBurst(x, clampf(y, 44.0f, 180.0f), 2);
    dropFairyTreat(clampf(x, 36.0f, float(W - 36)), clampf(y, 44.0f, 128.0f));
    for (int i = 0; i < activeFishCount; ++i) {
        addAffection(fish[i].species, 5);
        if (fish[i].activity == FishActivity::Swim) {
            setFishMood(fish[i], FishMood::Heart, 2.2f);
            if (i % 2 == 0) spawnHeart(fish[i].x, fish[i].y - 12.0f);
        }
    }
    ++starWishes;
    badgesDirty = true;
    checkMilestoneBadges();
    completeDailyGoal(DailyPlay);
    return true;
}

uint8_t Scene::currentSeason() const {
    if (!calDate.valid()) return 255;
    const uint8_t m = calDate.month;
    if (m >= 3 && m <= 5) return 0; // Spring
    if (m >= 6 && m <= 8) return 1; // Summer
    if (m >= 9 && m <= 11) return 2; // Autumn
    return 3; // Winter (12, 1, 2)
}

bool Scene::hasAny3StarSpecies() const {
    for (unsigned sp = 0; sp < TotalSpeciesCount; ++sp) {
        if (affectionStars(sp) >= 3) return true;
    }
    return false;
}

void Scene::setSpeciesHat(unsigned sp, uint8_t style) {
    if (sp >= TotalSpeciesCount) return;
    const uint8_t next = style < HatStyleCount ? style : 0;
    if (speciesHats[sp] != next) {
        speciesHats[sp] = next;
        hatsDirty = true;
    }
}

uint8_t Scene::cycleSpeciesHat(unsigned sp) {
    if (sp >= TotalSpeciesCount) return 0;
    // v40.0 Guard 3-star hat wardrobe so invisible hat pill on <3-star species never mutates state!
    if (affectionStars(sp) < 3) return speciesHats[sp];
    const uint8_t next = uint8_t((speciesHats[sp] + 1) % HatStyleCount);
    speciesHats[sp] = next;
    hatsDirty = true;
    emitSound(SoundEvent::MusicNote4);
    return next;
}

void Scene::setCrabHat(uint8_t style) {
    const uint8_t next = style < HatStyleCount ? style : 0;
    if (crabHatStyle != next) {
        crabHatStyle = next;
        hatsDirty = true;
    }
}

void Scene::cheerCrab() {
    crabSleeping = false;
    crabWakeUntil = time + 12.0f;
    crabShyUntil = 0.0f;
    crabWaveUntil = time + 2.0f;
    crabHop = 0.90f;
    spawnPopBurst(crabX, crabY - 20.0f, 0);
    spawnHeart(crabX, crabY - 24.0f);
    emitSoundAt(SoundEvent::MusicNote4, crabX);
}

uint8_t Scene::cycleCrabHat() {
    // Crabs & Hermit Crabs no longer wear hats; keep legacy hook as a cute happy claw-wave without mutating NVS.
    cheerCrab();
    return crabHatStyle;
}

void Scene::restoreCrabHat(uint8_t style) {
    crabHatStyle = style < HatStyleCount ? style : 0;
}

void Scene::restoreSpeciesHats(const uint8_t *hats, unsigned count) {
    if (!hats) return;
    const unsigned n = std::min<unsigned>(count, TotalSpeciesCount);
    for (unsigned i = 0; i < n; ++i) {
        speciesHats[i] = hats[i] < HatStyleCount ? hats[i] : 0;
    }
    hatsDirty = false;
}

void Scene::startLaserToy(float x, float y) {
    stopBreathingGuide();
    laserX = clampf(x, 28.0f, float(W - 28));
    laserY = clampf(y, 44.0f, 192.0f);
    laserVx = (random() & 1) ? 94.0f : -94.0f;
    laserVy = (random() & 1) ? 62.0f : -62.0f;
    laserUntil = time + 15.0f;
    laserZigIn = 0.85f;
    laserBumpCd = 0.0f;
    for (int i = 0; i < 4; ++i) { laserTrailX[i] = laserX; laserTrailY[i] = laserY; }
    emitSoundAt(SoundEvent::GlassTap, laserX);
    completeDailyGoal(DailyPlay);
}

void Scene::moveLaserToy(float x, float y) {
    if (!laserActive()) return;
    laserX = clampf(x, 26.0f, float(W - 26));
    laserY = clampf(y, 42.0f, 194.0f);
    laserUntil = std::max(laserUntil, time + 5.0f);
    laserZigIn = 0.65f;
}

void Scene::startBreathingGuide(float durationSec) {
    stopLaserToy();
    breathStart = time;
    breathUntil = time + std::max(19.0f, durationSec);
    lastBreathPhase = 255;
    emitSound(SoundEvent::MusicNote1);
}

uint8_t Scene::breathingPhase() const {
    if (!breathingActive()) return 0;
    const float cyc = fmodf(std::max(0.0f, time - breathStart), 19.0f);
    if (cyc < 4.0f) return 0;      // 4s Inhale
    if (cyc < 11.0f) return 1;     // 7s Hold
    return 2;                      // 8s Exhale
}

float Scene::breathingPhaseProgress() const {
    if (!breathingActive()) return 0.0f;
    const float cyc = fmodf(std::max(0.0f, time - breathStart), 19.0f);
    if (cyc < 4.0f) return clampf(cyc / 4.0f, 0.0f, 1.0f);
    if (cyc < 11.0f) return clampf((cyc - 4.0f) / 7.0f, 0.0f, 1.0f);
    return clampf((cyc - 11.0f) / 8.0f, 0.0f, 1.0f);
}

float Scene::breathingPhaseRemaining() const {
    if (!breathingActive()) return 0.0f;
    const float cyc = fmodf(std::max(0.0f, time - breathStart), 19.0f);
    if (cyc < 4.0f) return 4.0f - cyc;
    if (cyc < 11.0f) return 11.0f - cyc;
    return 19.0f - cyc;
}

bool Scene::setCustomBottleNote(unsigned slot, uint8_t w, uint8_t h, const uint8_t *bits, const char *ascii) {
    if (slot >= MaxBottleNotes) return false;
    auto &n = bottleNotes[slot];
    n = CustomBottleNote{};
    const bool hasBits = bits != nullptr && w > 0 && w <= BottleNoteW && h > 0 && h <= BottleNoteH;
    const bool hasAscii = ascii != nullptr && ascii[0] != '\0';
    if (!hasBits && !hasAscii) return false;
    n.active = true;
    if (hasBits) {
        n.width = w;
        n.height = h;
        const size_t stride = (size_t(w) + 7u) / 8u;
        const size_t bytes = std::min<size_t>(stride * size_t(h), BottleNoteBytes);
        std::memcpy(n.bits, bits, bytes);
    }
    if (hasAscii) {
        std::strncpy(n.asciiFallback, ascii, sizeof(n.asciiFallback) - 1);
        n.asciiFallback[sizeof(n.asciiFallback) - 1] = '\0';
    }
    bottleNotesDirty = true;
    return true;
}

bool Scene::appendCustomBottleNote(uint8_t w, uint8_t h, const uint8_t *bits, const char *ascii) {
    unsigned target = nextBottleNoteSlot % MaxBottleNotes;
    for (unsigned i = 0; i < MaxBottleNotes; ++i) {
        if (!bottleNotes[i].active) { target = i; break; }
    }
    if (!setCustomBottleNote(target, w, h, bits, ascii)) return false;
    nextBottleNoteSlot = uint8_t((target + 1) % MaxBottleNotes);
    return true;
}

void Scene::clearCustomBottleNotes() {
    for (auto &n : bottleNotes) n = CustomBottleNote{};
    nextBottleNoteSlot = 0;
    bottleNoteReadCursor = 0;
    activeBottleNoteIdx = -1;
    bottleNoteCardUntil = -1.0f;
    bottleNotesDirty = true;
}

unsigned Scene::customBottleNoteCount() const {
    unsigned count = 0;
    for (const auto &n : bottleNotes) if (n.active) ++count;
    return count;
}

void Scene::showBottleNoteCard(int slot, float durationSec) {
    if (slot < 0 || slot >= MaxBottleNotes || !bottleNotes[slot].active) return;
    activeBottleNoteIdx = int8_t(slot);
    bottleNoteCardUntil = time + std::max(1.0f, durationSec);
}

bool Scene::setFishNickname(uint8_t species, uint8_t w, uint8_t h, const uint8_t *bits, const char *ascii) {
    if (species >= TotalSpeciesCount) return false;
    const bool hasBits = bits != nullptr && w > 0 && w <= FishNameW && h > 0 && h <= FishNameH;
    const bool hasAscii = ascii != nullptr && ascii[0] != '\0';
    if (!hasBits && !hasAscii) return false;
    int target = -1;
    for (int i = 0; i < MaxCustomFishNames; ++i) {
        if (fishNames[i].active && fishNames[i].species == species) { target = i; break; }
    }
    if (target < 0) {
        for (int i = 0; i < MaxCustomFishNames; ++i) {
            if (!fishNames[i].active) { target = i; break; }
        }
    }
    if (target < 0) {
        target = int(nextFishNameSlot % MaxCustomFishNames);
        nextFishNameSlot = uint8_t((target + 1) % MaxCustomFishNames);
    }
    auto &n = fishNames[target];
    n = CustomFishName{};
    n.active = true;
    n.species = species;
    if (hasBits) {
        n.width = w;
        n.height = h;
        const size_t stride = (size_t(w) + 7u) / 8u;
        const size_t bytes = std::min<size_t>(stride * size_t(h), FishNameBytes);
        std::memcpy(n.bits, bits, bytes);
    }
    if (hasAscii) {
        std::strncpy(n.asciiFallback, ascii, sizeof(n.asciiFallback) - 1);
        n.asciiFallback[sizeof(n.asciiFallback) - 1] = '\0';
    }
    nicknamesDirty = true;
    return true;
}

void Scene::clearFishNicknames() {
    for (auto &n : fishNames) n = CustomFishName{};
    nextFishNameSlot = 0;
    namePopupFishIdx = -1;
    namePopupUntil = -1.0f;
    nicknamesDirty = true;
}

unsigned Scene::customFishNameCount() const {
    unsigned count = 0;
    for (const auto &n : fishNames) if (n.active) ++count;
    return count;
}

const Scene::CustomFishName *Scene::fishNicknameForSpecies(unsigned species) const {
    if (species >= TotalSpeciesCount) return nullptr;
    for (const auto &n : fishNames) {
        if (n.active && n.species == species) return &n;
    }
    return nullptr;
}

void Scene::restoreMilestoneBadges(uint8_t mask, uint16_t wishes) {
    milestoneBadges = mask & ((1u << MilestoneBadgeCount) - 1u);
    starWishes = wishes;
    badgesDirty = false;
}

void Scene::checkMilestoneBadges() {
    uint8_t earned = 0;
    if (companionDays >= 7) earned |= (1u << 0);        // 七日陪伴
    if (meals >= 100) earned |= (1u << 1);              // 百次投喂
    unsigned threeStarCount = 0;
    for (unsigned sp = 0; sp < TotalSpeciesCount; ++sp) {
        if (affectionStars(sp) >= 3) ++threeStarCount;
    }
    if (threeStarCount >= 3) earned |= (1u << 2);       // 满星家族
    unsigned seenWonders = 0;
    for (int i = 0; i < WonderKindCount; ++i) {
        if (wonderCounts[i] > 0) ++seenWonders;
    }
    if (seenWonders >= 6) earned |= (1u << 3);          // 奇遇收集家
    if (focusSessions >= 5) earned |= (1u << 4);        // 专注达人
    if (starWishes >= 1 || bottlesOpened >= 3) earned |= (1u << 5); // 星愿捕手
    const uint8_t newlyUnlocked = earned & uint8_t(~milestoneBadges);
    if (newlyUnlocked != 0) {
        milestoneBadges |= newlyUnlocked;
        badgesDirty = true;
        badgeBannerUntil = time + 4.8f;
        emitSound(SoundEvent::BubbleComboMax);
        for (int k = 0; k < 5; ++k) {
            spawnBigBubble(48.0f + k * 56.0f, 186.0f - (k % 2) * 16.0f, 6.2f, uint8_t(k % 3));
        }
    }
}

bool Scene::interact(float x, float y) {
    if (!inside(x, y)) return false;
    if (pureViewMode == PureViewMode::Nightlight) {
        boostNightlight(30.0f);
        // Tap the center glowing pearl orb (radius 38px) to cycle 3 gentle bedside color tones!
        const float pdx = x - float(W / 2);
        const float pdy = y - 114.0f;
        if (pdx * pdx + pdy * pdy <= 38.0f * 38.0f) {
            cycleNightlightColorTone();
        }
        return true; // Never trigger hidden seabed props or feed pellets while in Nightlight!
    }
    idleAttentionTimer = 0.0f;
    begAttentionIdx = -1;
    if (tapHydratePrompt(x, y)) return true;
    if (hideSeek.active && tapHideSeekSpot(x, y)) return true;
    if (breathingActive()) {
        stopBreathingGuide();
        return true;
    }
    if (laserActive()) {
        moveLaserToy(x, y);
        return true;
    }
    if (shootingStarActive() && wishOnShootingStar(x, y)) return true;
    if (tapLanternfish(x, y)) return true;
    if (tapBubbleCat(x, y)) return true;
    if (tapMermaid(x, y)) return true;
    if (tapBottle(x, y)) return true;
    if (tapSubmarine(x, y)) return true;
    if (tapHatchling(x, y)) return true;
    if (tapEggs(x, y)) return true;
    if (tapPlantBloom(x, y)) return true;
    if (tapLotus(x, y)) return true;
    if (brushSandTreasure(x, y)) return true;
    if (tapVisitor(x, y)) return true;
    if (tapDropInGuest(x, y)) return true;
    if (tapGlassDewdrop(x, y)) return true;
    if (popBubbleRing(x, y)) return true;
    if (popBubble(x, y)) return true;
    // v17.0 Foreground Swimming Fish & 3★ Companion Babies win tap priority over background seabed props!
    if (foregroundFishAtTouch(x, y)) {
        if (tapCompanionBaby(x, y)) return true;
        if (interactFish(x, y)) return true;
    }
    if (tapChest(x, y)) return true;
    if (tapPaperBoat(x, y)) return true;
    if (tapIceFloe(x, y)) return true;
    if (tapSurfaceLeaf(x, y)) return true;
    if (tapSnail(x, y)) return true;
    if (tapRollingPearl(x, y)) return true;
    if (tapHermit(x, y)) return true;
    if (tapCrab(x, y)) return true;
    if (tapGardenEels(x, y)) return true;
    if (tapAnemone(x, y)) return true;
    if (tapClam(x, y)) return true;
    if (tapCharm(x, y)) return true;
    if (tapCompanionBaby(x, y)) return true;
    return interactFish(x, y);
}

bool Scene::foregroundFishAtTouch(float x, float y) const {
    if (!inside(x, y)) return false;
    for (int i = 0; i < activeFishCount; ++i) {
        const auto &f = fish[i];
        if (f.activity != FishActivity::Swim) continue;
        const bool isPeek = (time < f.glassPeekUntil);
        if (f.z < ForegroundFishZCutoff - 0.10f && !isPeek) continue;
        const auto &sprite = fish_sprites::sprites[f.species];
        const float dScale = fishDepthScale(f.z) + (isPeek ? 0.07f : 0.0f);
        const float scale = clampf(dScale * speciesBodyScale(f.species), 0.72f, 1.24f)
                          * (isPuffer(f.species) ? 1.0f + 0.78f * f.puff : 1.0f);
        float fPx = 0.0f, fPy = 0.0f;
        fishParallaxOffset(f.z, fPx, fPy);
        const float rx = f.x + fPx;
        const float ry = f.y + fPy;
        const float height = sprite.displayHeight * scale;
        const float yawForeshorten = 0.62f + 0.38f * fabsf(fastCos(f.yaw3D));
        const float width = (sprite.width * height / sprite.height) * yawForeshorten;
        const float dx = (x - rx) / std::max(12.0f, width * 0.52f);
        const float dy = (y - ry) / std::max(10.0f, height * 0.52f);
        if (dx * dx + dy * dy <= 0.96f) return true;
    }
    for (int bi = 0; bi < MaxBabyFish; ++bi) {
        const auto &b = babies[bi];
        if (!b.active) continue;
        const float bz = (b.parentIdx < activeFishCount) ? fish[b.parentIdx].z : 0.65f;
        float bPx = 0.0f, bPy = 0.0f;
        fishParallaxOffset(bz, bPx, bPy);
        const float bx = b.x + bPx;
        const float by = b.y + bPy;
        const float dx = x - bx, dy = y - by;
        if (dx * dx + dy * dy <= 15.0f * 15.0f) return true;
    }
    return false;
}

bool Scene::tapCompanionBaby(float x, float y) {
    if (!inside(x, y)) return false;
    for (int bi = 0; bi < MaxBabyFish; ++bi) {
        auto &b = babies[bi];
        if (!b.active) continue;
        const float bz = (b.parentIdx < activeFishCount) ? fish[b.parentIdx].z : 0.65f;
        float bPx = 0.0f, bPy = 0.0f;
        fishParallaxOffset(bz, bPx, bPy);
        const float bx = b.x + bPx;
        const float by = b.y + bPy;
        const float dx = x - bx, dy = y - by;
        if (dx * dx + dy * dy > 16.0f * 16.0f) continue;
        b.spinUntil = time + 0.95f;
        b.petJoinUntil = time + 2.4f;
        b.wandering = false;
        rippleX = bx;
        rippleY = by;
        rippleTime = 0.42f;
        spawnHeart(bx, by - 10.0f);
        for (int k = 0; k < 3; ++k) {
            spawnTrailDot(bx + float(k - 1) * 4.0f, by - 4.0f, float(k - 1) * 5.0f, -15.0f - float(k) * 2.0f, 1);
        }
        if (b.parentIdx < activeFishCount) {
            auto &pf = fish[b.parentIdx];
            if (pf.activity == FishActivity::Swim) {
                pf.vx = clampf((b.x - pf.x) * 0.6f, -24.0f, 24.0f);
                setFishMood(pf, FishMood::Heart, 1.8f);
            }
            addAffection(pf.species, 3);
        }
        completeDailyGoal(DailyPlay);
        emitSoundAt(SoundEvent::GiggleBubbles, bx);
        return true;
    }
    return false;
}

bool Scene::petFishAt(float x, float y) {
    bool petted = false;
    const bool gentleStroke = (stirVx * stirVx + stirVy * stirVy) < 115.0f * 115.0f;
    for (int i = 0; i < activeFishCount; ++i) {
        auto &f = fish[i];
        if (f.activity != FishActivity::Swim) continue;
        const float dx = x - f.x, dy = y - f.y;
        if (dx * dx + dy * dy > 24.0f * 24.0f) continue;
        if (gentleStroke) {
            // Smooth continuous petting keeps fish leaning warmly into finger with '^ ^' eyes & rosy blush!
            f.petBlissUntil = std::max(f.petBlissUntil, time + 1.35f);
            f.scareUntil = 0.0f;
        }
        if (time < f.petCooldown) continue;
        f.petCooldown = time + 1.05f;
        f.reactionUntil = std::max(f.reactionUntil, time + 2.1f);
        if (gentleStroke) {
            f.vx *= 0.42f;
            f.vy = clampf((y - f.y) * 0.6f - 4.0f, -12.0f, 8.0f);
            setFishMood(f, FishMood::Heart, 1.5f);
            spawnHeart(f.x, f.y - 12.0f);
        } else {
            f.vy -= 14.0f;
        }
        if (affectionStars(f.species) >= 3) f.crownGlintUntil = time + 1.5f;
        ++pets;
        addAffection(f.species, 4);
        spawnTrailDot(f.x - 4, f.y - 10, -8.0f, -18.0f, 3);
        spawnTrailDot(f.x + 5, f.y - 12, 8.0f, -20.0f, 2);
        emitSoundAt(gentleStroke ? SoundEvent::PetPurr : SoundEvent::FishHappy, f.x);
        completeDailyGoal(DailyPlay);
        petted = true;
    }
    return petted;
}

bool Scene::triggerVortex(float cx, float cy, int dir) {
    if (!inside(cx, cy)) return false;
    vortexCx = clampf(cx, 54.0f, float(W - 54));
    vortexCy = clampf(cy, 64.0f, 166.0f);
    vortexDir = dir >= 0 ? 1.0f : -1.0f;
    vortexTimer = 5.2f;
    vortexStrength = std::max(vortexStrength, 0.35f);
    vortexRewarded = false;
    rippleX = vortexCx;
    rippleY = vortexCy;
    rippleTime = 0.50f;
    for (int k = 0; k < 4; ++k) {
        const float ang = float(k) * 1.5708f;
        spawnTrailDot(vortexCx + cosf(ang) * 20.0f, vortexCy + sinf(ang) * 13.0f,
                      -sinf(ang) * 14.0f * vortexDir, cosf(ang) * 9.0f * vortexDir, 2);
    }
    completeDailyGoal(DailyPlay);
    emitSoundAt(SoundEvent::VortexSwirl, vortexCx);
    return true;
}

void Scene::stirWater(float x, float y) {
    if (!inside(x, y)) return;
    if (laserActive()) {
        moveLaserToy(x, y);
        return;
    }
    idleAttentionTimer = 0.0f;
    begAttentionIdx = -1;
    if (!stirring) {
        stirring = true;
        stirX = lastTrailX = stirCenterX = x;
        stirY = lastTrailY = stirCenterY = y;
        swipeStartX = x;
        swipeStartY = y;
        swipeStartAt = time;
        swipeMaxDevX = 0.0f;
        swipeMaxDevY = 0.0f;
        swipeFired = false;
        surfaceSprinkleAccum = 0.0f;
        surfaceSprinkleCount = 0;
        stirVx = stirVy = 0;
        stirAngleAccum = stirPathLen = 0.0f;
        stirHasAngle = false;
        waveLastTurnX = x;
        waveLastDir = 0.0f;
        waveFlips = 0;
        waveWindowStart = time;
        stirEnergy = 0.65f;
        spawnTrailDot(x, y, 0, -10.0f, 3);
    } else {
        const float dx = x - stirX, dy = y - stirY;
        stirVx = clampf(stirVx * 0.55f + dx * 6.5f, -120.0f, 120.0f);
        stirVy = clampf(stirVy * 0.55f + dy * 6.5f, -120.0f, 120.0f);
        stirX = x;
        stirY = y;
        stirEnergy = 1.0f;
        swipeMaxDevX = std::max(swipeMaxDevX, fabsf(x - swipeStartX));
        swipeMaxDevY = std::max(swipeMaxDevY, fabsf(y - swipeStartY));
        // v43.0 Surface Drag-to-Sprinkle Fish Food ("撒一把鱼粮"): gentle drag along the upper water band
        // (right beneath the top HUD bar, y=32..64 when flat or adapting below tilted waterline) scatters up to
        // 4 varied slow-sinking pellets without blasting an ocean current wave!
        const float surfLineY = waterSurfaceYAt(x);
        const float sprMinY = std::max(28.0f, surfLineY + 2.0f);
        const float sprMaxY = std::max(64.0f, surfLineY + 34.0f);
        if (!quiet && !vortexActive() && surfaceSprinkleCount < 4u &&
            y >= sprMinY && y <= sprMaxY && swipeStartY >= sprMinY && swipeStartY <= sprMaxY + 4.0f &&
            fabsf(dx) >= 2.0f && fabsf(dy) <= 18.0f) {
            surfaceSprinkleAccum += fabsf(dx);
            if (surfaceSprinkleAccum >= 22.0f) {
                surfaceSprinkleAccum -= 22.0f;
                const float dropY = clampf(std::max(surfLineY + 4.0f, y), 30.0f, 68.0f);
                const float drift = float(int(surfaceSprinkleCount) - 1) * 2.2f;
                const float sinkSpd = 10.5f + float(surfaceSprinkleCount & 1u) * 2.6f;
                if (addPellet(x, dropY, drift, sinkSpd)) {
                    ++surfaceSprinkleCount;
                    swipeFired = true; // Keep surface food-sprinkle calm (do not also blast an ocean current wave!)
                    splash(x, dropY);
                    completeDailyGoal(DailyFeed);
                    emitSoundAt(SoundEvent::TapWater, x);
                    spawnTrailDot(x, dropY, dx * 0.25f, -10.0f, 2);
                }
            }
        }
        // v26.0 Wave-at-Glass Gesture: 2 brisk left<->right oscillations in mid-water beckons curious fish to the front glass!
        if (y >= 38.0f && y <= 190.0f && fabsf(dx) >= 3.0f && fabsf(dy) < 22.0f) {
            const float curDir = dx > 0.0f ? 1.0f : -1.0f;
            if (time - waveWindowStart > 1.35f) {
                waveFlips = 0;
                waveWindowStart = time;
                waveLastTurnX = x;
                waveLastDir = curDir;
            } else if (waveLastDir == 0.0f) {
                waveLastDir = curDir;
                waveLastTurnX = x;
            } else if (curDir != waveLastDir && fabsf(x - waveLastTurnX) >= 20.0f) {
                ++waveFlips;
                waveLastDir = curDir;
                waveLastTurnX = x;
                if (waveFlips >= 2 && time >= waveGreetUntil) {
                    waveFlips = 0;
                    triggerWaveGreeting(x, y);
                }
            }
        }
        // Detect crisp horizontal swipe (Ocean Current Wave) OR vertical swipe (Updraft Spiral Lift / Dive Surge)!
        if (!swipeFired && !vortexActive() && fabsf(stirAngleAccum) < 1.6f && (time - swipeStartAt) <= 0.60f) {
            const float sdx = x - swipeStartX;
            const float sdy = y - swipeStartY;
            if (fabsf(sdx) >= 48.0f && swipeMaxDevY <= 26.0f) {
                swipeFired = true;
                triggerCurrentWave(sdx >= 0.0f ? 1 : -1, (y + swipeStartY) * 0.5f);
            } else if (fabsf(sdy) >= 44.0f && swipeMaxDevX <= 28.0f) {
                swipeFired = true;
                triggerVerticalWave(sdy < 0.0f ? -1 : 1, (x + swipeStartX) * 0.5f);
            }
        }
        // Detect smooth clockwise or counter-clockwise finger circle -> summon swirling water vortex!
        const float stepD = hypotf(dx, dy);
        if (stepD >= 2.0f) {
            stirCenterX += (x - stirCenterX) * 0.14f;
            stirCenterY += (y - stirCenterY) * 0.14f;
            const float rad = hypotf(x - stirCenterX, y - stirCenterY);
            if (rad >= 8.0f && rad <= 78.0f) {
                const float ang = atan2f(y - stirCenterY, x - stirCenterX);
                if (stirHasAngle) {
                    float da = ang - stirLastAngle;
                    if (da > 3.1415926f) da -= 6.2831853f;
                    else if (da < -3.1415926f) da += 6.2831853f;
                    if (fabsf(da) < 1.85f) {
                        stirAngleAccum += da;
                        stirPathLen += stepD;
                    }
                }
                stirLastAngle = ang;
                stirHasAngle = true;
            }
            if (fabsf(stirAngleAccum) >= 4.0f && stirPathLen >= 68.0f) {
                const int dir = stirAngleAccum >= 0.0f ? 1 : -1;
                if (!vortexActive()) {
                    triggerVortex(stirCenterX, stirCenterY, dir);
                } else {
                    vortexCx += (clampf(stirCenterX, 54.0f, float(W - 54)) - vortexCx) * 0.35f;
                    vortexCy += (clampf(stirCenterY, 64.0f, 166.0f) - vortexCy) * 0.35f;
                    vortexDir = float(dir);
                    vortexTimer = std::max(vortexTimer, 4.6f);
                }
                stirAngleAccum *= 0.2f;
                stirPathLen = 0.0f;
            }
        }
        const float tdx = x - lastTrailX, tdy = y - lastTrailY;
        if (tdx * tdx + tdy * tdy >= 28.0f) {
            spawnTrailDot(x, y, stirVx * 0.14f, stirVy * 0.14f - 8.0f, (random() & 1) ? 3 : 2);
            if (blueTearsActive()) {
                spawnBioGlow(x, y, stirVx * 0.16f, stirVy * 0.14f - 4.0f);
                spawnBioGlow(x + float(int(random() % 9) - 4), y + float(int(random() % 9) - 4),
                             stirVx * 0.08f, -6.0f);
            }
            if (starlightWandActive() && (random() % 3) == 0) {
                spawnPetal(x, y, stirVx * 0.08f, -8.0f - float(random() % 6), 1);
            }
            lastTrailX = x;
            lastTrailY = y;
        }
    }
    // Gentle sideways finger nudge launches a big bubble into Keepy-Uppy play-ball mode instead of popping it!
    const bool gentleSideNudge = fabsf(stirVx) > fabsf(stirVy) * 1.15f && fabsf(stirVx) >= 12.0f && fabsf(stirVx) <= 85.0f;
    if (!(gentleSideNudge && nudgeBubble(x, y, stirVx, stirVy))) {
        popBubble(x, y, 13.0f);
    }
    wipeMist(x, y);
    tapGlassDewdrop(x, y);
    trimLushPlantAt(x, y, stirVx);
    popBubbleRing(x, y);
    // v29.7 Interactive Surface Water-Skim: dragging finger along the live wavy waterline pushes real waves,
    // sprays shimmering droplets, gently rocks floaters & lures a high-water fish into a playful TailSplash!
    {
        const float surfY = waterSurfaceYAt(x);
        if (fabsf(y - surfY) <= 15.0f && fabsf(stirVx) >= 10.0f) {
            sloshVelocity = clampf(sloshVelocity + clampf(stirVx * 0.24f, -14.0f, 14.0f), -56.0f, 56.0f);
            spawnMiniRipple(x, std::max(10.0f, surfY));
            spawnTrailDot(x, std::max(10.0f, surfY + 1.0f), clampf(stirVx * 0.14f, -16.0f, 16.0f), -16.0f, 2);
            if (boat.active && fabsf(x - boat.x) < 42.0f) {
                boat.rock = std::max(boat.rock, 0.85f);
                boat.vx = clampf(boat.vx + (stirVx >= 0.0f ? 10.0f : -10.0f), -28.0f, 28.0f);
            }
            if (tankTheme == TankTheme::Aurora && fabsf(x - iceFloeX) < 46.0f) {
                iceFloeWobble = std::max(iceFloeWobble, 0.72f);
                iceFloeVx = clampf(iceFloeVx + (stirVx >= 0.0f ? 6.5f : -6.5f), -16.0f, 16.0f);
            }
            if (fabsf(x - lotusBaseX()) < 38.0f) lotusWobble = std::max(lotusWobble, 0.72f);
            if (time >= surfaceSkimSfxUntil) {
                surfaceSkimSfxUntil = time + 0.38f;
                emitSoundAt(SoundEvent::SurfaceKiss, x);
                for (int i = 0; i < activeFishCount; ++i) {
                    auto &f = fish[i];
                    if (f.activity != FishActivity::Swim || f.quirk != FishQuirk::None) continue;
                    if (fabsf(f.x - x) < 62.0f && f.y < surfY + 64.0f) {
                        triggerFishTrick(FishQuirk::TailSplash, i);
                        break;
                    }
                }
            }
        }
    }
    brushSandTreasure(x, y);
    if (y >= 188.0f && (quiet || daylight < 0.38f)) {
        spawnBioSand(x, y, 7.5f);
    }
    if (y >= 198.0f) {
        // v13.0 Tactile seabed sand puffs kicked up gently by fingertip!
        const int puffCnt = (sandTreasureBuried() && fabsf(x - treasure.x) < 38.0f) ? 3 : 2;
        for (int k = 0; k < puffCnt; ++k) {
            v13Rng = v13Rng * 1664525u + 1013904223u;
            const float ox = float(int((v13Rng >> 16) % 11u) - 5);
            const float svx = clampf(stirVx * 0.14f + ox * 1.4f, -24.0f, 24.0f);
            spawnSandPuff(x + ox, clampf(y + 4.0f, 214.0f, 234.0f), svx, -12.0f - float(k) * 4.0f);
        }
    }
    bool eelSpooked = false;
    for (const auto &e : eels) {
        const float edx = x - e.x, edy = y - (e.y - 10.0f);
        if (edx * edx + edy * edy < 52.0f * 52.0f) { eelSpooked = true; break; }
    }
    if (eelSpooked) {
        for (int ei = 0; ei < GardenEelCount; ++ei) {
            eels[ei].hideUntil = std::max(eels[ei].hideUntil, time + 2.3f + ei * 0.25f);
        }
    }
    if (wonder.type == WonderType::Mermaid && wonder.stage < 2) {
        const float mdx = x - wonder.x, mdy = y - wonder.y;
        if (mdx * mdx + mdy * mdy < 46.0f * 46.0f) tapMermaid(wonder.x, wonder.y);
    }
    petFishAt(x, y);
}

void Scene::endStir() {
    stirring = false;
    stirHoldTime = 0.0f;
    stirAngleAccum = stirPathLen = 0.0f;
    stirHasAngle = false;
    waveFlips = 0;
    waveLastDir = 0.0f;
    surfaceSprinkleAccum = 0.0f;
    surfaceSprinkleCount = 0;
    lastTrailX = lastTrailY = -999;
}

bool Scene::allSwimmingFishFull() const {
    bool anySwimming = false;
    for (int i = 0; i < activeFishCount; ++i) {
        if (fish[i].activity != FishActivity::Swim) continue;
        anySwimming = true;
        if (time >= fish[i].fullUntil) return false;
    }
    return anySwimming;
}

unsigned Scene::scatterFood(float x, float y, unsigned count) {
    if (!inside(x, y) || count == 0) return 0;
    const unsigned want = std::min(count, 5u);
    // Drop right where the finger pinches across the entire width without stacking against glass!
    const float span = want == 2 ? 13.0f : (want == 3 ? 17.0f : 38.0f);
    const float center = clampf(x, 18.0f + span, float(W) - 18.0f - span);
    const float depth = clampf(y, 31.0f, 162.0f);
    static constexpr float off5[5] = {0, -20, 20, -38, 38};
    static constexpr float stg5[5] = {0, -7, 8, 15, -4};
    static constexpr float off3[3] = {0, -15, 15};
    static constexpr float stg3[3] = {0, -6, 6};
    const float jitter = float(int(random() % 11) - 5);
    unsigned added = 0;
    for (unsigned i = 0; i < want; ++i) {
        const float ox = want == 2 ? ((i == 0 ? -10.0f : 10.0f) + jitter * 0.6f)
                       : want == 3 ? (off3[i] + jitter * 0.4f) : off5[i];
        const float oy = want == 2 ? (i == 0 ? -4.0f : 5.0f)
                       : want == 3 ? stg3[i] : stg5[i];
        const float px = clampf(center + ox, 18.0f, float(W - 18));
        const float py = clampf(depth + oy, 30.0f, 178.0f);
        if (!addPellet(px, py, ox * .34f, 9.5f + i * 1.2f)) break;
        ++added;
    }
    if (added) {
        feedSpreeUntil = std::max(feedSpreeUntil, time + 1.6f);
        lastWaterTapTime = -10.0f;
        maybeTriggerDailyFortune(center, depth);
        completeDailyGoal(DailyFeed);
        splash(center, depth);
        emitSoundAt(want <= 2 ? SoundEvent::TapWater : SoundEvent::ScatterFood, center);
    }
    return added;
}
void Scene::setDaylight(float value) {
    if (isfinite(value)) daylightTarget = clampf(value, 0, 1);
}

void Scene::applyClockMinutes(int minutes, bool initialSync) {
    const int prevClock = clockMin;
    clockMin = (minutes >= 0) ? (minutes % 1440) : -1;
    if (clockMin < 0) {
        warmGlowTarget = 0.0f;
        daylightTarget = 1.0f;
        return;
    }
    if (!initialSync && prevClock >= 0 && prevClock != clockMin) {
        triggerClockFlipAnim(prevClock);
    }
    syncOfflineDigestion();
    // Gentle daytime hourly chime easter egg: soft underwater bell + cheerful fish bubbles!
    const int curHour = (clockMin / 60) % 24;
    const int curMin = clockMin % 60;
    if (initialSync || lastChimeHour < 0) {
        lastChimeHour = int8_t(curHour);
    } else if (curHour != lastChimeHour) {
        lastChimeHour = int8_t(curHour);
        if (hourlyChimeEnabled && curMin <= 1 && !quiet && curHour >= 8 && curHour <= 22 && !hideSeek.active) {
            triggerHourlyParade(curHour);
        }
    }
    const auto sky = skyForClock(clockMin);
    if (!autoDayNight) {
        // Pure manual mode: never auto-toggle quiet; still show lovely dawn/sunset glow when in daytime!
        daylightTarget = quiet ? 0.0f : (sky.naturalNight ? 1.0f : sky.daylight);
        warmGlowTarget = quiet ? 0.0f : (sky.naturalNight ? 0.0f : sky.warmGlow);
        if (initialSync) {
            daylight = daylightTarget * (1.0f - 0.82f * quietBlend);
            warmGlow = warmGlowTarget;
        }
        lastNaturalNight = sky.naturalNight;
        return;
    }
    if (initialSync) {
        lastNaturalNight = sky.naturalNight;
        if (!curtainActive && quiet != sky.naturalNight) {
            setQuiet(sky.naturalNight, true);
        }
    } else if (curtainActive) {
        // "Pulling the curtain": stay locked in user's manual choice until natural time
        // catches up to match OR crosses into the next natural phase!
        if (sky.naturalNight == quiet) {
            curtainActive = false;
        } else if (sky.naturalNight != lastNaturalNight && !sky.naturalNight) {
            // Crossed natural sunrise (06:00) -> gently reopen curtain for the new morning!
            curtainActive = false;
            setQuiet(false);
        }
        lastNaturalNight = sky.naturalNight;
    } else {
        lastNaturalNight = sky.naturalNight;
        if (quiet != sky.naturalNight) {
            setQuiet(sky.naturalNight);
        }
    }
    // Night-time manual "daytime lamp" uses clear sunny blue sky (warmGlow=0, daylight=1)!
    if (curtainActive && !quiet && sky.naturalNight) {
        daylightTarget = 1.0f;
        warmGlowTarget = 0.0f;
    } else if (quiet) {
        daylightTarget = 0.0f;
        warmGlowTarget = 0.0f;
    } else {
        daylightTarget = sky.daylight;
        warmGlowTarget = sky.warmGlow;
    }
    if (initialSync) {
        daylight = daylightTarget * (1.0f - 0.82f * quietBlend);
        warmGlow = warmGlowTarget;
    }
}

void Scene::setAutoDayNight(bool enabled) {
    autoDayNight = enabled;
    curtainActive = false;
    if (clockMin >= 0) applyClockMinutes(clockMin, false);
}

void Scene::toggleManualDayNight() {
    const bool nextQuiet = !quiet;
    setQuiet(nextQuiet);
    if (autoDayNight && clockMin >= 0) {
        const auto sky = skyForClock(clockMin);
        curtainActive = (nextQuiet != sky.naturalNight);
        if (!nextQuiet && sky.naturalNight) {
            daylightTarget = 1.0f;
            warmGlowTarget = 0.0f;
        } else if (!nextQuiet) {
            daylightTarget = sky.daylight;
            warmGlowTarget = sky.warmGlow;
        }
    } else {
        curtainActive = false;
        if (!nextQuiet) {
            daylightTarget = 1.0f;
            warmGlowTarget = 0.0f;
        }
    }
}

void Scene::setAutoSleepMinutes(uint8_t mins) {
    autoSleepMin = (mins == 5 || mins == 15 || mins == 30) ? mins : 0;
}

void Scene::cycleAutoSleep() {
    if (autoSleepMin == 0) autoSleepMin = 5;
    else if (autoSleepMin == 5) autoSleepMin = 15;
    else if (autoSleepMin == 15) autoSleepMin = 30;
    else autoSleepMin = 0;
}
void Scene::scheduleMorningYawns() {
    unsigned rank = 0;
    for (int i = 0; i < activeFishCount; ++i) {
        fish[i].morningYawnAt = time + 0.45f + float(rank++) * 0.72f;
    }
}

void Scene::setQuiet(bool enabled, bool immediate) {
    if (quiet != enabled && enabled) {
        // Switching Day -> Night: start at cozy night brightness (18%) and auto-silence unless user later unmutes.
        if (!immediate) {
            nightBrightness = float(NightDefaultBrightness);
            muted = true;
            performDayNightShift(true);
        }
        for (int i = 0; i < activeFishCount; ++i) {
            auto &f = fish[i];
            if (f.activity != FishActivity::Swim) continue;
            if (immediate) {
                f.nextRest = std::min(f.nextRest, time + .8f + i * .65f);
            } else {
                // v43.0 Organic Staggered Bedtime Waves:
                // Wave 1 (1.0..3.2s): cozy den-lovers (Goldfish, Clownfish, Guppy, Puffers)
                // Wave 2 (4.2..7.6s): graceful mid-water cruisers (Tang, Betta, Gourami, Neon, Angel, Discus, Lion, Box, Koi)
                // Wave 3 (8.4..11.8s): serene night owls & drifters (Seahorse, Jelly, Axolotl, Octopus, Turtle, Beluga, Seadragon)
                const uint8_t sp = f.species;
                const bool wave1 = (sp == 0 || sp == 3 || sp == 5 || isPuffer(sp));
                const bool wave3 = (sp == 10 || sp == 14 || sp == 15 || sp == 16 || sp == 17 || sp == 20 || sp == 21);
                const float baseDelay = wave1 ? 1.0f : (wave3 ? 8.4f : 4.2f);
                const float stagger = float(i % 4) * 0.72f;
                f.nextRest = std::min(f.nextRest, time + baseDelay + stagger);
                setFishMood(f, FishMood::Note, 1.8f + float(i) * 0.25f);
            }
        }
    }
    if (quiet && !enabled) {
        // Switching Night -> Day: start at DayMinBrightness (30%).
        // Manual mute has HIGHEST priority: NEVER auto-unmute if the user manually muted!
        if (!immediate) {
            dayBrightness = float(DayMinBrightness);
            muted = manualMuted;
            if (!muted && volumePercent == 0) volumePercent = savedVolume >= 10 ? savedVolume : DefaultVolume;
            performDayNightShift(false);
            scheduleMorningYawns();
        }
        unsigned wakeRank = 0;
        for (int i = 0; i < activeFishCount; ++i) {
            auto &f = fish[i];
            const bool asleep = f.activity == FishActivity::Hidden
                             || f.activity == FishActivity::HiddenGrass;
            if (asleep && !f.hiding) {
                f.wakeTime = std::min(f.wakeTime, time + .4f + wakeRank++ * .65f);
            }
        }
    }
    quiet = enabled;
    if (immediate) {
        quietBlend = quiet ? 1.0f : 0.0f;
        daylight = daylightTarget * (1 - .82f * quietBlend);
    }
}

void Scene::setMuted(bool enabled) {
    manualMuted = enabled;
    muted = enabled;
    if (!muted && volumePercent == 0) {
        volumePercent = savedVolume >= 10 ? savedVolume : DefaultVolume;
    }
}

void Scene::toggleMute() {
    if (muted || volumePercent == 0) {
        manualMuted = false;
        muted = false;
        volumePercent = savedVolume >= 10 ? savedVolume : DefaultVolume;
    } else {
        if (volumePercent >= 10) savedVolume = volumePercent;
        manualMuted = true;
        muted = true;
    }
}

void Scene::setVolume(uint8_t percent) {
    const uint8_t clamped = percent > 100 ? 100 : percent;
    if (clamped == 0) {
        if (!muted && volumePercent >= 10) savedVolume = volumePercent;
        volumePercent = 0;
        manualMuted = true;
        muted = true;
    } else {
        volumePercent = clamped;
        savedVolume = clamped >= 10 ? clamped : 10;
        manualMuted = false;
        muted = false;
    }
}

void Scene::restoreSavedVolume(uint8_t percent) {
    const uint8_t clamped = percent > 100 ? 100 : percent;
    savedVolume = clamped >= 10 ? clamped : DefaultVolume;
    volumePercent = clamped > 0 ? clamped : savedVolume;
}

void Scene::setModeBrightness(uint8_t dayVal, uint8_t nightVal) {
    dayBrightness = clampf(float(dayVal), float(DayMinBrightness), float(DayMaxBrightness));
    nightBrightness = clampf(float(nightVal), float(NightMinBrightness), float(NightMaxBrightness));
}

void Scene::setBrightnessNormalized(float norm) {
    if (!isfinite(norm)) return;
    const float t = clampf(norm, 0.0f, 1.0f);
    if (quiet) {
        nightBrightness = float(NightMinBrightness) + t * float(NightMaxBrightness - NightMinBrightness);
    } else {
        dayBrightness = float(DayMinBrightness) + t * float(DayMaxBrightness - DayMinBrightness);
    }
}

void Scene::adjustBrightness(float deltaPercent) {
    if (!isfinite(deltaPercent)) return;
    if (quiet) {
        nightBrightness = clampf(nightBrightness + deltaPercent,
                                 float(NightMinBrightness), float(NightMaxBrightness));
    } else {
        dayBrightness = clampf(dayBrightness + deltaPercent,
                               float(DayMinBrightness), float(DayMaxBrightness));
    }
    brightnessOsdUntil = time + 1.45f;
}

void Scene::cycleBrightnessStep() {
    if (quiet) {
        if (nightBrightness < 14.0f) nightBrightness = float(NightDefaultBrightness);
        else if (nightBrightness < 26.0f) nightBrightness = float(NightMaxBrightness);
        else nightBrightness = float(NightMinBrightness);
    } else {
        if (dayBrightness < 45.0f) dayBrightness = 55.0f;
        else if (dayBrightness < 78.0f) dayBrightness = 88.0f;
        else dayBrightness = float(DayMinBrightness);
    }
}

float Scene::brightnessOsdAlpha() const {
    const float rem = brightnessOsdUntil - time;
    if (rem <= 0.0f) return 0.0f;
    return clampf(rem / 0.35f, 0.0f, 1.0f);
}

float Scene::brightnessNormalized() const {
    if (quiet) {
        return clampf((nightBrightness - float(NightMinBrightness))
                    / float(NightMaxBrightness - NightMinBrightness), 0.0f, 1.0f);
    }
    return clampf((dayBrightness - float(DayMinBrightness))
                / float(DayMaxBrightness - DayMinBrightness), 0.0f, 1.0f);
}

uint8_t Scene::brightness() const {
    // v18.0 Bedside Breathing Micro-Nightlight: ultra-low 6-10% breathing glow, gently boosting to ~20% for 30s on tap/knock!
    if (pureViewMode == PureViewMode::Nightlight) {
        const float breath = 6.0f + 4.0f * (0.5f + 0.5f * fastSin(time * 0.72f));
        float val = breath;
        if (time < nightlightBoostUntil) {
            const float rem = nightlightBoostUntil - time;
            const float boostF = rem < 5.0f ? clampf(rem / 5.0f, 0.0f, 1.0f) : 1.0f;
            val = breath + (20.0f - breath) * boostF;
        }
        return static_cast<uint8_t>(clampf(val, float(NightMinBrightness), 24.0f) + 0.5f);
    }
    float val = dayBrightness + (nightBrightness - dayBrightness) * quietBlend;
    // Bedside Big-Clock night mode softly dims to a warm restful sleep-lamp level!
    if (pureViewMode == PureViewMode::BigClock && quietBlend > 0.35f) {
        val *= (1.0f - 0.24f * clampf((quietBlend - 0.35f) / 0.65f, 0.0f, 1.0f));
    }
    // Smart pure-battery eco power-saver (< 30%): gently cap peak backlight to stretch unplugged runtime!
    if (batteryEcoActive) {
        const float ecoCap = quietBlend > 0.4f ? 20.0f : 52.0f;
        if (val > ecoCap) val = ecoCap;
    }
    return static_cast<uint8_t>(clampf(val, float(NightMinBrightness), float(DayMaxBrightness)) + 0.5f);
}

void Scene::setTilt(float x, float y) {
    if (!isfinite(x) || !isfinite(y)) return;
    tiltX = clampf(x, -0.6f, 0.6f);
    tiltY = clampf(y, -0.6f, 0.6f);
}

int Scene::grassAtTouch(int x, int y) const {
    int selected = -1;
    int foregroundRoot = -1;
    for (int patch = 0; patch < GrassCount; ++patch) {
        const int root = Grass[patch].root + int(grassY[patch] - Grass[patch].restY);
        const bool withinCanopy = x >= grassX[patch] - 34 && x <= grassX[patch] + 34
                               && y >= root - 72 && y <= root + 8;
        if (withinCanopy && root > foregroundRoot) {
            selected = patch;
            foregroundRoot = root;
        }
    }
    return selected;
}

bool Scene::caveAtTouch(int x, int y) const {
    return x >= caveX - 42 && x <= caveX + 42
        && y >= caveY - 27 && y <= caveY + 25;
}

int Scene::waterPlantAtTouch(int x, int y) const {
    int selected = -1;
    for (int plant = 0; plant < 2; ++plant) {
        const int rootX = waterPlantX[plant], rootY = int(waterPlantY[plant]);
        const int reach = plant ? 92 : 88;
        if (x >= rootX - 25 && x <= rootX + 25 && y >= rootY - reach && y <= rootY + 7)
            selected = plant;
    }
    return selected;
}

bool Scene::beginWaterPlantDrag(int plant, int touchX, int touchY) {
    if (plant < 0 || plant >= 2 || draggedWaterPlant >= 0 || waterPlantSettling[plant] ||
        draggedGrass >= 0 || caveDragged || clamDragged || anemoneDragged || crabDragged ||
        chestDragged || airStoneDragged || snail.dragged || draggedCharmIdx >= 0) return false;
    draggedWaterPlant = plant;
    waterPlantDragOffsetX = waterPlantX[plant] - touchX;
    waterPlantDragOffsetY = int(waterPlantY[plant] + .5f) - touchY;
    for (int i = 0; i < activeFishCount; ++i) {
        if (fish[i].quirk == FishQuirk::SeahorseCling) {
            fish[i].quirk = FishQuirk::None;
            fish[i].quirkUntil = 0.0f;
            fish[i].vy = -24.0f;
            setFishMood(fish[i], FishMood::Surprised, 1.1f);
        }
    }
    return true;
}

void Scene::dragWaterPlantTo(int touchX, int touchY) {
    if (draggedWaterPlant < 0) return;
    waterPlantX[draggedWaterPlant] = std::max(24, std::min(W - 24, touchX + waterPlantDragOffsetX));
    waterPlantY[draggedWaterPlant] = std::max(72.0f, std::min(228.0f,
        float(touchY + waterPlantDragOffsetY)));
}

float Scene::sandMidFloorAt(float x) const { return sandMidSlopeY(x); }
float Scene::sandFrontFloorAt(float x) const { return sandFrontLipY(x); }

void Scene::applySceneryLayout(int newCaveX, int g0, int g1, int wp0, int wp1,
                               float newClamX, float newAnemoneX, float newCharmX) {
    caveX = std::max(48, std::min(W - 48, newCaveX));
    caveExitX = caveX - CaveExitOffset;
    const float caveGroundY = clampf(sandMidSlopeY(float(caveX)) - 23.0f, 184.0f, 198.0f);
    caveYFloat = caveTargetY = caveGroundY;
    caveY = int(caveGroundY + 0.5f);
    caveExitY = float(caveY - 4);
    caveSettling = false; caveFallVelocity = 0.0f;

    grassX[0] = std::max(30, std::min(W - 30, g0));
    grassX[1] = std::max(30, std::min(W - 30, g1));
    for (int p = 0; p < GrassCount; ++p) {
        const float gx = float(grassX[p]);
        const float defRoot = clampf(sandMidSlopeY(gx) + (p == 0 ? 5.5f : 4.5f), sandMidSlopeY(gx) + 1.5f, 232.0f);
        grassY[p] = grassTargetY[p] = defRoot - float(grassRootOffset(p));
        grassSettling[p] = false; grassFallVelocity[p] = 0.0f;
    }

    waterPlantX[0] = std::max(22, std::min(W - 22, wp0));
    waterPlantX[1] = std::max(22, std::min(W - 22, wp1));
    for (int wp = 0; wp < 2; ++wp) {
        const float wx = float(waterPlantX[wp]);
        const float wy = clampf(sandBackHorizonY(wx) + 6.5f, sandBackHorizonY(wx) + 4.0f, 224.0f);
        waterPlantY[wp] = waterPlantTargetY[wp] = wy;
        waterPlantSettling[wp] = false; waterPlantFallVelocity[wp] = 0.0f;
    }

    clamX = clampf(newClamX, 28.0f, float(W - 28));
    clamY = clamTargetY = clampf(sandMidSlopeY(clamX) + 5.5f, sandMidSlopeY(clamX) + 2.0f, 234.0f);
    clamSettling = false; clamFallVelocity = 0.0f;

    anemoneX = clampf(newAnemoneX, 24.0f, float(W - 24));
    anemoneY = anemoneTargetY = clampf(sandMidSlopeY(anemoneX) + 3.0f, sandMidSlopeY(anemoneX), 231.0f);
    anemoneSettling = false; anemoneFallVelocity = 0.0f;

    auto &fc = charms[activeCharmFocusIdx()];
    fc.x = clampf(newCharmX, 22.0f, float(W - 22));
    fc.y = fc.targetY = clampf(sandFrontLipY(fc.x) - 1.0f, sandMidSlopeY(fc.x) + 2.0f, 232.0f);
    fc.settling = false; fc.fallVelocity = 0.0f;
}

unsigned Scene::nextInTankSpecies(unsigned currentPage) const {
    if (activeFishCount == 0) return 0;
    const unsigned start = currentPage < TotalSpeciesCount ? (currentPage + 1) % TotalSpeciesCount : 0u;
    for (unsigned step = 0; step < TotalSpeciesCount; ++step) {
        const unsigned cand = (start + step) % TotalSpeciesCount;
        if (isInTank(cand)) return cand;
    }
    return fish[0].species;
}

void Scene::endWaterPlantDrag() {
    const int released = draggedWaterPlant;
    draggedWaterPlant = -1;
    waterPlantDragOffsetX = waterPlantDragOffsetY = 0;
    if (released >= 0) {
        layoutDirty = true;
        const float wx = float(waterPlantX[released]);
        const float minY = sandBackHorizonY(wx) + 4.0f;
        const float maxY = clampf(sandFrontLipY(wx) + 2.0f, minY + 4.0f, 228.0f);
        const float defY = clampf(minY + 2.5f, minY, maxY);
        waterPlantTargetY[released] = planASeabedTargetY(waterPlantY[released], minY, defY, maxY);
        if (fabsf(waterPlantY[released] - waterPlantTargetY[released]) > 0.5f) {
            waterPlantSettling[released] = true;
            waterPlantFallVelocity[released] = 0;
        } else {
            waterPlantY[released] = waterPlantTargetY[released];
            waterPlantSettling[released] = false;
            emitSoundAt(SoundEvent::SandDrop, wx);
            spawnSandBurst(wx, waterPlantY[released], 2, 12.0f);
        }
    }
}

bool Scene::beginCaveDrag(int touchX, int touchY) {
    if (caveDragged || caveSettling || clamDragged || anemoneDragged || crabDragged || chestDragged ||
        airStoneDragged || snail.dragged || draggedCharmIdx >= 0 || draggedGrass >= 0 ||
        draggedWaterPlant >= 0 || !caveAtTouch(touchX, touchY)) return false;
    caveDragged = true;
    cavePeekUntil = 0.0f;
    cavePeekFishIdx = -1;
    caveDragOffsetX = caveX - touchX;
    caveDragOffsetY = caveY - touchY;
    // Evacuate every cave resident from the old entrance before it moves.
    // Keep the exit point fixed in world space so fish don't chase a moving den.
    caveExitX = caveX - CaveExitOffset;
    caveExitY = caveY - 4;
    int stagger = 0;
    for (int i = 0; i < activeFishCount; ++i) {
        auto &f = fish[i];
        if (!inCave(f.activity)) continue;
        f.activity = FishActivity::LeaveCave;
        f.hiding = false;
        f.x = caveX - 8 - (stagger % 2) * 3;
        f.y = caveY - 7 + (stagger / 2) * 7;
        f.vx = -18;
        f.nextRest = time + 12 + stagger++ * 3;
    }
    return true;
}

void Scene::dragCaveTo(int touchX, int touchY) {
    if (!caveDragged) return;
    caveX = std::max(48, std::min(W - 48, touchX + caveDragOffsetX));
    caveY = std::max(95, std::min(206, touchY + caveDragOffsetY));
    caveYFloat = float(caveY);
}

void Scene::endCaveDrag() {
    if (!caveDragged) return;
    caveDragged = false;
    caveDragOffsetX = caveDragOffsetY = 0;
    layoutDirty = true;
    const float minY = sandMidSlopeY(float(caveX)) - 24.0f; // cave base = caveY + 25 -> >= sandMidSlopeY + 1
    const float maxY = 205.0f;
    const float defY = clampf(minY + 1.5f, minY, maxY);
    caveYFloat = float(caveY);
    caveTargetY = planASeabedTargetY(caveYFloat, minY, defY, maxY);
    if (fabsf(caveYFloat - caveTargetY) > 0.5f) {
        caveSettling = true;
        caveFallVelocity = 0;
    } else {
        caveYFloat = caveTargetY;
        caveY = int(caveTargetY + 0.5f);
        caveSettling = false;
        emitSoundAt(SoundEvent::SandDrop, float(caveX));
        spawnSandBurst(float(caveX), float(caveY + 22), 4, 18.0f);
    }
}

bool Scene::beginGrassDrag(int patch, int touchX, int touchY) {
    if (patch < 0 || patch >= GrassCount || draggedGrass >= 0 || grassSettling[patch] ||
        caveDragged || clamDragged || anemoneDragged || crabDragged || chestDragged ||
        airStoneDragged || snail.dragged || draggedCharmIdx >= 0 || draggedWaterPlant >= 0) return false;
    for (int i = 0; i < activeFishCount; ++i) {
        auto &resident = fish[i];
        if (resident.grassPatch != patch) continue;
        // Let the residents leave from the old position instead of locking
        // the clump or dragging hidden fish through the water.
        resident.activity = FishActivity::Swim;
        resident.grassPatch = -1;
        resident.hiding = false;
        resident.x = grassX[patch] + Grass[patch].exitDirection * 10;
        resident.y = grassY[patch] - 18;
        resident.vx = Grass[patch].exitDirection * 18;
        resident.nextRest = time + 12 + random() % 6;
    }
    draggedGrass = patch;
    grassDragOffset = grassX[patch] - touchX;
    grassDragOffsetY = int(grassY[patch] + .5f) - touchY;
    return true;
}

void Scene::dragGrassTo(int touchX, int touchY) {
    if (draggedGrass < 0) return;
    grassX[draggedGrass] = std::max(30, std::min(W - 30, touchX + grassDragOffset));
    const float rOff = float(grassRootOffset(draggedGrass));
    const float minY = 64.0f;
    const float maxY = 232.0f - rOff; // Full 3D sandbed freedom all the way to foreground beach!
    grassY[draggedGrass] = std::max(minY, std::min(maxY, float(touchY + grassDragOffsetY)));
}

void Scene::endGrassDrag() {
    const int releasedGrass = draggedGrass;
    draggedGrass = -1;
    grassDragOffset = 0;
    grassDragOffsetY = 0;
    if (releasedGrass >= 0) {
        layoutDirty = true;
        const float gx = float(grassX[releasedGrass]);
        const float rOff = float(grassRootOffset(releasedGrass));
        const float curRoot = grassY[releasedGrass] + rOff;
        const float minRoot = sandMidSlopeY(gx) + 1.5f; // Strictly ON the sand contour at x (never floats!)
        const float maxRoot = 232.0f;
        const float defRoot = clampf(minRoot + 3.5f, minRoot, maxRoot);
        const float targetRoot = planASeabedTargetY(curRoot, minRoot, defRoot, maxRoot);
        grassTargetY[releasedGrass] = targetRoot - rOff;
        if (fabsf(grassY[releasedGrass] - grassTargetY[releasedGrass]) > 0.5f) {
            grassSettling[releasedGrass] = true;
            grassFallVelocity[releasedGrass] = 0;
        } else {
            grassY[releasedGrass] = grassTargetY[releasedGrass];
            grassSettling[releasedGrass] = false;
            emitSoundAt(SoundEvent::SandDrop, gx);
            spawnSandBurst(gx, targetRoot + 2.0f, 3, 14.0f);
            spawnTrailDot(gx - 10.0f, targetRoot - 2.0f, -8.0f, -12.0f, 2);
            spawnTrailDot(gx + 10.0f, targetRoot - 2.0f, 8.0f, -12.0f, 2);
        }
    }
}

bool Scene::beginClamDrag(int touchX, int touchY) {
    if (clamDragged || clamSettling || caveDragged || anemoneDragged || crabDragged || chestDragged ||
        airStoneDragged || snail.dragged || draggedCharmIdx >= 0 || draggedGrass >= 0 ||
        draggedWaterPlant >= 0 || !clamAtTouch(float(touchX), float(touchY))) return false;
    clamDragged = true;
    clamDragOffsetX = int(clamX + 0.5f) - touchX;
    clamDragOffsetY = int(clamY + 0.5f) - touchY;
    return true;
}

void Scene::dragClamTo(int touchX, int touchY) {
    if (!clamDragged) return;
    clamX = clampf(float(touchX + clamDragOffsetX), 28.0f, float(W - 28));
    clamY = clampf(float(touchY + clamDragOffsetY), 70.0f, 234.0f);
}

void Scene::endClamDrag() {
    if (!clamDragged) return;
    clamDragged = false;
    clamDragOffsetX = clamDragOffsetY = 0;
    layoutDirty = true;
    const float minY = sandMidSlopeY(clamX) + 2.0f;
    const float defY = clampf(sandMidSlopeY(clamX) + 5.5f, minY, 234.0f);
    clamTargetY = planASeabedTargetY(clamY, minY, defY, 234.0f);
    if (fabsf(clamY - clamTargetY) > 0.5f) {
        clamSettling = true;
        clamFallVelocity = 0.0f;
    } else {
        clamY = clamTargetY;
        clamSettling = false;
        emitSoundAt(SoundEvent::SandDrop, clamX);
        spawnSandBurst(clamX, clamY, 3, 14.0f);
    }
}

bool Scene::beginAnemoneDrag(int touchX, int touchY) {
    if (anemoneDragged || anemoneSettling || caveDragged || clamDragged || crabDragged || chestDragged ||
        airStoneDragged || snail.dragged || draggedCharmIdx >= 0 || draggedGrass >= 0 ||
        draggedWaterPlant >= 0 || !anemoneAtTouch(float(touchX), float(touchY))) return false;
    anemoneDragged = true;
    anemoneDragOffsetX = int(anemoneX + 0.5f) - touchX;
    anemoneDragOffsetY = int(anemoneY + 0.5f) - touchY;
    return true;
}

void Scene::dragAnemoneTo(int touchX, int touchY) {
    if (!anemoneDragged) return;
    anemoneX = clampf(float(touchX + anemoneDragOffsetX), 24.0f, float(W - 24));
    anemoneY = clampf(float(touchY + anemoneDragOffsetY), 72.0f, 231.0f);
}

void Scene::endAnemoneDrag() {
    if (!anemoneDragged) return;
    anemoneDragged = false;
    anemoneDragOffsetX = anemoneDragOffsetY = 0;
    layoutDirty = true;
    const float minY = sandMidSlopeY(anemoneX);
    const float defY = clampf(minY + 3.0f, minY, 231.0f);
    anemoneTargetY = planASeabedTargetY(anemoneY, minY, defY, 231.0f);
    if (fabsf(anemoneY - anemoneTargetY) > 0.5f) {
        anemoneSettling = true;
        anemoneFallVelocity = 0.0f;
    } else {
        anemoneY = anemoneTargetY;
        anemoneSettling = false;
        anemoneBounce = 0.55f;
        emitSoundAt(SoundEvent::SandDrop, anemoneX);
        spawnSandBurst(anemoneX, anemoneY + 2.0f, 3, 12.0f);
    }
}

bool Scene::beginCrabDrag(int touchX, int touchY) {
    if (isCrabShy() || crabDragged || crabSettling || caveDragged || clamDragged || anemoneDragged || chestDragged ||
        airStoneDragged || snail.dragged || draggedCharmIdx >= 0 || draggedGrass >= 0 ||
        draggedWaterPlant >= 0 || !crabAtTouch(float(touchX), float(touchY))) return false;
    crabDragged = true;
    crabShyUntil = 0.0f;
    crabWaveUntil = time + 0.8f;
    crabDragOffsetX = int(crabX + 0.5f) - touchX;
    crabDragOffsetY = int(crabY + 0.5f) - touchY;
    return true;
}

void Scene::dragCrabTo(int touchX, int touchY) {
    if (!crabDragged) return;
    crabX = clampf(float(touchX + crabDragOffsetX), 28.0f, float(W - 28));
    crabY = clampf(float(touchY + crabDragOffsetY), 76.0f, 235.0f);
    crabWaveUntil = time + 0.5f;
}

void Scene::endCrabDrag() {
    if (!crabDragged) return;
    crabDragged = false;
    crabDragOffsetX = crabDragOffsetY = 0;
    crabHomeX = clampf(crabX, 64.0f, float(W - 64));
    crabWaveUntil = time + 1.0f;
    const float minY = sandMidSlopeY(crabX) + 6.0f;
    const float defY = clampf(sandFrontLipY(crabX) + 8.0f, minY + 2.0f, float(CrabBottomY));
    crabTargetY = planASeabedTargetY(crabY, minY, defY, 235.0f);
    if (fabsf(crabY - crabTargetY) > 0.5f) {
        crabSettling = true;
        crabFallVelocity = 0.0f;
    } else {
        crabY = crabTargetY;
        crabSettling = false;
        emitSoundAt(SoundEvent::SandDrop, crabX);
        spawnSandBurst(crabX, crabY, 3, 14.0f);
    }
}

bool Scene::beginCharmDrag(int touchX, int touchY) {
    if (draggedCharmIdx >= 0 || caveDragged || clamDragged || anemoneDragged || crabDragged ||
        chestDragged || airStoneDragged || snail.dragged || draggedGrass >= 0 || draggedWaterPlant >= 0) return false;
    const int idx = charmIndexAtTouch(float(touchX), float(touchY));
    if (idx < 0) return false;
    draggedCharmIdx = int8_t(idx);
    lastFocusCharm = uint8_t(idx);
    charms[idx].settling = false;
    charms[idx].fallVelocity = 0.0f;
    charms[idx].animAge = -1.0f;
    charmDragOffsetX = int(charms[idx].x + 0.5f) - touchX;
    charmDragOffsetY = int(charms[idx].y + 0.5f) - touchY;
    return true;
}

void Scene::dragCharmTo(int touchX, int touchY) {
    if (draggedCharmIdx < 0 || draggedCharmIdx >= SeabedCharmCount) return;
    auto &c = charms[draggedCharmIdx];
    c.x = clampf(float(touchX + charmDragOffsetX), 22.0f, float(W - 22));
    c.y = clampf(float(touchY + charmDragOffsetY), 42.0f, 232.0f);
}

void Scene::endCharmDrag() {
    if (draggedCharmIdx < 0 || draggedCharmIdx >= SeabedCharmCount) return;
    auto &c = charms[draggedCharmIdx];
    draggedCharmIdx = -1;
    charmDragOffsetX = charmDragOffsetY = 0;
    layoutDirty = true;
    sceneryDirty = true;
    const float minY = sandMidSlopeY(c.x) + 1.5f;
    const float defY = clampf(sandFrontLipY(c.x) - 1.0f, minY + 2.0f, 232.0f);
    c.targetY = planASeabedTargetY(c.y, minY, defY, 232.0f);
    if (fabsf(c.y - c.targetY) > 0.5f) {
        c.settling = true;
        c.fallVelocity = 0.0f;
        c.flutterPhase = 0.0f;
        c.bubbleCd = 0.08f;
    } else {
        c.y = c.targetY;
        c.settling = false;
        c.settleBounce = 0.75f;
        emitSoundAt(SoundEvent::SandDrop, c.x);
        spawnSandBurst(c.x, c.y + 3.0f, 3, 12.0f);
    }
}

void Scene::shake() {
    // A shake must remain visible in quiet/night mode as well as daytime.
    disturbance = 1.0f;
    emitSound(SoundEvent::Shake);
    // Startle the peeking mermaid if she is visiting!
    hermit.hideUntil = std::max(hermit.hideUntil, time + 3.4f);
    hermit.inspectUntil = -1.0f;
    if (wonder.type == WonderType::Mermaid && wonder.stage < 2) {
        wonder.stage = 3; // scared -> swift dive back into deep night!
        wonder.stageTime = 0.0f;
        for (int i = 0; i < 3; ++i) {
            spawnTrailDot(wonder.x + (i - 1) * 7.0f, wonder.y - 6.0f, (i - 1) * 14.0f, -18.0f, 3);
        }
    }
    // Startle the floating 3D Bubble-Cat: braces with airplane ears against sloshing bubble -> pops & swims away!
    if (!isNightlightMode() && bubbleCat.active && !bubbleCat.popped && !bubbleCat.prePop) {
        bubbleCat.exiting = false;
        bubbleCat.poke1Timer = 0.0f;
        bubbleCat.wobbleVel += (bubbleCat.wobble >= 0.0f ? -4.2f : 4.2f);
        bubbleCat.fleeLeft = (bubbleCat.x <= float(W) * 0.5f);
        if (bubbleCat.shakePanicTimer > 0.0f) {
            // Vigorous second shake while bracing immediately snaps the bubble!
            beginBubbleCatPrePop();
        } else {
            bubbleCat.shakePanicTimer = 0.95f;
        }
    }
    const float impulse = 105;
    sloshVelocity = sloshVelocity > 0 ? -impulse : impulse;
    startleDeepSchool(160.0f);
    for (int k = 0; k < 6; ++k) {
        spawnSandPuff(38.0f + float(k) * 48.0f, 229.0f, (k & 1 ? 10.0f : -10.0f), -16.0f - float(k % 3) * 4.0f);
    }
    bool occupied[GrassCount]{};
    for (int i = 0; i < activeFishCount; ++i) {
        auto &f = fish[i];
        if (f.activity == FishActivity::Swim) {
            f.scareUntil = time + 1.7f;
            if (f.quirk == FishQuirk::SeahorseCling) { f.quirk = FishQuirk::None; f.quirkUntil = 0.0f; }
            // Timid Golden Puffer immediately puffs up into a surprised ball on shake!
            if (f.species == 12 && f.puff < 0.25f) {
                f.puffLevel = 1;
                f.puff = 0.25f;
                f.puffHold = 2.1f;
                setFishMood(f, FishMood::Surprised, 1.6f);
            }
        }
        if (f.grassPatch < 0) continue;
        occupied[f.grassPatch] = true;
        if (!f.hiding) continue;
        if (f.activity == FishActivity::PeekGrass || f.activity == FishActivity::LeaveGrass) {
            f.activity = FishActivity::EnterGrass;
        } else if (f.activity == FishActivity::HiddenGrass) {
            f.wakeTime = time + 1.5f;
        }
    }
    for (int patch = 0; patch < GrassCount; ++patch) {
        if (occupied[patch] || draggedGrass == patch || grassSettling[patch]) continue;
        Fish *timid = nullptr;
        float best = 118;
        for (int i = 0; i < activeFishCount; ++i) {
            auto &f = fish[i];
            if (f.activity != FishActivity::Swim || species[f.species].startle < .8f) continue;
            const float distance = hypotf(f.x - grassX[patch], f.y - grassY[patch]);
            // Fish settle into cover closer to their preferred water depth.
            const float comfort = fabsf(species[f.species].preferredDepth - grassY[patch]) * .30f;
            const float score = distance + comfort;
            if (score < best) { timid = &f; best = score; }
        }
        if (timid) {
            timid->activity = FishActivity::EnterGrass;
            timid->grassPatch = patch;
            timid->grassSlot = 0;
            timid->hiding = true;
        }
    }

    if (caveDragged || caveSettling) return;
    int reserved = 0;
    for (int i = 0; i < activeFishCount; ++i) reserved += inCave(fish[i].activity);
    if (reserved >= CaveCapacity) return;

    // One fish close to the shelter takes cover; the rest remain visible and scatter.
    Fish *nearest = nullptr;
    float best = 115 * 115;
    for (int i = 0; i < activeFishCount; ++i) {
        auto &f = fish[i];
        if (f.activity != FishActivity::Swim) continue;
        const float dx = f.x - caveX, dy = f.y - caveY;
        const float distance = dx * dx + dy * dy;
        if (distance < best) { nearest = &f; best = distance; }
    }
    if (nearest) {
        nearest->activity = FishActivity::EnterCave;
        nearest->hiding = true;
    }
}

// ============================================================================
// v15.0 Self-Balancing Closed-Loop Plant Growth/Bloom + Egg->Hatchling Fry API
// ============================================================================

void Scene::plantTipPos(unsigned patch, float &outX, float &outY) const {
    if (patch >= GrassPatchCount) { outX = 80.0f; outY = 160.0f; return; }
    const int root = Grass[patch].root + int(grassY[patch] - Grass[patch].restY);
    const float sproutH = clampf((plantEco[patch].growth - 0.30f) / 0.70f, 0.0f, 1.0f) * 12.0f;
    const float sway = tiltX * (patch ? 9.0f : 7.0f) + slosh * 0.14f + grassFishBrush[patch];
    outX = float(grassX[patch]) + (patch ? 2.0f : -2.0f) + sway * 0.72f;
    outY = float(root) - (patch ? 46.0f : 36.0f) - sproutH;
}

void Scene::eggClusterPos(float &outX, float &outY) const {
    const EggNestKind nest = eggClutchNestKind();
    if (nest == EggNestKind::BubbleNest) {
        // Floating shimmering Bubble Nest tucked right beneath the calm water meniscus!
        const float baseX = (eggs.patch == 0) ? 78.0f : 242.0f;
        outX = clampf(baseX + clampf(slosh * 0.35f, -14.0f, 14.0f), 34.0f, float(W - 34));
        outY = clampf(waterSurfaceYAt(outX) + 8.0f, 34.0f, 96.0f);
        return;
    }
    if (nest == EggNestKind::Anemone) {
        // Warm Clownfish coral-orange egg clutch nestled snugly beside the pink Anemone base!
        outX = clampf(anemoneX + (eggs.patch == 0 ? 15.0f : -15.0f), 22.0f, float(W - 22));
        outY = clampf(anemoneY - 8.0f, 146.0f, 214.0f);
        return;
    }
    if (nest == EggNestKind::Cave) {
        if (eggs.species == 16u) {
            // Coral Octopus: translucent pearly grape-cluster hanging under the Stone Cave arch!
            outX = clampf(float(caveX) - 2.0f, 24.0f, float(W - 24));
            outY = clampf(float(caveY) + 3.0f, 128.0f, 208.0f);
        } else {
            // Puffers (or Clownfish cave fallback): cozy luminous clutch tucked beside Stone Cave doorway!
            outX = clampf(float(caveX) - 20.0f, 24.0f, float(W - 24));
            outY = clampf(float(caveY) + 12.0f, 136.0f, 212.0f);
        }
        return;
    }
    const unsigned pIdx = eggs.patch < GrassPatchCount ? eggs.patch : 0u;
    const int root = Grass[pIdx].root + int(grassY[pIdx] - Grass[pIdx].restY);
    const float sway = tiltX * (pIdx ? 9.0f : 7.0f) + slosh * 0.14f + grassFishBrush[pIdx];
    outX = float(grassX[pIdx]) + eggs.offsetX + sway * 0.42f;
    outY = float(root) - (pIdx ? 25.0f : 20.0f);
}

void Scene::setPlantEco(unsigned patch, float growth, uint8_t bloomState) {
    if (patch >= GrassPatchCount) return;
    plantEco[patch].growth = clampf(growth, 0.0f, 1.0f);
    plantEco[patch].bloomState = bloomState <= 2 ? bloomState : 0;
    plantEco[patch].bloomAge = 0.0f;
}

unsigned Scene::activePollenCount() const {
    unsigned n = 0;
    for (const auto &pm : pollen) n += pm.active;
    return n;
}

void Scene::spawnPollenMote(float x, float y, float vx, float vy, bool isLeaf, uint8_t hue) {
    PollenMote *slot = nullptr;
    for (auto &pm : pollen) {
        if (!pm.active) { slot = &pm; break; }
    }
    if (!slot) slot = &pollen[0];
    *slot = {true, isLeaf, clampf(x, 12.0f, float(W - 12)), clampf(y, 32.0f, 224.0f),
             vx, vy, 0.0f, isLeaf ? 6.5f : 5.8f, hue};
}

bool Scene::bloomPlantNow(unsigned patch) {
    if (patch >= GrassPatchCount) return false;
    auto &pe = plantEco[patch];
    pe.growth = std::max(pe.growth, 0.88f);
    pe.bloomState = 2; // Instant glowing open blossom!
    pe.bloomAge = 0.0f;
    pe.bloomCd = 0.0f;
    float tx = 0, ty = 0;
    plantTipPos(patch, tx, ty);
    spawnTrailDot(tx, ty - 4.0f, 0.0f, -14.0f, 2);
    emitSoundAt(SoundEvent::BloomChime, tx);
    ecoBannerKind = 1;
    ecoBannerUntil = time + 3.0f;
    ecoDirty = true;
    return true;
}

void Scene::dispersePlantBloom(unsigned patch, bool byTap) {
    if (patch >= GrassPatchCount) return;
    auto &pe = plantEco[patch];
    if (pe.bloomState == 0) return;
    float tx = 0, ty = 0;
    plantTipPos(patch, tx, ty);
    const uint8_t hue = tankTheme == TankTheme::Sakura ? 1u
                      : tankTheme == TankTheme::Aurora ? 2u
                      : tankTheme == TankTheme::Amber ? 3u : 0u;
    for (int k = 0; k < 4; ++k) {
        v15Rng = v15Rng * 1664525u + 1013904223u;
        const float vx = (float(int((v15Rng >> 16) % 25) - 12)) * 1.15f;
        const float vy = -11.0f - float((v15Rng >> 8) % 9);
        spawnPollenMote(tx + float(k - 1) * 4.0f, ty - 2.0f, vx, vy, false, hue);
    }
    spawnTrailDot(tx, ty - 4.0f, -7.0f, -16.0f, 2);
    spawnTrailDot(tx, ty - 4.0f, 7.0f, -18.0f, 2);
    if (byTap) {
        rippleX = tx; rippleY = ty; rippleTime = 0.45f;
        emitSoundAt(SoundEvent::BloomChime, tx);
        completeDailyGoal(DailyPlay);
        ecoBannerKind = 1;
        ecoBannerUntil = time + 2.8f;
    }
    // Self-balancing closed loop: blooming consumes stored nutrient energy so grass naturally resets & regrows!
    pe.bloomState = 0;
    pe.bloomAge = 0.0f;
    pe.bloomCd = 50.0f;
    pe.growth = std::max(0.32f, pe.growth - 0.34f);
    if (bloomsCount < 9999) ++bloomsCount;
    ecoDirty = true;
}

bool Scene::tapPlantBloom(float x, float y) {
    for (unsigned p = 0; p < GrassPatchCount; ++p) {
        if (plantEco[p].bloomState == 0) continue;
        float tx = 0, ty = 0;
        plantTipPos(p, tx, ty);
        const float dx = x - tx, dy = y - ty;
        if (dx * dx + dy * dy <= 16.0f * 16.0f) {
            dispersePlantBloom(p, true);
            return true;
        }
    }
    return false;
}

bool Scene::trimLushPlantAt(float x, float y, float vx) {
    if (fabsf(vx) < 34.0f) return false;
    for (unsigned p = 0; p < GrassPatchCount; ++p) {
        auto &pe = plantEco[p];
        if (pe.growth < 0.70f || pe.trimCd > 0.0f) continue;
        float tx = 0, ty = 0;
        plantTipPos(p, tx, ty);
        if (fabsf(x - tx) <= 28.0f && fabsf(y - (ty + 10.0f)) <= 22.0f) {
            if (pe.bloomState > 0) dispersePlantBloom(p, false);
            pe.growth = 0.36f;
            pe.trimCd = 8.0f;
            pe.bloomCd = std::max(pe.bloomCd, 25.0f);
            for (int k = 0; k < 3; ++k) {
                const float lvx = clampf(vx * 0.25f, -24.0f, 24.0f) + float((k - 1) * 9);
                spawnPollenMote(tx + float((k - 1) * 7), ty + 4.0f, lvx, -7.0f - float(k * 2), true, 0);
            }
            grassFishBrushVel[p] = clampf(vx * 0.65f, -44.0f, 44.0f);
            grassFishBrush[p] = clampf(vx * 0.12f, -10.0f, 10.0f);
            emitSoundAt(SoundEvent::LeafTrim, tx);
            ecoBannerKind = 2;
            ecoBannerUntil = time + 2.8f;
            ecoDirty = true;
            return true;
        }
    }
    return false;
}

bool Scene::bloomOrEggAtTouch(float x, float y) const {
    if (eggs.active) {
        float ex = 0, ey = 0;
        eggClusterPos(ex, ey);
        const float dx = x - ex, dy = y - ey;
        if (dx * dx + dy * dy <= 17.0f * 17.0f) return true;
    }
    for (unsigned p = 0; p < GrassPatchCount; ++p) {
        if (plantEco[p].bloomState == 0) continue;
        float tx = 0, ty = 0;
        plantTipPos(p, tx, ty);
        const float dx = x - tx, dy = y - ty;
        if (dx * dx + dy * dy <= 16.0f * 16.0f) return true;
    }
    return false;
}

unsigned Scene::activeHatchlings() const {
    unsigned n = 0;
    for (const auto &h : fry) n += h.active;
    return n;
}

bool Scene::deliverLiveBirth(int parentIdx) {
    if (parentIdx < 0 || parentIdx >= activeFishCount || activeHatchlings() >= MaxHatchlings) return false;
    auto &pf = fish[parentIdx];
    const BreedingStyle st = speciesBreedingStyle(pf.species);
    if (st != BreedingStyle::Livebearer && st != BreedingStyle::PouchBirth) return false;

    const float dir = pf.vx >= 0.0f ? 1.0f : -1.0f;
    const float bx = clampf(pf.x + (st == BreedingStyle::PouchBirth ? dir * 6.0f : -dir * 7.0f), 24.0f, float(W - 24));
    const float by = clampf(pf.y + (st == BreedingStyle::PouchBirth ? 5.0f : 3.0f), 44.0f, 188.0f);

    // Guppy ("百万鱼") occasionally births cheerful twins when both hatchling slots are free!
    v15Rng = v15Rng * 1664525u + 1013904223u;
    const unsigned wantCount = (pf.species == 5u && activeHatchlings() == 0u && ((v15Rng >> 16) & 1u) == 0u) ? 2u : 1u;
    unsigned spawned = 0u;
    for (unsigned k = 0; k < wantCount; ++k) {
        HatchlingFry *slot = nullptr;
        for (auto &h : fry) {
            if (!h.active) { slot = &h; break; }
        }
        if (!slot) break;
        v15Rng = v15Rng * 1664525u + 1013904223u;
        const float fDir = (k == 0u) ? dir : -dir;
        *slot = {true, false, pf.species, int8_t(parentIdx),
                 clampf(bx + float(k) * (-dir * 7.0f), 22.0f, float(W - 22)),
                 clampf(by + float(k) * 5.0f, 44.0f, 188.0f),
                 fDir * (14.0f + float(k) * 3.0f), -5.0f - float(k) * 2.0f,
                 clampf(pf.z + 0.06f, 0.48f, 0.86f), fDir, float(k) * 1.6f, 0.0f, time + 1.05f, 0.0f};
        ++spawned;
    }
    if (spawned == 0u) return false;

    // Signature joyous birth animation: Dad Seahorse pouch-wiggle bubble pop / Mom Guppy warm sparkle burst!
    pf.giggleUntil = std::max(pf.giggleUntil, time + 1.7f);
    setFishMood(pf, FishMood::Heart, 3.5f);
    spawnHeart(pf.x, std::max(30.0f, pf.y - 14.0f));
    spawnBigBubble(bx, by - 4.0f, st == BreedingStyle::PouchBirth ? 5.6f : 4.8f, 1);
    for (int k = 0; k < 6; ++k) {
        const float ang = float(k) * 1.0472f;
        spawnTrailDot(bx + cosf(ang) * 6.0f, by + sinf(ang) * 4.5f,
                      cosf(ang) * 13.0f, -13.0f - float(k * 2), st == BreedingStyle::PouchBirth ? 1 : 2);
    }
    emitSoundAt(SoundEvent::EggHatch, bx);
    for (int i = 0; i < activeFishCount; ++i) addAffection(fish[i].species, 4);
    if (hatchedCount < 9999) hatchedCount = uint16_t(std::min<unsigned>(9999u, hatchedCount + spawned));
    nextEggCheckIn = (pf.species == 5u) ? 260.0f : 360.0f;
    ecoBannerKind = 10; // Species-accurate "new baby fish arrived!" (livebearer / dad pouch — no egg shell!)
    ecoBannerUntil = time + 3.6f;
    ecoDirty = true;
    return true;
}

bool Scene::spawnEggClutch(int forcedPatch, int forcedParentIdx) {
    if (eggs.active || activeHatchlings() >= MaxHatchlings) return false;
    const bool grassHealthy = (plantEco[0].growth >= 0.32f || plantEco[1].growth >= 0.32f);
    int parentIdx = forcedParentIdx;
    if (parentIdx < 0 || parentIdx >= activeFishCount) {
        if (forcedPatch >= 0) {
            // Explicit test/forced clutch spawn: prefer egg-laying species (or livebearer fallback), never BreedingStyle::None!
            int bestScore = -1;
            for (int i = 0; i < activeFishCount; ++i) {
                const auto &f = fish[i];
                if (f.activity != FishActivity::Swim) continue;
                const BreedingStyle bs = speciesBreedingStyle(f.species);
                if (bs == BreedingStyle::None) continue;
                const bool isEggLayer = (bs != BreedingStyle::Livebearer && bs != BreedingStyle::PouchBirth);
                int sc = int(speciesBreedingWeight(f.species)) + int(affectionStars(f.species)) * 25 + (isEggLayer ? 200 : 0);
                if (sc > bestScore) { bestScore = sc; parentIdx = i; }
            }
        } else {
            // Natural biological weighted selection: prolific & doting species breed frequently; non-breeders have weight 0!
            int weights[N]{};
            int totalW = 0;
            for (int i = 0; i < activeFishCount && i < N; ++i) {
                const auto &f = fish[i];
                if (f.activity != FishActivity::Swim) continue;
                const BreedingStyle bs = speciesBreedingStyle(f.species);
                if (bs == BreedingStyle::None) continue;
                if (bs == BreedingStyle::GrassEggs && !grassHealthy) continue;
                const uint8_t st = affectionStars(f.species);
                if (st < 2 || f.hunger > 0.68f) continue;
                bool alreadyHasFry = false;
                for (const auto &h : fry) {
                    if (h.active && h.species == f.species) { alreadyHasFry = true; break; }
                }
                int w = int(speciesBreedingWeight(f.species)) + int(st) * 16 + (f.quirk == FishQuirk::BestieSwim ? 28 : 0);
                if (alreadyHasFry) w = std::max(10, w - 45);
                weights[i] = w;
                totalW += w;
            }
            if (totalW > 0) {
                v15Rng = v15Rng * 1664525u + 1013904223u;
                int pick = int((v15Rng >> 8) % unsigned(totalW));
                for (int i = 0; i < activeFishCount && i < N; ++i) {
                    if (weights[i] <= 0) continue;
                    if (pick < weights[i]) { parentIdx = i; break; }
                    pick -= weights[i];
                }
            }
        }
    }
    if (parentIdx < 0 || parentIdx >= activeFishCount) return false;

    const BreedingStyle pStyle = speciesBreedingStyle(fish[parentIdx].species);
    if (pStyle == BreedingStyle::None) return false;
    // Livebearer (Guppy) & PouchBirth (Seahorse / Ice Leafy Seadragon) skip grass eggs and birth fry directly!
    if (pStyle == BreedingStyle::Livebearer || pStyle == BreedingStyle::PouchBirth) {
        return deliverLiveBirth(parentIdx);
    }

    int patch = forcedPatch;
    if (patch < 0 || patch >= GrassPatchCount) {
        if (pStyle == BreedingStyle::GrassEggs) {
            patch = (plantEco[1].growth > plantEco[0].growth) ? 1 : 0;
            if (plantEco[patch].growth < 0.32f) {
                const int alt = 1 - patch;
                if (plantEco[alt].growth >= 0.32f) patch = alt;
                else return false;
            }
        } else {
            // BubbleNest (left/right calm corner) & Anemone (left/right side): choose nearest side to parent!
            patch = (fish[parentIdx].x >= float(W) * 0.5f) ? 1 : 0;
        }
    }
    v15Rng = v15Rng * 1664525u + 1013904223u;
    eggs.active = true;
    eggs.patch = uint8_t(patch);
    eggs.species = fish[parentIdx].species;
    eggs.parentFishIdx = int8_t(parentIdx);
    eggs.count = uint8_t(3u + ((v15Rng >> 16) & 1u));
    eggs.progress = 0.04f;
    eggs.jiggleUntil = time + 1.2f;
    eggs.careCd = 0.0f;
    eggs.nextBubbleIn = 2.6f;
    eggs.offsetX = patch == 0 ? 7.0f : -7.0f;

    float ex = 0, ey = 0;
    eggClusterPos(ex, ey);
    auto &pf = fish[parentIdx];
    pf.vx = clampf((ex - pf.x) * 0.8f, -26.0f, 26.0f);
    if (pStyle == BreedingStyle::BubbleNest) {
        // Betta / Pearl Gourami rises joyfully right beneath its shimmering surface bubble nest!
        pf.vy = clampf(((ey + 14.0f) - pf.y) * 0.65f, -20.0f, 20.0f);
        for (int k = 0; k < 4; ++k) {
            spawnTrailDot(ex + float(k - 1) * 4.0f, ey + 5.0f, float(k - 1) * 3.0f, -12.0f, 1);
        }
    }
    setFishMood(pf, FishMood::Heart, 2.8f);
    spawnHeart(ex, std::max(30.0f, ey - 10.0f));
    emitSoundAt(SoundEvent::EggLay, ex);
    const EggNestKind nk = eggClutchNestKind();
    ecoBannerKind = (nk == EggNestKind::BubbleNest) ? 7u
                  : (nk == EggNestKind::Anemone)    ? 8u
                  : (nk == EggNestKind::Cave)       ? 9u : 3u;
    ecoBannerUntil = time + 3.4f;
    ecoDirty = true;
    return true;
}

void Scene::restoreEggClutch(bool active, uint8_t patch, uint8_t sp, uint8_t count, float progress) {
    eggs.active = active;
    if (!active) return;
    eggs.patch = patch < GrassPatchCount ? patch : 0;
    eggs.species = sp < TotalSpeciesCount ? sp : 0;
    eggs.count = (count >= 3 && count <= 4) ? count : 4;
    eggs.progress = clampf(progress, 0.0f, 0.94f);
    eggs.offsetX = eggs.patch == 0 ? 7.0f : -7.0f;
    eggs.parentFishIdx = -1;
    for (int i = 0; i < activeFishCount; ++i) {
        if (fish[i].species == eggs.species) { eggs.parentFishIdx = int8_t(i); break; }
    }
    eggs.jiggleUntil = -1.0f;
    eggs.careCd = 0.0f;
}

void Scene::hatchEggClutch() {
    if (!eggs.active) return;
    float ex = 0, ey = 0;
    eggClusterPos(ex, ey);
    const uint8_t sp = eggs.species;
    const int8_t pIdx = eggs.parentFishIdx;
    eggs.active = false;
    eggs.progress = 0.0f;
    nextEggCheckIn = 420.0f; // 7-minute calm rest before any new clutch!
    if (hatchedCount < 9999) ++hatchedCount;
    ecoDirty = true;

    // Sparkling shell-burst celebration bubbles + harp fanfare!
    for (int k = 0; k < 6; ++k) {
        const float ang = float(k) * 1.0472f;
        spawnTrailDot(ex + cosf(ang) * 7.0f, ey + sinf(ang) * 5.0f, cosf(ang) * 14.0f, -14.0f - float(k * 2), 2);
    }
    spawnBigBubble(ex, ey - 8.0f, 5.8f, 1);
    spawnHeart(ex, ey - 14.0f);
    emitSoundAt(SoundEvent::EggHatch, ex);

    // Spawn 1 adorable independent Hatchling Fry (strict cap MaxHatchlings=2!)
    HatchlingFry *slot = nullptr;
    for (auto &h : fry) {
        if (!h.active) { slot = &h; break; }
    }
    if (slot) {
        v15Rng = v15Rng * 1664525u + 1013904223u;
        const float dir = ((v15Rng >> 16) & 1u) ? 1.0f : -1.0f;
        *slot = {true, false, sp, pIdx, clampf(ex, 24.0f, float(W - 24)), clampf(ey - 6.0f, 44.0f, 188.0f),
                 dir * 16.0f, -6.0f, 0.70f, dir, 0.0f, 0.0f, time + 0.9f, 0.0f};
    }
    // Parent joyfully greets the newborn & whole tank gets warm affection!
    if (pIdx >= 0 && pIdx < activeFishCount && fish[pIdx].activity == FishActivity::Swim) {
        auto &pf = fish[pIdx];
        pf.vx = clampf((ex - pf.x) * 1.1f, -34.0f, 34.0f);
        setFishMood(pf, FishMood::Heart, 3.2f);
        spawnHeart(pf.x, pf.y - 12.0f);
    }
    for (int i = 0; i < activeFishCount; ++i) addAffection(fish[i].species, 4);
    ecoBannerKind = 4;
    ecoBannerUntil = time + 3.6f;
}

bool Scene::tapEggs(float x, float y) {
    if (!eggs.active) return false;
    float ex = 0, ey = 0;
    eggClusterPos(ex, ey);
    const float dx = x - ex, dy = y - ey;
    if (dx * dx + dy * dy > 17.0f * 17.0f) return false;
    eggs.jiggleUntil = time + 1.15f;
    rippleX = ex; rippleY = ey; rippleTime = 0.42f;
    spawnHeart(ex, ey - 10.0f);
    spawnTrailDot(ex, ey - 4.0f, 0.0f, -15.0f, 2);
    if (eggs.careCd <= 0.0f) {
        eggs.progress = std::min(1.0f, eggs.progress + 0.16f);
        eggs.careCd = 3.5f;
        ecoDirty = true;
    }
    if (eggs.progress >= 0.99f) {
        hatchEggClutch();
    } else {
        emitSoundAt(SoundEvent::TapWater, ex);
        ecoBannerKind = 6;
        ecoBannerUntil = time + 2.2f;
    }
    return true;
}

bool Scene::tapHatchling(float x, float y) {
    for (auto &h : fry) {
        if (!h.active) continue;
        const float dx = x - h.x, dy = y - h.y;
        if (dx * dx + dy * dy <= 16.0f * 16.0f) {
            h.spinUntil = time + 0.95f;
            h.growth = std::min(1.0f, h.growth + 0.08f);
            spawnHeart(h.x, h.y - 10.0f);
            spawnTrailDot(h.x, h.y - 4.0f, 0.0f, -16.0f, 2);
            emitSoundAt(SoundEvent::GiggleBubbles, h.x);
            completeDailyGoal(DailyPlay);
            return true;
        }
    }
    return false;
}

void Scene::applyOfflineEcoElapsed(int elapsedMinutes) {
    if (elapsedMinutes <= 0) return;
    const float mins = float(std::min(elapsedMinutes, 1440));
    bool plantGrew = false;
    // Gentle bounded offline plant photosynthesis (never exceeds 0.80 while off so blooming waits for owner!)
    for (unsigned p = 0; p < GrassPatchCount; ++p) {
        if (plantEco[p].growth < 0.80f) {
            const float nextG = std::min(0.80f, plantEco[p].growth + mins * 0.0012f);
            if (nextG >= plantEco[p].growth + 0.05f) plantGrew = true;
            plantEco[p].growth = nextG;
        }
    }
    // Gentle offline egg incubation strictly capped at 0.94 so user ALWAYS gets to witness hatching!
    if (eggs.active && eggs.progress < 0.94f) {
        eggs.progress = std::min(0.94f, eggs.progress + mins * 0.015f);
        ecoDirty = true;
    }
    // v19.0 Warm "Away Diary" report when owner returns after >= 2 hours away!
    if (elapsedMinutes >= 120) {
        if (eggs.active && eggs.progress >= 0.45f) {
            awayDiaryKind = 1;
        } else if (plantGrew || plantEco[0].growth >= 0.62f || plantEco[1].growth >= 0.62f) {
            awayDiaryKind = 2;
        } else {
            awayDiaryKind = 3;
        }
        awayDiaryUntil = time + 5.2f;
    }
}

// ============================================================================
// v16.0 Jukebox Track Title Banner, Gyro Feedforward, Daily Forecast & PC Messenger
// ============================================================================

void Scene::showJukeboxTrackBanner(uint8_t trackIdx, bool isCustom) {
    if (isCustom) {
        // Supports 3 custom playlist slots: trackIdx 3->slot1 (code 3), 4->slot2 (code 4), 5->slot3 (code 5)
        const uint8_t slot = (trackIdx >= 3u && trackIdx < 6u) ? uint8_t(trackIdx - 3u) : 0u;
        jukeBannerCode = uint8_t(3u + slot);
    } else {
        jukeBannerCode = uint8_t(trackIdx % 3u);
    }
    jukeBannerUntil = time + 3.2f;
}

void Scene::gentleGlassKnock() {
    // v18.0 Light single knock on desk/casing: wakes Bedside Nightlight softly for 30s & invites fish curiously
    // to the front glass WITHOUT scaring them into grass/cave!
    if (pureViewMode == PureViewMode::Nightlight) {
        boostNightlight(30.0f);
    }
    rippleX = 160.0f;
    rippleY = 116.0f;
    rippleTime = 0.44f;
    emitSoundAt(SoundEvent::TapWater, 160.0f);
    int invited = 0;
    for (int i = 0; i < activeFishCount && invited < 3; ++i) {
        auto &f = fish[i];
        if (f.activity != FishActivity::Swim) continue;
        f.scareUntil = 0.0f;
        f.quirk = FishQuirk::None;
        f.quirkUntil = 0.0f;
        f.quirkAnchorX = clampf(124.0f + float(invited) * 36.0f, 44.0f, float(W - 44));
        f.quirkAnchorY = clampf(102.0f + float(invited % 2) * 24.0f, 52.0f, 168.0f);
        f.zTarget = 0.92f;
        f.glassPeekUntil = std::max(f.glassPeekUntil, time + 2.8f);
        f.vx = clampf((160.0f - f.x) * 0.72f, -32.0f, 32.0f);
        f.vy = clampf((116.0f - f.y) * 0.48f, -18.0f, 18.0f);
        setFishMood(f, (invited == 0) ? FishMood::Heart : FishMood::Question, 2.2f);
        ++invited;
    }
    if (invited > 0) {
        gentleKnockBannerUntil = time + 2.8f;
    }
}

void Scene::spawnAutumnLeaf(float x) {
    for (auto &lf : autumnLeaves) {
        if (lf.active) continue;
        v18Rng = v18Rng * 1664525u + 1013904223u;
        const bool fromLeft = (v18Rng >> 16) & 1u;
        lf.active = true;
        lf.x = x >= 0.0f ? clampf(x, 16.0f, float(W - 16)) : (fromLeft ? -8.0f : float(W + 8));
        lf.y = 30.0f;
        lf.vx = fromLeft ? (5.5f + float((v18Rng >> 20) % 4u) * 1.2f)
                         : -(5.5f + float((v18Rng >> 20) % 4u) * 1.2f);
        lf.phase = float((v18Rng >> 8) % 628u) * 0.01f;
        lf.age = 0.0f;
        lf.hue = uint8_t((v18Rng >> 24) & 1u); // 0=maple crimson, 1=golden ginkgo
        return;
    }
}

void Scene::setGyroSlosh(float gx, float gy) {
    if (!std::isfinite(gx) || !std::isfinite(gy)) return;
    gyroFeedX = clampf(gx, -1.0f, 1.0f);
    gyroFeedY = clampf(gy, -1.0f, 1.0f);
}

void Scene::setDailyForecast(int8_t minC, int8_t maxC, int8_t rainProbPct) {
    if (minC >= -60 && minC <= 65 && maxC >= -60 && maxC <= 65) {
        if (minC > maxC) std::swap(minC, maxC);
        dailyMinTempC = minC;
        dailyMaxTempC = maxC;
    } else {
        dailyMinTempC = dailyMaxTempC = InvalidTempC;
    }
    dailyRainProb = (rainProbPct >= 0 && rainProbPct <= 100) ? rainProbPct : -1;
}

bool Scene::triggerMessengerNotice(const char *asciiTag) {
    if (activeFishCount == 0) return false;
    pcNoticeLabel[0] = '\0';
    if (asciiTag && asciiTag[0]) {
        size_t o = 0;
        for (size_t i = 0; asciiTag[i] && o + 1 < sizeof(pcNoticeLabel); ++i) {
            const char ch = asciiTag[i];
            if (ch >= 0x20 && ch <= 0x7e) {
                pcNoticeLabel[o++] = (ch >= 'a' && ch <= 'z') ? char(ch - 'a' + 'A') : ch;
            }
        }
        pcNoticeLabel[o] = '\0';
    }
    // Summon our favorite swimming fish right to the front glass waving heart + bubbles!
    int idx = 0;
    const uint8_t favSp = favoriteSpecies();
    for (int i = 0; i < activeFishCount; ++i) {
        if (fish[i].species == favSp && fish[i].activity == FishActivity::Swim) { idx = i; break; }
        if (fish[i].activity == FishActivity::Swim) idx = i;
    }
    auto &f = fish[idx];
    f.zTarget = 0.96f;
    f.glassPeekUntil = std::max(f.glassPeekUntil, time + 4.4f);
    f.reactionUntil = std::max(f.reactionUntil, time + 3.5f);
    f.vx = clampf((160.0f - f.x) * 1.1f, -38.0f, 38.0f);
    setFishMood(f, FishMood::Heart, 3.6f);
    spawnHeart(f.x, f.y - 12.0f);
    spawnBigBubble(clampf(f.x, 26.0f, float(W - 26)), std::max(44.0f, f.y - 10.0f), 5.6f, 1);
    rippleX = clampf(f.x, 30.0f, float(W - 30));
    rippleY = clampf(f.y, 44.0f, 180.0f);
    rippleTime = 0.50f;
    pcNoticeUntil = time + 5.2f;
    emitSoundAt(SoundEvent::ChimeBell, f.x);
    return true;
}

// ============================================================================
// v19.0 Grand Polish Finale: 3-Tone Nightlight, Blooming Water Lotus & 7-Day Focus History
// ============================================================================

void Scene::setNightlightColorTone(uint8_t tone) {
    nightlightTone = uint8_t(tone % 3u);
}

void Scene::cycleNightlightColorTone() {
    nightlightTone = uint8_t((nightlightTone + 1u) % 3u);
    nightlightToneBannerUntil = time + 2.8f;
    nightlightToneDirty = true;
    boostNightlight(30.0f);
    spawnBigBubble(float(W / 2), 114.0f, 5.8f, nightlightTone);
    emitSoundAt(SoundEvent::ChimeBell, float(W / 2));
}

void Scene::bloomLotusNow() {
    lotusBlooming = true;
    lotusBloomAge = 0.0f;
    lotusWobble = 0.85f;
    lotusOpenBlend = (!quiet && daylight >= 0.45f) ? 1.0f : 0.0f;
    lotusNextCheck = 120.0f;
    const float lx = clampf(lotusBaseX() + fastSin(ambientTime * 0.9f + 2.3f) * 5.0f + slosh * 0.45f, 28.0f, float(W - 28));
    const float ly = waterSurfaceYAt(lx) + 2.0f + fastSin(ambientTime * 2.0f + 1.7f) * 0.9f;
    rippleX = clampf(lx, 24.0f, float(W - 24));
    rippleY = clampf(ly + 3.0f, 14.0f, 108.0f);
    rippleTime = 0.45f;
}

bool Scene::tapLotus(float x, float y) {
    if (!lotusBlooming) return false;
    const float rawLx = clampf(lotusBaseX() + fastSin(ambientTime * 0.9f + 2.3f) * 5.0f + slosh * 0.45f, 28.0f, float(W - 28));
    const float lx = surfacePerspectiveX(rawLx, lotusZ);
    const float ly = waterSurfaceYAtDepth(rawLx, lotusZ) + 2.0f + fastSin(ambientTime * 2.0f + 1.7f) * 0.9f;
    // Generous finger-friendly hit zone covers both the waterline blossom and its swaying underwater stem/reflection!
    if (fabsf(x - lx) > 26.0f || y < ly - 16.0f || y > ly + 36.0f) return false;
    lotusWobble = 1.0f;
    lotusZv = clampf(lotusZv - 0.25f, -1.0f, 1.0f);
    rippleX = lx;
    rippleY = clampf(ly + 3.0f, 14.0f, 108.0f);
    rippleTime = 0.50f;
    spawnPetal(lx - 4.0f, ly + 2.0f, -10.0f, 7.5f, 0);
    spawnPetal(lx + 4.0f, ly + 2.0f, 10.0f, 8.5f, 0);
    // v29.3 If a resting dragonfly is perched on the lotus, tapping startles it into graceful water-skimming flight!
    if (time < lotusDflyUntil) {
        lotusDflyUntil = -1.0f;
        if (!dfly.active) {
            spawnDragonfly();
            dfly.x = lx;
            dfly.y = clampf(ly - 2.0f, 12.0f, 64.0f);
            dfly.dir = -1;
            dfly.vx = -62.0f;
        }
        spawnPopBurst(lx, clampf(ly - 4.0f, 8.0f, 96.0f), 1);
    }
    spawnHeart(lx, clampf(ly + 14.0f, 24.0f, 118.0f));
    int cheered = 0;
    for (int i = 0; i < activeFishCount && cheered < 2; ++i) {
        auto &f = fish[i];
        if (f.activity != FishActivity::Swim) continue;
        addAffection(f.species, 2);
        setFishMood(f, FishMood::Heart, 2.0f);
        ++cheered;
    }
    lotusBannerUntil = time + 3.0f;
    completeDailyGoal(DailyPlay);
    emitSoundAt(SoundEvent::BloomChime, lx);
    return true;
}

bool Scene::tapIceFloe(float x, float y) {
    if (tankTheme != TankTheme::Aurora || !inside(x, y)) return false;
    const float ix = surfacePerspectiveX(iceFloeX, iceFloeZ);
    if (fabsf(x - ix) > 28.0f) return false;
    const float surfY = waterSurfaceYAtDepth(iceFloeX, iceFloeZ);
    const float yMin = std::max(0.0f, std::min(18.0f, surfY - 16.0f));
    const float yMax = std::min(float(H - 1), std::max(54.0f, surfY + 34.0f));
    if (y < yMin || y > yMax) return false;
    iceFloeWobble = 1.0f;
    iceFloeVx = clampf(iceFloeVx + (x < ix ? 18.0f : -18.0f), -26.0f, 26.0f);
    iceFloeZv = clampf(iceFloeZv - 0.30f, -1.1f, 1.1f);
    // v29.5 Aurora Ice Floe x Beluga / Ice Sea Angel SpyHop Easter Egg (2nd tap within 3.2s summons a SpyHop keel-boop!)
    if (time <= iceFloeTapResetAt) {
        ++iceFloeTapStreak;
    } else {
        iceFloeTapStreak = 1;
    }
    iceFloeTapResetAt = time + 3.2f;
    if (iceFloeTapStreak >= 2) {
        iceFloeTapStreak = 0;
        int chosen = -1;
        int bestPri = -1;
        for (int i = 0; i < activeFishCount; ++i) {
            if (fish[i].activity != FishActivity::Swim) continue;
            const int pri = (fish[i].species == 20) ? 3 : (fish[i].species == 21 ? 2 : 1);
            if (pri > bestPri || (pri == bestPri && chosen >= 0 &&
                fabsf(fish[i].x - iceFloeX) < fabsf(fish[chosen].x - iceFloeX))) {
                bestPri = pri;
                chosen = i;
            }
        }
        if (chosen >= 0) {
            iceBoopFishIdx = int8_t(chosen);
            iceBoopApproachUntil = time + 4.8f;
        }
    }
    rippleX = ix;
    rippleY = clampf(surfY + 4.0f, 12.0f, 108.0f);
    rippleTime = 0.52f;
    for (int k = 0; k < 5; ++k) {
        const float ox = float(k - 2) * 7.5f;
        spawnTrailDot(clampf(ix + ox, 16.0f, float(W - 16)),
                      clampf(surfY + 7.0f + float(k % 2) * 3.0f, 16.0f, 114.0f),
                      ox * 0.8f, 11.0f + float(k % 3) * 3.0f, k == 2 ? 3 : 2);
    }
    spawnPopBurst(ix, clampf(surfY + 4.0f, 12.0f, 108.0f), 1);
    int cheered = 0;
    for (int i = 0; i < activeFishCount && cheered < 2; ++i) {
        auto &f = fish[i];
        if (f.activity != FishActivity::Swim) continue;
        if (f.species == 20 || f.species == 21 || fabsf(f.x - iceFloeX) < 115.0f) {
            f.vy = -18.0f;
            f.reactionUntil = std::max(f.reactionUntil, time + 1.8f);
            setFishMood(f, FishMood::Note, 1.8f);
            addAffection(f.species, 2);
            ++cheered;
        }
    }
    completeDailyGoal(DailyPlay);
    emitSoundAt(SoundEvent::SurfaceKiss, iceFloeX);
    return true;
}

bool Scene::tapSurfaceLeaf(float x, float y) {
    if (!inside(x, y)) return false;
    // 1. Autumn floating Red Maple / Golden Ginkgo Leaves: tap to spin & glide with surface ripple!
    for (auto &lf : autumnLeaves) {
        if (!lf.active) continue;
        const float lfZ = clampf(floaterZ + (lf.hue ? 0.08f : -0.07f), 0.05f, 0.96f);
        const float lx = surfacePerspectiveX(lf.x, lfZ);
        const float surfY = waterSurfaceYAtDepth(lf.x, lfZ);
        if (fabsf(x - lx) <= 22.0f && y >= std::max(0.0f, surfY - 14.0f) && y <= std::max(38.0f, surfY + 24.0f)) {
            lf.vx = clampf(lf.vx + (x < lx ? 16.0f : -16.0f), -24.0f, 24.0f);
            lf.phase += 2.2f;
            rippleX = lx;
            rippleY = clampf(surfY + 2.0f, 10.0f, 106.0f);
            rippleTime = 0.44f;
            spawnTrailDot(lx, clampf(surfY + 4.0f, 14.0f, 108.0f), lf.vx * 0.4f, 8.0f, 2);
            completeDailyGoal(DailyPlay);
            emitSoundAt(SoundEvent::TapWater, lx);
            return true;
        }
    }
    // 2. Spring floating Duckweed Clusters: gentle ripple & floating mint shimmer on tap!
    if (currentSeason() == 0) {
        static constexpr int dwBaseX[4] = {46, 126, 208, 276};
        static constexpr float dwZOff[4] = {-0.12f, 0.08f, -0.06f, 0.12f};
        for (int c = 0; c < 4; ++c) {
            const float rawCx = clampf(float(dwBaseX[c]) + fastSin(ambientTime * 0.72f + float(c) * 1.9f) * 7.5f + slosh * 0.42f, 16.0f, float(W - 18));
            const float cZ = clampf(floaterZ + dwZOff[c], 0.05f, 0.96f);
            const float cx = surfacePerspectiveX(rawCx, cZ);
            const float surfY = waterSurfaceYAtDepth(rawCx, cZ);
            if (fabsf(x - cx) <= 18.0f && y >= std::max(0.0f, surfY - 12.0f) && y <= std::max(34.0f, surfY + 20.0f)) {
                rippleX = cx;
                rippleY = clampf(surfY + 2.0f, 10.0f, 106.0f);
                rippleTime = 0.42f;
                spawnTrailDot(cx - 4.0f, clampf(surfY + 4.0f, 14.0f, 108.0f), -6.0f, 8.0f, 1);
                spawnTrailDot(cx + 4.0f, clampf(surfY + 4.0f, 14.0f, 108.0f),  6.0f, 9.0f, 1);
                emitSoundAt(SoundEvent::SurfaceKiss, cx);
                return true;
            }
        }
    }
    return false;
}

__attribute__((noinline))
void Scene::moonCenter(int &outX, int &outY) const {
    // v31.1 Plan A ("静水圆月，浪起碎银"): strictly sky-anchored lunar reflection — NEVER drifts or bobs with water slosh!
    outX = 258;
    outY = 48;
}

bool Scene::tapMoonReflection(float x, float y) {
    const float nightAmt = clampf(1.0f - daylight, 0.0f, 1.0f);
    if (nightAmt <= 0.18f || !inside(x, y)) return false;
    int mcx = 258, mcy = 48;
    moonCenter(mcx, mcy);
    const float dx = x - float(mcx), dy = y - float(mcy);
    if (dx * dx + dy * dy > 24.0f * 24.0f) return false;
    const bool doubleTap = (time - lastMoonTapAt <= 4.0f);
    lastMoonTapAt = time;
    moonRippleUntil = time + 2.4f;
    rippleX = float(mcx);
    rippleY = float(mcy);
    rippleTime = 0.55f;
    spawnShockWave(float(mcx), float(mcy), 38.0f, 0.72f, 2);
    emitSoundAt(SoundEvent::ChimeBell, float(mcx));
    for (int k = 0; k < 5; ++k) {
        const float ox = float(k - 2) * 5.0f;
        spawnTrailDot(float(mcx) + ox, float(mcy + 6), ox * 1.4f, 10.0f + float(k % 3) * 4.0f, (k & 1) ? 3 : 2);
    }
    int charmed = 0;
    for (int i = 0; i < activeFishCount && charmed < 2; ++i) {
        auto &f = fish[i];
        if (f.activity != FishActivity::Swim) continue;
        const float fdx = float(mcx) - f.x;
        if (fabsf(fdx) < 150.0f) {
            f.reactionUntil = std::max(f.reactionUntil, time + 2.2f);
            f.vx = clampf(fdx * 0.28f, -24.0f, 24.0f);
            setFishMood(f, FishMood::Note, 2.2f);
            addAffection(f.species, 2);
            ++charmed;
        }
    }
    const bool isFullNow = (currentHoliday() == HolidayKind::MidAutumn) || isFullMoonPhase(currentLunarPhase());
    if ((isFullNow || doubleTap) && !shootingStarActive()) {
        spawnShootingStar();
    }
    completeDailyGoal(DailyPlay);
    return true;
}

void Scene::rollFocusWeekToDate(uint32_t todayCode) {
    if (todayCode < 20240101u) return;
    if (focusWeekDateCode == 0) {
        focusWeekDateCode = todayCode;
        return;
    }
    if (todayCode <= focusWeekDateCode) return;
    const uint32_t j0 = dateCodeToJulianDay(focusWeekDateCode);
    const uint32_t j1 = dateCodeToJulianDay(todayCode);
    if (j0 > 0 && j1 > j0) {
        const uint32_t delta = j1 - j0;
        if (delta >= 7u) {
            for (int i = 0; i < 7; ++i) focusWeekMins[i] = 0;
        } else {
            for (unsigned i = 0; i < 7u - delta; ++i) focusWeekMins[i] = focusWeekMins[i + delta];
            for (unsigned i = 7u - delta; i < 7u; ++i) focusWeekMins[i] = 0;
        }
        focusWeekDateCode = todayCode;
        focusWeekDirty = true;
    }
}

void Scene::recordFocusDayMinutes(uint16_t mins) {
    if (mins == 0) return;
    if (calDate.valid()) rollFocusWeekToDate(calDate.code());
    const uint32_t sum = uint32_t(focusWeekMins[6]) + uint32_t(mins);
    focusWeekMins[6] = uint16_t(sum > 1440u ? 1440u : sum);
    focusWeekDirty = true;
}

void Scene::restoreFocusWeek(uint32_t dateCode, const uint16_t mins[7]) {
    focusWeekDateCode = dateCode;
    for (int i = 0; i < 7; ++i) {
        focusWeekMins[i] = mins ? std::min<uint16_t>(1440u, mins[i]) : 0u;
    }
    focusWeekDirty = false;
    if (calDate.valid()) rollFocusWeekToDate(calDate.code());
}

uint32_t Scene::catRand() {
    catRng = catRng * 1664525u + 1013904223u;
    return catRng;
}

float Scene::catRandf() {
    return float((catRand() >> 8) & 0xFFFFu) * (1.0f / 65535.0f);
}

void Scene::spawnBubbleCatFx(uint8_t kind, float x, float y, float vx, float vy, float maxLife, float r) {
    int slot = -1;
    float oldestProg = -1.0f;
    for (int i = 0; i < BubbleCatState::FxCap; ++i) {
        if (!bubbleCat.fx[i].active) { slot = i; break; }
        const float prog = bubbleCat.fx[i].life / std::max(0.05f, bubbleCat.fx[i].maxLife);
        if (prog > oldestProg) { oldestProg = prog; slot = i; }
    }
    if (slot < 0) return;
    auto &pt = bubbleCat.fx[slot];
    pt.active = true;
    pt.kind = kind;
    pt.x = x; pt.y = y;
    pt.vx = vx; pt.vy = vy;
    pt.life = 0.0f;
    pt.maxLife = std::max(0.10f, maxLife);
    pt.r = r;
}

bool Scene::spawnBubbleCat(int forcedDir) {
    if (bubbleCat.active || pureViewMode == PureViewMode::Nightlight) return false;
    const bool enterFromLeft = (forcedDir > 0) ? true : (forcedDir < 0 ? false : ((catRand() & 1u) == 0u));
    const bool isNightNow = quiet || daylight < 0.35f;
    bubbleCat = BubbleCatState{};
    bubbleCat.active = true;
    bubbleCat.enterDir = enterFromLeft ? 1 : -1;
    bubbleCat.fleeLeft = !enterFromLeft;
    bubbleCat.x = enterFromLeft ? -44.0f : float(W + 44);
    bubbleCat.y = 98.0f + float(catRand() % 22u);
    bubbleCat.cruiseX = enterFromLeft ? (142.0f + float(catRand() % 38u)) : (152.0f + float(catRand() % 36u));
    bubbleCat.cruiseY = 96.0f + float(catRand() % 20u);
    bubbleCat.stayLeft = 34.0f + float(catRand() % 11u);
    // One draw per visit, using the cat's own generator. Departure schedules the next visit.
    const unsigned roll = (catRand() >> 16) * 100u >> 16;
    bubbleCat.visit = roll < 5 ? CatVisit::Peek : roll < 8 ? CatVisit::Sprout
                     : roll < 10 ? CatVisit::Wave : CatVisit::Ordinary;
    bubbleCat.bodyYaw = isNightNow ? -0.18f : (enterFromLeft ? 0.22f : -0.22f);
    bubbleCat.tailCurl = 0.90f;
    bubbleCat.sleepZAccum = 0.5f;
    bubbleCat.fishCuriosityCd = 1.6f;
    return true;
}

void Scene::beginBubbleCatPrePop() {
    if (!bubbleCat.active || bubbleCat.popped || bubbleCat.prePop) return;
    bubbleCat.prePop = true;
    bubbleCat.prePopTimer = BubbleCatState::PrePopDur;
    bubbleCat.shakePanicTimer = 0.0f;
    bubbleCat.wobbleVel = 3.2f;
    const float cx = bubbleCat.x + bubbleCat.recoilX;
    const float cy = bubbleCat.y + bubbleCat.recoilY;
    for (int i = 0; i < 6; ++i) {
        const float ang = catRandf() * 6.2831853f;
        spawnBubbleCatFx(0, cx + fastCos(ang) * 36.0f, cy + fastSin(ang) * 33.0f,
                         fastCos(ang) * 24.0f, fastSin(ang) * 20.0f - 10.0f, 0.55f, 1.4f + catRandf() * 1.2f);
    }
}

void Scene::triggerBubbleCatPop() {
    if (!bubbleCat.active || bubbleCat.popped) return;
    bubbleCat.popped = true;
    bubbleCat.prePop = false;
    bubbleCat.exiting = false;
    bubbleCat.shakePanicTimer = 0.0f;
    bubbleCat.popAge = 0.0f;
    bubbleCat.popRingAge = 0.0f;
    bubbleCat.x += bubbleCat.recoilX;
    bubbleCat.y += bubbleCat.recoilY;
    bubbleCat.popX = bubbleCat.x;
    bubbleCat.popY = bubbleCat.y;
    bubbleCat.recoilX = bubbleCat.recoilY = bubbleCat.recoilVx = bubbleCat.recoilVy = 0.0f;
    bubbleCat.panicTimer = 1.25f;
    bubbleCat.sweatAlpha = 0.0f;
    bubbleCat.vx = bubbleCat.fleeLeft ? -22.0f : 22.0f;
    bubbleCat.vy = -34.0f;

    emitSoundAt(SoundEvent::BubblePop, bubbleCat.x);
    emitSoundAt(SoundEvent::FlipWhoosh, bubbleCat.x);
    spawnMiniRipple(bubbleCat.x, bubbleCat.y);
    for (int i = 0; i < 24; ++i) {
        const float ang = (float(i) * (6.2831853f / 24.0f)) + (catRandf() - 0.5f) * 0.22f;
        const float spd = 38.0f + catRandf() * 60.0f;
        const uint8_t kind = (i % 4 == 0) ? 1u : 0u;
        const float rad = (i % 3 == 0) ? (3.0f + catRandf() * 1.8f) : (1.5f + catRandf() * 1.7f);
        spawnBubbleCatFx(kind, bubbleCat.x + fastCos(ang) * 35.0f, bubbleCat.y + fastSin(ang) * 33.0f,
                         fastCos(ang) * spd, fastSin(ang) * spd - 12.0f, 0.85f + catRandf() * 0.80f, rad);
    }
    // Gently startle any nearby swimming fish for lively tank cohesion!
    for (int i = 0; i < activeFishCount; ++i) {
        auto &f = fish[i];
        if (f.activity != FishActivity::Swim) continue;
        const float dx = f.x - bubbleCat.x, dy = f.y - bubbleCat.y;
        const float d2 = dx * dx + dy * dy;
        if (d2 < 72.0f * 72.0f) {
            f.scareUntil = std::max(f.scareUntil, time + 0.9f);
            setFishMood(f, FishMood::Surprised, 0.95f);
            const float dist = std::max(8.0f, sqrtf(d2));
            f.vx = clampf(f.vx + (dx / dist) * 32.0f, -72.0f, 72.0f);
            f.vy = clampf(f.vy + (dy / dist) * 18.0f, -38.0f, 38.0f);
        }
    }
}

bool Scene::tapBubbleCat(float x, float y) {
    if (isNightlightMode() || !bubbleCat.active || bubbleCat.popped || bubbleCat.prePop) return false;
    float px = 0.0f, py = 0.0f;
    fishParallaxOffset(0.52f, px, py);
    const float cx = bubbleCat.x + bubbleCat.recoilX + px;
    const float cy = bubbleCat.y + bubbleCat.recoilY + py;
    const float dx = x - cx, dy = y - cy;
    constexpr float hitR = 44.0f;
    if (dx * dx + dy * dy > hitR * hitR) return false;

    bubbleCat.exiting = false;
    bubbleCat.stayLeft = std::max(bubbleCat.stayLeft, 10.0f);
    if (bubbleCat.pokeCount < 3u) ++bubbleCat.pokeCount;

    spawnBubbleCatFx(3, x, y, 0.0f, 0.0f, 0.50f, 3.5f);
    const float dl = std::max(1.0f, hypotf(dx, dy));
    bubbleCat.pokeDirX = clampf(dx / dl, -1.0f, 1.0f);
    bubbleCat.pokeDirY = clampf(dy / dl, -1.0f, 1.0f);

    if (bubbleCat.pokeCount >= 3u) {
        // Flee smoothly away from tap side (or toward nearer edge if tapped dead-center)
        if (fabsf(dx) > 6.0f) bubbleCat.fleeLeft = (dx > 0.0f);
        else bubbleCat.fleeLeft = (bubbleCat.x < float(W) * 0.5f);
        beginBubbleCatPrePop();
        return true;
    }

    const float push = (bubbleCat.pokeCount == 1u) ? 58.0f : 82.0f;
    bubbleCat.recoilVx -= bubbleCat.pokeDirX * push;
    bubbleCat.recoilVy -= bubbleCat.pokeDirY * push * 0.65f;
    bubbleCat.wobbleVel += (bubbleCat.pokeCount == 1u) ? 2.6f : 3.9f;

    if (bubbleCat.pokeCount == 1u) {
        bubbleCat.poke1Timer = 2.05f;
        bubbleCat.nervousLeft = 5.0f;
        emitSoundAt(SoundEvent::PetPurr, cx);
        spawnBubbleCatFx(2, cx + bubbleCat.pokeDirX * 18.0f, cy - 34.0f,
                         bubbleCat.pokeDirX * 5.0f, -15.0f, 1.55f, 1.0f);
    } else {
        bubbleCat.poke1Timer = 0.0f;
        bubbleCat.nervousLeft = 6.0f;
        emitSoundAt(SoundEvent::KeepyBoop, cx);
    }

    const int nb = (bubbleCat.pokeCount == 1u) ? 5 : 9;
    for (int i = 0; i < nb; ++i) {
        const float ang = catRandf() * 6.2831853f;
        spawnBubbleCatFx(0, cx + fastCos(ang) * 32.0f, cy + fastSin(ang) * 30.0f,
                         fastCos(ang) * (16.0f + catRandf() * 20.0f), -16.0f - catRandf() * 22.0f,
                         0.90f + catRandf() * 0.55f, 1.5f + catRandf() * 1.8f);
    }
    return true;
}




