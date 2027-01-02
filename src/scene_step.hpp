// Pocket Crayon Aquarium — Real-time simulation step, wonders, social theater & 7x24 clock rebase
void Scene::rebaseTimeClock(float shift) {
    if (!isfinite(shift) || shift <= 0.0f) return;
    // Shift all active timestamps by -shift so 32-bit float `time` stays in [0, 86400s) with
    // full sub-millisecond precision forever on continuous 7x24 runs!
    auto shiftUntil = [&](float &v, float inactive = -10.0f) {
        if (v > time) v -= shift;
        else if (v > inactive) v = inactive;
    };
    auto shiftOptionalFuture = [&](float &v, float inactive) {
        if (v > inactive) {
            v = (v > time) ? std::max(inactive + 0.001f, v - shift) : inactive;
        }
    };
    auto shiftElapsedStart = [&](float &v, float inactive = -10.0f) {
        if (v > inactive) v = std::max(inactive, v - shift);
    };
    auto wrapPhase = [](float &ph) {
        constexpr float Period = 62.831853f; // 10 * 2pi preserves sub-harmonics like 0.5*ph or 0.2*ph!
        if (fabsf(ph) >= Period) {
            ph = fmodf(ph, Period);
            if (ph < 0.0f) ph += Period;
        }
    };

    for (int i = 0; i < N; ++i) {
        auto &f = fish[i];
        shiftUntil(f.nextRest, 0.0f);
        shiftUntil(f.wakeTime, 0.0f);
        shiftUntil(f.fedUntil);
        shiftUntil(f.puffJetUntil);
        shiftOptionalFuture(f.puffBlastAt, 0.0f);
        shiftUntil(f.dizzyUntil);
        shiftUntil(f.reactionUntil);
        shiftUntil(f.scareUntil);
        shiftUntil(f.petCooldown);
        shiftUntil(f.socialUntil);
        shiftUntil(f.moodUntil);
        shiftUntil(f.quirkUntil);
        shiftElapsedStart(f.lastTapAt, -10.0f);
        shiftUntil(f.chewUntil);
        shiftUntil(f.fullUntil);
        shiftUntil(f.sipUntil);
        shiftUntil(f.glassPeekUntil);
        shiftUntil(f.giggleUntil);
        shiftUntil(f.petBlissUntil);
        shiftUntil(f.camoUntil);
        shiftUntil(f.crownGlintUntil);
        shiftOptionalFuture(f.tailLookBackAt, 0.0f);
        shiftOptionalFuture(f.morningYawnAt, 0.0f);
        wrapPhase(f.phase);
        wrapPhase(f.gaitPhase);
        wrapPhase(f.breathePhase);
    }
    for (auto &fd : food) {
        if (!fd.active) continue;
        shiftUntil(fd.readyAt, 0.0f);
        shiftUntil(fd.nudgeCooldown, 0.0f);
        if (fd.settledAt >= 0.0f) fd.settledAt -= shift;
    }
    for (auto &bb : bigBubbles) {
        if (!bb.active) continue;
        shiftUntil(bb.bounceCooldown, 0.0f);
    }
    for (auto &e : eels) {
        shiftUntil(e.hideUntil);
        shiftUntil(e.nibbleUntil);
        wrapPhase(e.phase);
    }
    for (auto &b : babies) {
        shiftUntil(b.petJoinUntil);
        shiftUntil(b.spinUntil);
        shiftUntil(b.wanderUntil);
        shiftUntil(b.happyUntil);
        wrapPhase(b.phase);
    }
    shiftUntil(dropIn.moodUntil);
    wrapPhase(dropIn.phase);
    wrapPhase(visitor.phase);
    shiftUntil(mermaidCooldown);
    shiftUntil(visitorCooldown);
    shiftUntil(discoveryUntil);
    shiftUntil(cavePeekUntil);
    shiftUntil(clamOpenUntil);
    shiftUntil(crabShyUntil);
    shiftUntil(crabWaveUntil);
    shiftUntil(crabFullUntil);
    shiftUntil(crabStreakResetAt);
    shiftUntil(treasureBannerUntil);
    shiftUntil(nextEelRelocateAt, 0.0f);
    shiftUntil(lantern.pulseUntil, -1.0f);
    shiftUntil(lantern.stayUntil, -1.0f);
    shiftUntil(lantern.nextDepthAt, 0.0f);
    wrapPhase(lantern.phase);
    shiftUntil(chestOpenUntil, -1.0f);
    shiftUntil(chestBannerUntil, -1.0f);
    shiftUntil(shortDoneUntil, -1.0f);
    shiftUntil(hermit.hideUntil, -1.0f);
    shiftOptionalFuture(hermit.inspectUntil, -1.0f);
    shiftUntil(hermit.danceUntil, -1.0f);
    shiftUntil(hermitBannerUntil, -1.0f);
    shiftUntil(starWishBannerUntil, -1.0f);
    shiftUntil(laserUntil, -1.0f);
    shiftElapsedStart(breathStart, -10.0f);
    shiftUntil(breathUntil, -1.0f);
    shiftUntil(bottleNoteCardUntil, -1.0f);
    shiftUntil(namePopupUntil, -1.0f);
    shiftUntil(badgeBannerUntil, -1.0f);
    shiftUntil(studioSyncedUntil, -1.0f);
    shiftUntil(backupRestoredUntil, -1.0f);
    shiftUntil(luckyPearlBannerUntil);
    shiftUntil(hydrateDoneUntil);
    shiftUntil(bubbleComboUntil);
    shiftUntil(rallyUntil);
    shiftUntil(pomoDoneUntil);
    shiftUntil(breakDoneUntil, -1.0f);
    shiftElapsedStart(lastWaterTapTime, -10.0f);
    shiftUntil(feedSpreeUntil, -1.0f);
    shiftUntil(deskKnockUntil, -1.0f);
    shiftElapsedStart(snowglobeStart, -10.0f);
    shiftUntil(snowglobeUntil, -1.0f);
    shiftUntil(hudPeekUntil);
    shiftUntil(musicSessionUntil);
    shiftUntil(musicDoneUntil);
    shiftUntil(mistWipeSfxUntil);
    shiftUntil(paradeNextBubble, 0.0f);
    shiftUntil(mistCleanUntil);
    shiftUntil(mistBonusUntil);
    shiftUntil(begAttentionUntil);
    shiftUntil(dailyGoalBannerUntil);
    shiftUntil(randomBannerUntil);
    shiftUntil(cacheClearedUntil);
    shiftUntil(greetingUntil);
    shiftUntil(syncBannerUntil);
    shiftUntil(airBannerUntil, -1.0f);
    shiftUntil(chimeWindowUntil, -1.0f);
    shiftUntil(chimeConcertUntil, -1.0f);
    shiftUntil(alarmWakeBannerUntil, -1.0f);
    shiftUntil(snail.tuckedUntil, -1.0f);
    shiftUntil(snail.cleanBannerUntil, -1.0f);
    shiftUntil(snail.nibbleUntil, -1.0f);
    shiftUntil(snail.frontStayUntil, -1.0f);
    shiftUntil(waveGreetUntil, -1.0f);
    shiftElapsedStart(waveWindowStart, -10.0f);
    shiftUntil(crownGiftCooldown, 0.0f);
    shiftUntil(moonRippleUntil, -1.0f);
    shiftElapsedStart(lastMoonTapAt, -10.0f);
    shiftUntil(surfaceSkimSfxUntil, -1.0f);
    for (auto &c : charms) {
        shiftUntil(c.glintUntil, -1.0f);
        wrapPhase(c.flutterPhase);
    }
    wrapPhase(snail.wavePhase);
    shiftUntil(boat.bannerUntil, -1.0f);
    wrapPhase(boat.phase);
    shiftUntil(bestieBannerUntil, -1.0f);
    shiftOptionalFuture(hideSeek.endAt, -1.0f);
    shiftUntil(hideSeek.bannerUntil, -1.0f);
    shiftUntil(hideSeek.nextClueBubble, 0.0f);
    shiftUntil(currentWaveBannerUntil, -1.0f);
    shiftElapsedStart(swipeStartAt, -10.0f);
    shiftUntil(crabHermitMeetUntil, -1.0f);
    shiftUntil(snailFishMeetUntil, -1.0f);
    shiftUntil(paradeBannerUntil, -1.0f);
    shiftUntil(fortuneBannerUntil, -1.0f);
    shiftUntil(pearlBannerUntil, -1.0f);
    wrapPhase(pearl.rot);
    shiftUntil(focusRewardBannerUntil, -1.0f);
    shiftUntil(favGreetBannerUntil, -1.0f);
    shiftUntil(feedAnticipateUntil, -1.0f);
    shiftUntil(snapSavedBannerUntil, -1.0f);
    shiftUntil(iceFloeTapResetAt, -1.0f);
    shiftUntil(iceBoopApproachUntil, -1.0f);
    shiftOptionalFuture(stormThunderAt, -1.0f);
    shiftUntil(usbBannerUntil, -1.0f);
    shiftUntil(brightnessOsdUntil, -1.0f);
    shiftUntil(eggs.jiggleUntil, -1.0f);
    shiftUntil(ecoBannerUntil, -1.0f);
    shiftUntil(jukeBannerUntil, -1.0f);
    shiftUntil(pcNoticeUntil, -1.0f);
    shiftUntil(crabWakeUntil, -1.0f);
    shiftUntil(hermitWakeUntil, -1.0f);
    shiftUntil(hermitFullUntil, -1.0f);
    shiftUntil(nightlightBoostUntil, -1.0f);
    shiftUntil(gentleKnockBannerUntil, -1.0f);
    shiftUntil(ringDiveBannerUntil, -1.0f);
    shiftUntil(noseKissBannerUntil, -1.0f);
    shiftUntil(nightlightToneBannerUntil, -1.0f);
    shiftUntil(lotusBannerUntil, -1.0f);
    shiftUntil(lotusDflyUntil, -1.0f);
    shiftUntil(awayDiaryUntil, -1.0f);
    for (auto &lf : autumnLeaves) wrapPhase(lf.phase);
    for (auto &h : fry) {
        shiftUntil(h.spinUntil, -1.0f);
        shiftUntil(h.curiousUntil, -1.0f);
        wrapPhase(h.phase);
    }
    wrapPhase(waterWavePhase);
    wrapPhase(school.phase);
    if (ambientTime >= 6283.1853f) ambientTime = fmodf(ambientTime, 6283.1853f);
    if (musicBeatClock >= 628.31853f) musicBeatClock = fmodf(musicBeatClock, 628.31853f);

    time = std::max(0.0f, time - shift);
    ++clockRebases;
}

void Scene::step(float dt) {
    if (!isfinite(dt) || dt <= 0) return;
    dt = clampf(dt, 0, .1f);
    if (time >= 86400.0f) rebaseTimeClock(86400.0f);
    time += dt;
    // Periodically bound fast-growing phase angles on multi-day runs to keep full float precision!
    constexpr float PhaseWrap = 628.31853f; // 100 * 2pi
    if (waterWavePhase >= PhaseWrap) waterWavePhase -= PhaseWrap;
    if (school.phase >= PhaseWrap) school.phase -= PhaseWrap;
    if (boat.phase >= PhaseWrap) boat.phase -= PhaseWrap;
    if (snail.wavePhase >= PhaseWrap) snail.wavePhase -= PhaseWrap;
    if (fabsf(pearl.rot) >= PhaseWrap) pearl.rot = fmodf(pearl.rot, PhaseWrap);
    if (ambientTime >= 6283.1853f) ambientTime -= 6283.1853f;
    for (int i = 0; i < activeFishCount; ++i) {
        if (fish[i].phase >= PhaseWrap) fish[i].phase -= PhaseWrap;
        if (fish[i].gaitPhase >= PhaseWrap) fish[i].gaitPhase -= PhaseWrap;
        if (fish[i].breathePhase >= PhaseWrap) fish[i].breathePhase -= PhaseWrap;
    }
    bool evacuatingCave = false;
    for (int i = 0; i < activeFishCount; ++i) evacuatingCave |= fish[i].activity == FishActivity::LeaveCave;
    if (!caveDragged && !evacuatingCave) {
        caveExitX = caveX - CaveExitOffset;
        caveExitY = caveY - 4;
    }
    if (caveSettling) {
        const float targetY = caveTargetY;
        const float acceleration = caveYFloat < targetY ? 180.0f : -120.0f;
        caveFallVelocity += (acceleration - caveFallVelocity * 3.0f) * dt;
        caveYFloat += caveFallVelocity * dt;
        caveY = int(caveYFloat + 0.5f);
        const bool crossed = (caveYFloat <= targetY && caveFallVelocity < 0)
                          || (caveYFloat >= targetY && caveFallVelocity > 0);
        if (crossed || fabsf(caveYFloat - targetY) < .5f) {
            caveYFloat = targetY;
            caveY = int(targetY + 0.5f);
            caveFallVelocity = 0;
            caveSettling = false;
            emitSoundAt(SoundEvent::SandDrop, float(caveX));
            spawnSandBurst(float(caveX), float(caveY + 23), 4, 20.0f);
            spawnTrailDot(float(caveX - 18), float(caveY + 20), -10.0f, -12.0f, 3);
            spawnTrailDot(float(caveX + 18), float(caveY + 20), 10.0f, -12.0f, 2);
        }
    }
    for (int plant = 0; plant < 2; ++plant) {
        if (!waterPlantSettling[plant]) continue;
        const float targetY = waterPlantTargetY[plant];
        const float acceleration = waterPlantY[plant] < targetY ? 150.0f : -105.0f;
        waterPlantFallVelocity[plant] += (acceleration - waterPlantFallVelocity[plant] * 2.7f) * dt;
        waterPlantY[plant] += waterPlantFallVelocity[plant] * dt;
        const bool crossed = (waterPlantY[plant] <= targetY && waterPlantFallVelocity[plant] < 0)
                          || (waterPlantY[plant] >= targetY && waterPlantFallVelocity[plant] > 0);
        if (crossed || fabsf(waterPlantY[plant] - targetY) < .5f) {
            waterPlantY[plant] = targetY;
            waterPlantFallVelocity[plant] = 0;
            waterPlantSettling[plant] = false;
            emitSoundAt(SoundEvent::SandDrop, float(waterPlantX[plant]));
            spawnSandBurst(float(waterPlantX[plant]), float(waterPlantY[plant]), 2, 12.0f);
            spawnTrailDot(float(waterPlantX[plant]), float(waterPlantY[plant] - 4), 0.0f, -12.0f, 2);
        }
    }
    for (int patch = 0; patch < GrassCount; ++patch) {
        if (!grassSettling[patch]) continue;
        // Water resistance slows the return so lifted grass visibly sinks onto the real sand contour at x!
        const float targetY = grassTargetY[patch];
        const float acceleration = grassY[patch] < targetY ? 180.0f : -120.0f;
        grassFallVelocity[patch] += (acceleration - grassFallVelocity[patch] * 3.0f) * dt;
        grassY[patch] += grassFallVelocity[patch] * dt;
        const bool crossedRest = (grassY[patch] <= targetY && grassFallVelocity[patch] < 0)
                              || (grassY[patch] >= targetY && grassFallVelocity[patch] > 0);
        if (crossedRest || fabsf(grassY[patch] - targetY) < 0.5f) {
            grassY[patch] = targetY;
            grassFallVelocity[patch] = 0;
            grassSettling[patch] = false;
            const float rootY = grassY[patch] + float(grassRootOffset(patch));
            emitSoundAt(SoundEvent::SandDrop, float(grassX[patch]));
            spawnSandBurst(float(grassX[patch]), rootY + 2.0f, 3, 14.0f);
            spawnTrailDot(float(grassX[patch] - 10), rootY - 2.0f, -8.0f, -12.0f, 2);
            spawnTrailDot(float(grassX[patch] + 10), rootY - 2.0f, 8.0f, -12.0f, 2);
        }
    }
    // Water-resistance settling for lifted Pearl Clam, Sea Anemone, Sand Crab, and Seabed Charm!
    auto settleProp = [&](bool &settling, float &px, float &py, float &vel, float targetY, float accel, float drag) {
        if (!settling) return;
        const float acc = py < targetY ? accel : -120.0f;
        vel += (acc - vel * drag) * dt;
        py += vel * dt;
        const bool crossed = (py <= targetY && vel < 0.0f) || (py >= targetY && vel > 0.0f);
        if (crossed || fabsf(py - targetY) < 0.5f) {
            py = targetY;
            vel = 0.0f;
            settling = false;
            emitSoundAt(SoundEvent::SandDrop, px);
            spawnSandBurst(px, py, 3, 14.0f);
            spawnTrailDot(px - 8.0f, py - 4.0f, -8.0f, -12.0f, 2);
            spawnTrailDot(px + 8.0f, py - 4.0f, 8.0f, -12.0f, 2);
        }
    };
    settleProp(clamSettling, clamX, clamY, clamFallVelocity, clamTargetY, 175.0f, 3.2f);
    settleProp(anemoneSettling, anemoneX, anemoneY, anemoneFallVelocity, anemoneTargetY, 170.0f, 3.3f);
    settleProp(crabSettling, crabX, crabY, crabFallVelocity, crabTargetY, 150.0f, 3.4f);
    for (int ci = 0; ci < SeabedCharmCount; ++ci) {
        auto &c = charms[ci];
        if (!isCharmEquipped(uint8_t(ci))) {
            c.settling = false;
            c.settleBounce = 0.0f;
            continue;
        }
        if (c.settleBounce > 0.0f) c.settleBounce = std::max(0.0f, c.settleBounce - dt * 2.8f);
        if (c.settling) {
            // v27.1/v33.0 Silky underwater S-curve flutter drop landing strictly ON the real 3D sand contour at c.x!
            const float minSandY = sandMidSlopeY(c.x) + 1.5f;
            const float tgtY = clampf(c.targetY, minSandY, 232.0f);
            const float acc = c.y < tgtY ? 165.0f : -120.0f;
            c.fallVelocity += (acc - c.fallVelocity * 3.2f) * dt;
            c.y += c.fallVelocity * dt;
            c.flutterPhase += dt * 5.8f;
            c.x = clampf(c.x + (fastCos(c.flutterPhase) * 14.0f + tiltX * 18.0f) * dt, 24.0f, float(W - 24));
            c.bubbleCd -= dt;
            if (c.bubbleCd <= 0.0f && c.y < tgtY - 12.0f) {
                c.bubbleCd = 0.24f;
                spawnTrailDot(c.x + fastSin(c.flutterPhase) * 3.0f, c.y - 5.0f,
                              -fastCos(c.flutterPhase) * 4.0f, -15.0f, 1);
            }
            const bool crossed = (c.y <= tgtY && c.fallVelocity < 0.0f) ||
                                 (c.y >= tgtY && c.fallVelocity > 0.0f);
            if (crossed || fabsf(c.y - tgtY) < 0.5f) {
                c.y = tgtY;
                c.targetY = tgtY;
                c.fallVelocity = 0.0f;
                c.settling = false;
                c.settleBounce = 1.0f;
                emitSoundAt(SoundEvent::SandDrop, c.x);
                spawnSandBurst(c.x, c.y + 3.0f, 3, 14.0f);
                spawnTrailDot(c.x - 8.0f, c.y - 4.0f, -8.0f, -12.0f, 2);
                spawnTrailDot(c.x + 8.0f, c.y - 4.0f, 8.0f, -12.0f, 2);
            }
        } else if (draggedCharmIdx != ci && fabsf(tiltX) > 0.34f && (ci == 0 || ci == 3) && c.animAge < 0.0f) {
            // Steep glass-bowl tilt gently slides/rolls Starfish & Mini Drift Bottle downhill along sand contour!
            c.x = clampf(c.x + tiltX * 22.0f * dt, 26.0f, float(W - 26));
            c.y = std::max(c.y, sandMidSlopeY(c.x) + 1.5f);
            c.targetY = c.y;
        }
    }
    // Gentle 24px anti-overlap repulsion between settled placed charms so they always stay airy & distinct!
    for (int a = 0; a < SeabedCharmCount; ++a) {
        if (!isCharmEquipped(uint8_t(a)) || charms[a].settling || draggedCharmIdx == a || charms[a].animAge >= 0.0f) continue;
        for (int b = a + 1; b < SeabedCharmCount; ++b) {
            if (!isCharmEquipped(uint8_t(b)) || charms[b].settling || draggedCharmIdx == b || charms[b].animAge >= 0.0f) continue;
            const float dx = charms[b].x - charms[a].x;
            if (fabsf(dx) < 24.0f) {
                const float pushDir = dx >= 0.0f ? 1.0f : -1.0f;
                const float stepPx = 18.0f * dt;
                charms[a].x = clampf(charms[a].x - pushDir * stepPx, 26.0f, float(W - 26));
                charms[b].x = clampf(charms[b].x + pushDir * stepPx, 26.0f, float(W - 26));
            }
        }
    }
    // Strict invariant: NEVER show a cave-peeking head unless that exact fish is still Hidden inside the cave!
    if (time < cavePeekUntil) {
        const bool validPeek = !caveDragged && !caveSettling &&
                               cavePeekFishIdx >= 0 && cavePeekFishIdx < activeFishCount &&
                               fish[cavePeekFishIdx].activity == FishActivity::Hidden &&
                               fish[cavePeekFishIdx].species == cavePeekSpecies;
        if (!validPeek) {
            cavePeekUntil = 0.0f;
            cavePeekFishIdx = -1;
        }
    } else if (cavePeekFishIdx >= 0) {
        cavePeekFishIdx = -1;
    }
    const float quietTarget = quiet ? 1.0f : 0.0f;
    quietBlend += (quietTarget - quietBlend) * std::min(1.0f, dt * 2.6f);
    if (fabsf(quietTarget - quietBlend) < .002f) quietBlend = quietTarget;
    ambientTime += dt * (1 - .62f * quietBlend);
    const float light = daylightTarget * (1 - .82f * quietBlend);
    daylight += (light - daylight) * dt * 1.6f;
    warmGlow += (warmGlowTarget - warmGlow) * dt * 1.5f;
    if (fabsf(warmGlowTarget - warmGlow) < .002f) warmGlow = warmGlowTarget;
    disturbance = std::max(0.0f, disturbance - dt * .88f);
    tankTrickCooldown = std::max(0.0f, tankTrickCooldown - dt);
    const float windBoost = liveWeather == WeatherKind::Windy ? 1.85f : 1.0f;
    waterWavePhase += dt * (2.6f * windBoost + disturbance * 4.5f);
    // v25.0 Dramatic glass-bowl gravity-driven waterline tilt & wave slosh + 6-axis gyro liquid inertia!
    const float targetSlosh = clampf(108.0f * tiltX + 30.0f * gyroFeedX, -68.0f, 68.0f);
    sloshVelocity += (34.0f * (targetSlosh - slosh) - 4.4f * sloshVelocity + 96.0f * gyroFeedX) * dt;
    slosh = clampf(slosh + sloshVelocity * dt, -88.0f, 88.0f);
    if (fabsf(tiltX) < 0.001f && fabsf(gyroFeedX) < 0.001f &&
        fabsf(slosh) < 0.04f && fabsf(sloshVelocity) < 0.04f) {
        slosh = 0.0f;
        sloshVelocity = 0.0f;
    }
    // Smooth underwater drag current driven by waterline slosh velocity so seaweed/bubbles whip with waves
    // and rebound immediately when water bounces off the glass walls.
    const float targetCurrent = clampf(sloshVelocity * 0.16f, -26.0f, 26.0f);
    waterCurrentX += (targetCurrent - waterCurrentX) * std::min(1.0f, dt * 11.0f);
    if (fabsf(sloshVelocity) < 0.05f && fabsf(waterCurrentX) < 0.02f) {
        waterCurrentX = 0.0f;
    }
    // v29.2 Forward/backward spring-damper liquid pitch surge (nodding top back opens 3D water plane; forward surges ceiling!)
    const float targetPitchSlosh = clampf(44.0f * tiltY + 14.0f * gyroFeedY, -18.0f, 44.0f);
    pitchSloshVelocity += (30.0f * (targetPitchSlosh - pitchSlosh) - 4.6f * pitchSloshVelocity + 52.0f * gyroFeedY) * dt;
    pitchSlosh = clampf(pitchSlosh + pitchSloshVelocity * dt, -26.0f, 56.0f);
    if (fabsf(tiltY) < 0.001f && fabsf(gyroFeedY) < 0.001f &&
        fabsf(pitchSlosh) < 0.04f && fabsf(pitchSloshVelocity) < 0.04f) {
        pitchSlosh = 0.0f;
        pitchSloshVelocity = 0.0f;
    }
    // v29.4 True 3D Front-to-Back Surface Floater Depth Physics (tilting backward slides floaters toward back wall z->0!)
    // Light free floaters (boat, leaves, duckweed, frost wafers) glide eagerly; heavy Arctic ice floe has keel inertia;
    // stem-rooted water lilies pull back smoothly under flexible underwater stem tension!
    {
        const float freeTarget = clampf(0.58f - tiltY * 0.84f - pitchSloshVelocity * 0.0045f, 0.06f, 0.95f);
        floaterZv += (5.8f * (freeTarget - floaterZ) - 3.6f * floaterZv) * dt;
        floaterZ = clampf(floaterZ + floaterZv * dt, 0.04f, 0.97f);

        const float iceTarget = clampf(0.56f - tiltY * 0.70f - pitchSloshVelocity * 0.0032f, 0.14f, 0.92f);
        iceFloeZv += (3.4f * (iceTarget - iceFloeZ) - 2.9f * iceFloeZv) * dt;
        iceFloeZ = clampf(iceFloeZ + iceFloeZv * dt, 0.10f, 0.95f);

        const float lotusTarget = clampf(0.58f - tiltY * 0.52f - pitchSloshVelocity * 0.0024f, 0.24f, 0.88f);
        lotusZv += (4.4f * (lotusTarget - lotusZ) - 3.3f * lotusZv) * dt;
        lotusZ = clampf(lotusZ + lotusZv * dt, 0.20f, 0.92f);

        if (fabsf(tiltY) < 0.001f && fabsf(gyroFeedY) < 0.001f) {
            if (fabsf(floaterZ - 0.58f) < 0.003f && fabsf(floaterZv) < 0.005f) { floaterZ = 0.58f; floaterZv = 0.0f; }
            if (fabsf(iceFloeZ - 0.56f) < 0.003f && fabsf(iceFloeZv) < 0.005f) { iceFloeZ = 0.56f; iceFloeZv = 0.0f; }
            if (fabsf(lotusZ - 0.58f) < 0.003f && fabsf(lotusZv) < 0.005f) { lotusZ = 0.58f; lotusZv = 0.0f; }
        }
    }
    // v29.3 Spatial Stereo Liquid Slosh Acoustic Cue (gentle low-passed water lap when tilting smoothly!)
    if (waterLapCd > 0.0f) waterLapCd = std::max(0.0f, waterLapCd - dt);
    if (!quiet && disturbance < 0.05f && waterLapCd <= 0.0f) {
        const float absSV = fabsf(sloshVelocity);
        const float absPV = fabsf(pitchSloshVelocity);
        if (absSV > 26.0f || absPV > 22.0f) {
            const float panX = (absSV >= absPV) ? (sloshVelocity > 0.0f ? 68.0f : 252.0f) : 160.0f;
            emitSoundAt(SoundEvent::WaterLap, panX);
            waterLapCd = 1.15f;
        }
    }
    // v29.3 Interactive Aurora Flat-Topped Arctic Ice Floe drift, tilt glide, wobble & fish keel-boop!
    if (tankTheme == TankTheme::Aurora) {
        if (iceFloeWobble > 0.0f) iceFloeWobble = std::max(0.0f, iceFloeWobble - dt * 1.35f);
        // Float in the clear top-bar window between Battery (x=58) and Clock (x=114) so it stays visible & easy to tap!
        const float restX = 84.0f + fastSin(ambientTime * 0.22f) * 14.0f + slosh * 0.65f;
        iceFloeVx = clampf(iceFloeVx + ((restX - iceFloeX) * 0.65f + tiltX * 16.0f) * dt, -26.0f, 26.0f);
        iceFloeVx *= (1.0f - std::min(0.45f, dt * 1.15f));
        iceFloeX = clampf(iceFloeX + iceFloeVx * dt, 46.0f, 226.0f);
        // v29.5 Aurora Ice Floe x Beluga / Ice Sea Angel SpyHop Keel-Boop Easter Egg!
        if (iceBoopFishIdx >= 0) {
            if (iceBoopFishIdx >= activeFishCount || time >= iceBoopApproachUntil ||
                fish[iceBoopFishIdx].activity != FishActivity::Swim) {
                iceBoopFishIdx = -1;
                iceBoopApproachUntil = -1.0f;
            } else {
                auto &bf = fish[iceBoopFishIdx];
                const float iceSurfY = waterSurfaceYAtDepth(iceFloeX, iceFloeZ);
                const float targetX = clampf(iceFloeX, 34.0f, float(W - 34));
                const float targetY = clampf(iceSurfY + 22.0f, 38.0f, 120.0f);
                const float dx = targetX - bf.x, dy = targetY - bf.y;
                if (dx * dx + dy * dy > 14.0f * 14.0f) {
                    const float pull = std::min(1.0f, dt * 4.5f);
                    bf.vx += (clampf(dx * 1.4f, -48.0f, 48.0f) - bf.vx) * pull;
                    bf.vy += (clampf(dy * 1.4f, -42.0f, 42.0f) - bf.vy) * pull;
                    bf.zTarget = clampf(iceFloeZ + 0.15f, 0.35f, 0.88f);
                } else {
                    // Arrived right beneath the flat-topped Arctic ice floe: SpyHop head-boop + crystalline Bubble Ring!
                    triggerFishTrick(FishQuirk::SpyHop, iceBoopFishIdx);
                    iceFloeWobble = 1.0f;
                    iceFloeZv = clampf(iceFloeZv - 0.35f, -1.1f, 1.1f);
                    iceFloeVx = clampf(iceFloeVx + (bf.facing >= 0.0f ? 10.0f : -10.0f), -24.0f, 24.0f);
                    addAffection(bf.species, 3);
                    setFishMood(bf, FishMood::Heart, 2.2f);
                    spawnBubbleRing(clampf(iceFloeX, 32.0f, float(W - 32)), clampf(iceSurfY + 18.0f, 34.0f, 118.0f),
                                    bf.facing >= 0.0f ? 26.0f : -26.0f);
                    for (int k = 0; k < 4; ++k) {
                        spawnTrailDot(clampf(iceFloeX + float(k - 1) * 6.0f, 16.0f, float(W - 16)),
                                      clampf(iceSurfY + 6.0f, 16.0f, 112.0f), float(k - 1) * 5.0f, 9.0f, 2);
                    }
                    emitSoundAt(bf.species == 20 ? SoundEvent::BelugaRing : SoundEvent::SurfaceKiss, iceFloeX);
                    iceBoopFishIdx = -1;
                    iceBoopApproachUntil = -1.0f;
                    iceBoopCooldown = 12.0f;
                }
            }
        }
        if (iceBoopCooldown > 0.0f) iceBoopCooldown = std::max(0.0f, iceBoopCooldown - dt);
        if (!quiet && iceBoopCooldown <= 0.0f) {
            const float iceSurfY = waterSurfaceYAtDepth(iceFloeX, iceFloeZ);
            for (int i = 0; i < activeFishCount; ++i) {
                auto &f = fish[i];
                if (f.activity != FishActivity::Swim) continue;
                if (fabsf(f.x - iceFloeX) <= 24.0f && f.y <= iceSurfY + 34.0f) {
                    iceBoopCooldown = 16.0f;
                    iceFloeWobble = 0.72f;
                    iceFloeVx = clampf(iceFloeVx + (f.vx >= 0.0f ? 9.0f : -9.0f), -24.0f, 24.0f);
                    setFishMood(f, FishMood::Note, 1.6f);
                    for (int k = 0; k < 2; ++k) {
                        spawnTrailDot(iceFloeX + float(k ? 6 : -6), clampf(iceSurfY + 8.0f, 16.0f, 108.0f),
                                      float(k ? 5 : -5), 9.0f, 1);
                    }
                    emitSoundAt(SoundEvent::SurfaceKiss, iceFloeX);
                    break;
                }
            }
        }
    }
    // Smooth IMU 3D Parallax Window offset (strictly 0 at rest so flat touch & pixels remain untouched!).
    const float targetPx = clampf(tiltX * 1.15f + gyroFeedX * 0.28f, -1.0f, 1.0f);
    const float targetPy = clampf(tiltY * 1.25f + gyroFeedY * 0.28f, -1.0f, 1.0f);
    parallaxX += (targetPx - parallaxX) * std::min(1.0f, dt * 6.0f);
    parallaxY += (targetPy - parallaxY) * std::min(1.0f, dt * 6.0f);
    if (fabsf(tiltX) < 0.001f && fabsf(gyroFeedX) < 0.001f && fabsf(parallaxX) < 0.002f) parallaxX = 0.0f;
    if (fabsf(tiltY) < 0.001f && fabsf(gyroFeedY) < 0.001f && fabsf(parallaxY) < 0.002f) parallaxY = 0.0f;
    if (luckyPearlOrbAge >= 0.0f) {
        luckyPearlOrbAge += dt;
        if (luckyPearlOrbAge >= 2.2f) luckyPearlOrbAge = -1.0f;
    }
    if (photoFrameAge >= 0.0f) {
        photoFrameAge += dt;
        if (photoFrameAge >= 1.55f) photoFrameAge = -1.0f;
    }
    // v27.0 Multi-Charm Independent Animation Clocks (Starfish cartwheel / Scallop chime / Clover / Bottle sticker!)
    for (int ci = 0; ci < SeabedCharmCount; ++ci) {
        auto &c = charms[ci];
        if (c.animAge < 0.0f) continue;
        c.animAge += dt;
        if (ci == 0 && c.animAge <= 0.80f && draggedCharmIdx != ci && !c.settling) {
            c.x = clampf(c.x + float(c.rollDir) * 26.0f * dt, 30.0f, float(W - 30));
            if (fmodf(c.animAge * 8.0f, 1.0f) < dt * 8.0f) {
                spawnTrailDot(c.x, c.y, -float(c.rollDir) * 6.0f, -8.0f, 1);
            }
        }
        const float maxDur = (ci == 3) ? 1.65f : 1.10f;
        if (c.animAge >= maxDur) c.animAge = -1.0f;
    }
    rippleTime = std::max(0.0f, rippleTime - dt);
    clamBounce = std::max(0.0f, clamBounce - dt * 2.8f);
    crabHop = std::max(0.0f, crabHop - dt * 2.6f);
    caveKnockBounce = std::max(0.0f, caveKnockBounce - dt * 3.4f);
    anemoneBounce = std::max(0.0f, anemoneBounce - dt * 2.8f);
    stirEnergy = std::max(0.0f, stirEnergy - dt * (stirring ? 0.35f : 2.8f));
    if (stirring) {
        stirHoldTime += dt;
    } else {
        stirHoldTime = 0.0f;
        stirVx *= std::max(0.0f, 1.0f - dt * 5.0f);
        stirVy *= std::max(0.0f, 1.0f - dt * 5.0f);
    }
    // Gentle swirling Finger-Circle Water Vortex lifecycle & bubble-burst finish!
    if (vortexTimer > 0.0f) {
        vortexTimer = std::max(0.0f, vortexTimer - dt);
        vortexAngle += dt * 4.4f * vortexDir;
        if (vortexAngle > 6.2831853f) vortexAngle -= 6.2831853f;
        else if (vortexAngle < -6.2831853f) vortexAngle += 6.2831853f;
        const float goalStr = vortexTimer > 0.9f ? 1.0f : clampf(vortexTimer / 0.9f, 0.0f, 1.0f);
        vortexStrength += (goalStr - vortexStrength) * clampf(dt * 4.5f, 0.0f, 1.0f);
        if (vortexTimer <= 0.0f) {
            vortexStrength = 0.0f;
            // Dissolve gently into a cluster of crystal rising bubbles & sparkles!
            for (int k = 0; k < 4; ++k) {
                const float ang = float(k) * 1.5708f + 0.4f;
                spawnBigBubble(clampf(vortexCx + fastCos(ang) * 16.0f, 20.0f, float(W - 20)),
                               clampf(vortexCy + fastSin(ang) * 10.0f, 44.0f, 184.0f),
                               5.2f + float(k % 2) * 1.2f, uint8_t(k % 3));
            }
            for (int k = 0; k < 6; ++k) {
                const float ang = float(k) * 1.0472f;
                spawnTrailDot(vortexCx + fastCos(ang) * 12.0f, vortexCy + fastSin(ang) * 8.0f,
                              fastCos(ang) * 12.0f, -12.0f + fastSin(ang) * 6.0f, 2);
            }
        }
    } else {
        vortexStrength = std::max(0.0f, vortexStrength - dt * 3.0f);
    }
    // Giant pearl clam gently emits big iridescent play bubbles while open.
    if (time < clamOpenUntil) {
        clamBubbleTimer -= dt;
        if (clamBubbleTimer <= 0.0f) {
            clamBubbleTimer = 0.85f;
            const float jitter = float(int(random() % 17) - 8);
            spawnBigBubble(clamX + jitter, clamY - 22.0f,
                           6.0f + float(random() % 3) * 0.7f, uint8_t(random() % 3));
        }
    } else if (!quiet && ambientTime >= nextAmbientBigBubble) {
        nextAmbientBigBubble = ambientTime + 8.5f;
        spawnBigBubble(clampf(clamX + fastSin(ambientTime) * 28.0f, 22.0f, float(W - 22)), clamY - 14.0f,
                       6.2f, uint8_t(int(ambientTime) % 3));
    }
    for (auto &b : bigBubbles) {
        if (!b.active) continue;
        b.phase += dt * 3.2f;
        if (b.keepyBall) {
            // Bouncy Keepy-Uppy toy bubble ball: drifts with water drag, rebounds off tank walls & lets fish nose-boop!
            b.x += (b.vx + tiltX * 24.0f) * dt;
            if (b.x < 16.0f) { b.x = 16.0f; b.vx = fabsf(b.vx) * 0.8f; }
            else if (b.x > float(W - 16)) { b.x = float(W - 16); b.vx = -fabsf(b.vx) * 0.8f; }
            b.vx *= std::max(0.0f, 1.0f - dt * 1.05f);
            b.vy = clampf(b.vy + 14.0f * dt, -38.0f, 15.0f);
            b.y += b.vy * dt;
            if (b.y > 186.0f) { b.y = 186.0f; b.vy = -18.0f; }
            const float keepyTop = std::max(34.0f, waterSurfaceYAt(b.x) + b.r + 3.0f);
            if (b.y <= keepyTop) { b.y = keepyTop; b.vy = 10.0f; }
            // Check playful fish nose-boop!
            if (time >= b.bounceCooldown) {
                for (int fi = 0; fi < activeFishCount; ++fi) {
                    auto &f = fish[fi];
                    if (f.activity != FishActivity::Swim || f.puffHold > 0.0f) continue;
                    const float dx = b.x - f.x, dy = b.y - f.y;
                    const float hitR = b.r + 13.0f;
                    if (dx * dx + dy * dy <= hitR * hitR) {
                        b.bounceCooldown = time + 0.50f;
                        b.vy = -34.0f;
                        b.vx = clampf(b.vx * 0.35f + (dx >= 0.0f ? 26.0f : -26.0f), -52.0f, 52.0f);
                        b.hue = uint8_t((b.hue + 1) % 3);
                        ++b.keepyHits;
                        f.reactionUntil = std::max(f.reactionUntil, time + 1.5f);
                        f.vy = 10.0f;
                        setFishMood(f, FishMood::Note, 1.6f);
                        spawnPopBurst(b.x, b.y, b.hue);
                        if (b.keepyHits >= 3) {
                            // 3rd fish nose-boop: Heart-Star Rainbow Firework celebration!
                            b.active = false;
                            emitSoundAt(SoundEvent::BubbleComboMax, b.x);
                            spawnShockWave(b.x, b.y, 58.0f, 0.90f, 3);
                            spawnHeart(clampf(b.x - 8.0f, 18.0f, float(W - 18)), std::max(38.0f, b.y - 12.0f));
                            spawnHeart(clampf(b.x + 8.0f, 18.0f, float(W - 18)), std::max(38.0f, b.y - 16.0f));
                            for (int k = 0; k < 5; ++k) {
                                const float ang = float(k) * 1.2566f;
                                spawnPetal(b.x, b.y, fastCos(ang) * 16.0f, fastSin(ang) * 12.0f - 8.0f, uint8_t(k & 1));
                            }
                            for (int pj = 0; pj < activeFishCount; ++pj) {
                                if (fish[pj].activity != FishActivity::Swim) continue;
                                const float pdx = fish[pj].x - b.x, pdy = fish[pj].y - b.y;
                                if (pdx * pdx + pdy * pdy < 96.0f * 96.0f) {
                                    addAffection(fish[pj].species, 4);
                                    setFishMood(fish[pj], FishMood::Heart, 1.8f);
                                }
                            }
                            completeDailyGoal(DailyPlay);
                        } else {
                            emitSoundAt(SoundEvent::KeepyBoop, b.x);
                        }
                        break;
                    }
                }
            }
            continue;
        }
        b.x = clampf(b.x + (fastSin(b.phase) * 9.0f - tiltX * 18.0f + waterCurrentX * 1.15f) * dt, 14, W - 14);
        b.y -= b.vy * dt * (1.0f - 0.45f * quietBlend) * clampf(1.0f - tiltY * 0.25f, 0.72f, 1.32f);
        // v29.5 Pop cleanly right at the real tilted waterline (never float out into empty air!)
        const float bSurfY = waterSurfaceYAt(b.x);
        const float bPopY = std::max(32.0f, bSurfY + b.r * 0.45f + 2.0f);
        if (b.y <= bPopY) {
            if (bSurfY > 18.0f && b.x >= 12.0f && b.x <= float(W - 12)) {
                spawnMiniRipple(b.x, bSurfY + 1.0f);
            }
            b.active = false;
        }
    }
    for (auto &burst : popBursts) {
        if (!burst.active) continue;
        burst.age += dt;
        if (burst.age >= PopBurstLifetime) burst.active = false;
    }
    for (auto &dot : trail) {
        if (!dot.active) continue;
        dot.age += dt;
        dot.x += (dot.vx - tiltX * 10.0f + waterCurrentX * 0.90f) * dt;
        dot.y += (dot.vy - 10.0f + tiltY * 6.0f) * dt;
        dot.vx *= std::max(0.0f, 1.0f - dt * 2.5f);
        if (dot.age >= TrailLifetime) dot.active = false;
    }
    // Periodic Sand Treasure Hunt: spawns a subtly glinting buried starfish/conch/sea-glass in open sand!
    if (!treasure.active) {
        if (!quiet) {
            nextTreasureIn -= dt;
            if (nextTreasureIn <= 0.0f) {
                spawnSandTreasure();
                nextTreasureIn = 95.0f + float(random() % 55);
            }
        }
    } else {
        treasure.age += dt;
        if (treasure.revealed && treasure.age >= 4.8f) {
            treasure.active = false;
            treasure.revealed = false;
            nextTreasureIn = 95.0f + float(random() % 55);
        } else if (!treasure.revealed && treasure.age >= 120.0f) {
            treasure.active = false;
            nextTreasureIn = 75.0f;
        }
    }
    for (int wp = 0; wp < GrassCount; ++wp) {
        plantNourish[wp] = std::max(0.0f, plantNourish[wp] - dt * 0.65f);
        // v25.0 Real damped harmonic spring foliage: organic whip & gentle counter-sway rebound!
        grassFishBrushVel[wp] += (-26.0f * grassFishBrush[wp] - 5.2f * grassFishBrushVel[wp]) * dt;
        grassFishBrush[wp] = clampf(grassFishBrush[wp] + grassFishBrushVel[wp] * dt, -14.0f, 14.0f);
        if (fabsf(grassFishBrush[wp]) < 0.01f && fabsf(grassFishBrushVel[wp]) < 0.02f) {
            grassFishBrush[wp] = 0.0f;
            grassFishBrushVel[wp] = 0.0f;
        }
        waterPlantFishBrushVel[wp] += (-20.0f * waterPlantFishBrush[wp] - 4.4f * waterPlantFishBrushVel[wp]) * dt;
        waterPlantFishBrush[wp] = clampf(waterPlantFishBrush[wp] + waterPlantFishBrushVel[wp] * dt, -16.0f, 16.0f);
        if (fabsf(waterPlantFishBrush[wp]) < 0.01f && fabsf(waterPlantFishBrushVel[wp]) < 0.02f) {
            waterPlantFishBrush[wp] = 0.0f;
            waterPlantFishBrushVel[wp] = 0.0f;
        }
    }
    anemoneFishBrushVel += (-30.0f * anemoneFishBrush - 6.0f * anemoneFishBrushVel) * dt;
    anemoneFishBrush = clampf(anemoneFishBrush + anemoneFishBrushVel * dt, -8.0f, 8.0f);
    if (fabsf(anemoneFishBrush) < 0.01f && fabsf(anemoneFishBrushVel) < 0.02f) {
        anemoneFishBrush = 0.0f;
        anemoneFishBrushVel = 0.0f;
    }
    for (auto &mr : miniRipples) {
        if (!mr.active) continue;
        mr.age += dt;
        if (mr.age >= 0.85f) mr.active = false;
    }
    for (auto &bg : bioGlows) {
        if (!bg.active) continue;
        bg.age += dt;
        bg.x = clampf(bg.x + (bg.vx + tiltX * 20.0f) * dt, 4.0f, float(W - 4));
        bg.y = clampf(bg.y + (bg.vy + fastSin(time * 3.0f + bg.x * 0.1f) * 3.0f) * dt, 24.0f, 206.0f);
        bg.vx *= std::max(0.0f, 1.0f - dt * 2.2f);
        bg.vy *= std::max(0.0f, 1.0f - dt * 1.8f);
        if (bg.age >= 1.35f) bg.active = false;
    }
    // Periodic curious Glass Peeker: a friendly fish gently approaches the front glass (1.09x zoom) to look right at you!
    // --- Stage 2 Living Micro-Ecosystem Updates (Lanternfish, Sunken Chest Bubble Surfing, Hermit Crab, Shooting Star) ---
    // 1. Night-Exclusive Glowing Lanternfish visitor
    const bool isNightNow = quiet || daylight < 0.35f;
    if (lantern.active) {
        lantern.phase += dt * 3.8f;
        lantern.x += lantern.vx * dt;
        // v31.0 Smooth full-depth undulating cruise across upper, mid, and deep water!
        const float minLanternY = std::max(58.0f, waterSurfaceYAt(clampf(lantern.x, 12.0f, float(W - 12))) + 16.0f);
        if (time >= lantern.nextDepthAt) {
            v13Rng = v13Rng * 1664525u + 1013904223u;
            lantern.targetY = clampf(62.0f + float((v13Rng >> 16) % 108u), minLanternY, 172.0f);
            lantern.nextDepthAt = time + 4.5f + float((v13Rng >> 24) % 4u);
        }
        const float dyGlide = (lantern.targetY - lantern.y) * std::min(1.0f, dt * 0.48f);
        lantern.y = clampf(lantern.y + dyGlide + fastSin(lantern.phase * 0.48f) * 8.5f * dt, minLanternY, 174.0f);
        if (time < lantern.stayUntil) {
            if (lantern.x < 34.0f && lantern.vx < 0.0f) lantern.vx = -lantern.vx;
            else if (lantern.x > W - 34.0f && lantern.vx > 0.0f) lantern.vx = -lantern.vx;
        } else {
            if (lantern.x < -38.0f || lantern.x > W + 38.0f) lantern.active = false;
        }
    } else if (isNightNow) {
        lantern.nextIn -= dt;
        if (lantern.nextIn <= 0.0f) {
            spawnLanternfish();
        }
    }
    // 2. Sunken Treasure Chest gravity settle + rising oxygen bubble stream + joyful fish bubble surfing!
    if (chestSettling) {
        const float targetY = chestTargetY;
        const float acc = chestY < targetY ? 280.0f : -160.0f;
        chestFallVelocity = clampf(chestFallVelocity + (acc - chestFallVelocity * 2.2f) * dt, -140.0f, 220.0f);
        chestY += chestFallVelocity * dt;
        const bool crossed = (chestY <= targetY && chestFallVelocity < 0.0f) || (chestY >= targetY && chestFallVelocity > 0.0f);
        if (crossed || fabsf(chestY - targetY) < 0.5f) {
            chestY = targetY;
            chestSettling = false;
            chestFallVelocity = 0.0f;
            emitSoundAt(SoundEvent::SandDrop, chestX);
            spawnSandBurst(chestX, chestY + 2.0f, 4, 18.0f);
            spawnTrailDot(chestX - 8.0f, chestY + 2.0f, -12.0f, -10.0f, 2);
            spawnTrailDot(chestX + 8.0f, chestY + 2.0f, 12.0f, -10.0f, 2);
        }
    }
    if (propEnabled(PropChest)) {
        chestBubbleCd -= dt;
        if (chestBubbleCd <= 0.0f && !chestDragged) {
            const bool open = time < chestOpenUntil;
            chestBubbleCd = open ? 0.24f : (quiet ? 0.85f : 0.46f);
            spawnTrailDot(chestX + fastSin(time * 3.2f) * 2.5f, chestY - (open ? 14.0f : 11.0f),
                          fastSin(time * 2.1f) * 3.0f, open ? -26.0f : -19.0f, open ? 3 : 2);
        }
        for (int i = 0; i < activeFishCount; ++i) {
            auto &f = fish[i];
            if (f.activity != FishActivity::Swim) continue;
            if (fabsf(f.x - chestX) < 17.0f && f.y > 54.0f && f.y < 206.0f && f.puffHold <= 0.0f) {
                f.vy = clampf(f.vy - (time < chestOpenUntil ? 48.0f : 30.0f) * dt, -34.0f, 24.0f);
                if (!quiet && f.quirk == FishQuirk::None && tankTrickCooldown <= 0.0f &&
                    (random() % 1000u) < static_cast<uint32_t>(dt * 85.0f + 0.5f)) {
                    static constexpr FishQuirk surfTricks[3] = {
                        FishQuirk::LoopRoll, FishQuirk::HorizontalTwirl, FishQuirk::DolphinArc
                    };
                    if (triggerFishTrick(surfTricks[random() % 3], i)) {
                        tankTrickCooldown = 9.0f + float(random() % 7);
                        emitSoundAt(SoundEvent::FlipWhoosh, f.x);
                    }
                }
            }
        }
    }
    // 2.5. Seabed Air Stone Bubbler settling, effervescent micro-bubble curtain & playful fish lift!
    if (airStoneSettling) {
        const float targetY = airStoneTargetY;
        const float acc = airStoneY < targetY ? 195.0f : -130.0f;
        airStoneFallVelocity += (acc - airStoneFallVelocity * 2.1f) * dt;
        airStoneY += airStoneFallVelocity * dt;
        const bool crossed = (airStoneY <= targetY && airStoneFallVelocity < 0.0f) || (airStoneY >= targetY && airStoneFallVelocity > 0.0f);
        if (crossed || fabsf(airStoneY - targetY) < 0.5f) {
            airStoneY = targetY;
            airStoneSettling = false;
            airStoneFallVelocity = 0.0f;
            emitSoundAt(SoundEvent::SandDrop, airStoneX);
            spawnSandBurst(airStoneX, airStoneY + 1.0f, 3, 14.0f);
            spawnTrailDot(airStoneX - 7.0f, airStoneY + 1.0f, -10.0f, -9.0f, 2);
            spawnTrailDot(airStoneX + 7.0f, airStoneY + 1.0f, 10.0f, -9.0f, 2);
        }
    }
    auto nextAirRand = [&]() -> uint32_t {
        airRng = airRng * 1664525u + 1013904223u;
        return airRng >> 16;
    };
    const bool usbChargingActive = batUsbHint && batPctHint >= 0 && batPctHint < 100;
    if (propEnabled(PropAirStone) && airStoneMode > 0 && !airStoneDragged) {
        const float rate = (airStoneMode == 2) ? (quiet ? 7.5f : 13.5f) : (quiet ? 3.5f : 6.2f);
        airEmitAccum += dt * rate;
        while (airEmitAccum >= 1.0f) {
            airEmitAccum -= 1.0f;
            for (auto &b : airBubbles) {
                if (b.active) continue;
                b.active = true;
                b.golden = usbChargingActive && ((nextAirRand() % 4u) == 0u);
                const float spread = airStoneMode == 2 ? 9.0f : 6.5f;
                b.x = airStoneX + (float(nextAirRand() % 100u) / 50.0f - 1.0f) * spread;
                b.y = airStoneY - 8.0f;
                b.vx = (float(nextAirRand() % 100u) / 50.0f - 1.0f) * 4.5f;
                b.vy = -(airStoneMode == 2 ? 32.0f : 23.0f) - float(nextAirRand() % 12u);
                b.r = (airStoneMode == 2 && (nextAirRand() % 4u == 0)) ? 3.0f : 2.0f;
                break;
            }
        }
    } else if (usbChargingActive) {
        // v22.0 Passive zero-text charging star-bubbles even when Air Stone is turned off!
        chargeBubbleAccum += dt * (quiet ? 0.65f : 0.95f);
        if (chargeBubbleAccum >= 1.0f) {
            chargeBubbleAccum -= 1.0f;
            for (auto &b : airBubbles) {
                if (b.active) continue;
                b.active = true;
                b.golden = true;
                const float srcX = (propEnabled(PropAirStone) && !airStoneDragged) ? airStoneX
                                 : (propEnabled(PropClam) ? clamX : float(caveX));
                const float srcY = (propEnabled(PropAirStone) && !airStoneDragged) ? (airStoneY - 8.0f)
                                 : (propEnabled(PropClam) ? (clamY - 10.0f) : float(caveY));
                b.x = srcX + (float(nextAirRand() % 100u) / 50.0f - 1.0f) * 7.0f;
                b.y = srcY;
                b.vx = (float(nextAirRand() % 100u) / 50.0f - 1.0f) * 3.5f;
                b.vy = -19.0f - float(nextAirRand() % 8u);
                b.r = 2.2f;
                break;
            }
        }
    } else {
        chargeBubbleAccum = 0.0f;
    }
    for (auto &b : airBubbles) {
        if (!b.active) continue;
        b.x += (b.vx - tiltX * 18.0f + waterCurrentX * 1.15f + fastSin(time * 4.2f + b.y * 0.08f) * 6.0f) * dt;
        b.y += b.vy * dt;
        const float aSurfY = waterSurfaceYAt(b.x);
        const float aPopY = std::max(24.0f, aSurfY + 2.0f);
        if (b.y < aPopY || b.x < 4.0f || b.x > float(W - 4)) {
            if (b.y < aPopY && b.r >= 2.3f && aSurfY > 18.0f && b.x >= 8.0f && b.x <= float(W - 8)) {
                spawnMiniRipple(b.x, aSurfY + 1.0f);
            }
            b.active = false;
        }
    }
    if (propEnabled(PropAirStone) && airStoneMode > 0 && !airStoneDragged) {
        const float liftA = airStoneMode == 2 ? 42.0f : 22.0f;
        for (int i = 0; i < activeFishCount; ++i) {
            auto &f = fish[i];
            if (f.activity != FishActivity::Swim || f.puffHold > 0.0f) continue;
            if (fabsf(f.x - airStoneX) < 15.0f && f.y > 46.0f && f.y < airStoneY - 6.0f) {
                f.vy = clampf(f.vy - liftA * dt, -32.0f, 22.0f);
                // Gentle mode (airStoneMode == 1): cheerful buoyant wiggle + sparkle note; Turbo mode (2): acrobatic bubble-surf!
                if (airStoneMode == 1 && !quiet && f.mood == FishMood::None &&
                    (nextAirRand() % 1000u) < static_cast<uint32_t>(dt * 22.0f + 0.5f)) {
                    f.giggleUntil = std::max(f.giggleUntil, time + 0.85f);
                    setFishMood(f, FishMood::Note, 1.5f);
                    spawnTrailDot(f.x, f.y - 6.0f, 0.0f, -18.0f, 1);
                } else if (airStoneMode == 2 && !quiet && f.quirk == FishQuirk::None && tankTrickCooldown <= 0.0f &&
                    (nextAirRand() % 1000u) < static_cast<uint32_t>(dt * 65.0f + 0.5f)) {
                    static constexpr FishQuirk airTricks[3] = {
                        FishQuirk::HorizontalTwirl, FishQuirk::DolphinArc, FishQuirk::LoopRoll
                    };
                    if (triggerFishTrick(airTricks[nextAirRand() % 3u], i)) {
                        tankTrickCooldown = 9.0f + float(nextAirRand() % 7u);
                        setFishMood(f, FishMood::Note, 1.8f);
                        emitSoundAt(SoundEvent::FlipWhoosh, f.x);
                    }
                }
            }
        }
    }
    stepAlarmAndSunrise(dt);
    // 2.7. Wall-Crawling Golden Mystery Snail (eats glass mist & shyly tucks/drops when tapped!)
    // Outlined as noinline so cold 840-line snail/hideSeek/theater code does not fragment Scene::step's 32 KB I-Cache!
    [&]() __attribute__((noinline)) {
        auto nextV7 = [&]() -> uint32_t {
            v7Rng = v7Rng * 1664525u + 1013904223u;
            return v7Rng >> 16;
        };
        const bool nibblingNow = propEnabled(PropSnail) && (time < snail.nibbleUntil) && !snail.falling && !snail.dragged && time >= snail.tuckedUntil;
        if (propEnabled(PropSnail)) {
        snail.wavePhase += dt * (nibblingNow ? 9.2f : 3.8f);
        snail.nibbleBubbleCd = std::max(0.0f, snail.nibbleBubbleCd - dt);
        snail.frontCooldown = std::max(0.0f, snail.frontCooldown - dt);
        if (snail.dragged) {
            snail.chuteBubbleCd = std::max(0.0f, snail.chuteBubbleCd - dt);
            if (snail.chuteBubbleCd <= 0.0f) {
                snail.chuteBubbleCd = 0.42f;
                spawnTrailDot(snail.x, snail.y - 6.0f, fastSin(time * 5.0f) * 3.0f, -12.0f, 1);
            }
        } else if (snail.falling) {
            // v26.0 Cushioned spiral bubble-parachute descent gently lands on sand floor!
            snail.fallSpin += dt * 4.8f;
            snail.vy = std::min(54.0f, snail.vy + 62.0f * dt);
            snail.y += snail.vy * dt;
            const float wallKick = snail.surface == 0 ? 11.0f : (snail.surface == 2 ? -11.0f : 0.0f);
            snail.x = clampf(snail.x + (wallKick + fastSin(snail.fallSpin) * 14.0f + tiltX * 16.0f) * dt, 16.0f, float(W - 16));
            snail.chuteBubbleCd = std::max(0.0f, snail.chuteBubbleCd - dt);
            if (snail.chuteBubbleCd <= 0.0f) {
                snail.chuteBubbleCd = 0.16f;
                spawnTrailDot(snail.x + fastSin(snail.fallSpin * 1.4f) * 4.0f, snail.y - 8.0f,
                              -fastCos(snail.fallSpin) * 4.0f, -15.0f, 1);
            }
            if (snail.y >= 231.0f) {
                snail.y = 231.0f;
                snail.vy = 0.0f;
                snail.falling = false;
                snail.surface = 1;
                snail.dir = (snail.x < float(W / 2)) ? 1 : -1;
                emitSoundAt(SoundEvent::SandDrop, snail.x);
                spawnSandBurst(snail.x, 232.0f, 3, 12.0f);
                spawnTrailDot(snail.x - 4.0f, 232.0f, -8.0f, -8.0f, 1);
                spawnTrailDot(snail.x + 4.0f, 232.0f, 8.0f, -8.0f, 1);
            }
        } else if (time >= snail.tuckedUntil && time >= snailFishMeetUntil) {
            // Golden snail genuinely pauses & wiggles happily while nibbling nearby glass mist!
            bool nearMist = false;
            for (auto &mp : mist) {
                if (mp.density <= 0.01f) continue;
                const float dx = snail.x - mp.x, dy = snail.y - mp.y;
                if (dx * dx + dy * dy <= 48.0f * 48.0f) {
                    nearMist = true;
                    const float eat = std::min(mp.density, dt * 0.34f);
                    mp.density -= eat;
                    snail.mistCleaned += eat;
                    if (mp.density > 0.04f) {
                        snail.nibbleUntil = std::max(snail.nibbleUntil, time + 0.55f);
                        if (snail.nibbleBubbleCd <= 0.0f) {
                            snail.nibbleBubbleCd = 0.42f;
                            const float bx = snail.surface == 0 ? (snail.x + 8.0f)
                                           : snail.surface == 2 ? (snail.x - 8.0f) : snail.x;
                            spawnTrailDot(bx, snail.y - 3.0f, snail.surface == 0 ? 3.5f : -3.5f, -13.0f, 1);
                        }
                    }
                    if (snail.mistCleaned >= 0.42f) {
                        snail.mistCleaned = 0.0f;
                        snail.cleanBannerUntil = time + 3.2f;
                        emitSoundAt(SoundEvent::SurfaceKiss, snail.x);
                        spawnHeart(snail.x + (snail.surface == 0 ? 10.0f : -10.0f), snail.y - 6.0f);
                    }
                }
            }
            const float nibbleSlow = (nearMist && time < snail.nibbleUntil) ? 0.18f : 1.0f;
            const float spd = (quiet ? 5.2f : 9.8f) * nibbleSlow;
            if (snail.surface == 0) {
                // Crawling along Left Glass Wall (x=11, y=54..228)
                snail.x = 11.0f;
                snail.y += float(snail.dir) * spd * dt;
                if (snail.y <= 54.0f) {
                    snail.y = 54.0f;
                    snail.dir = 1;
                } else if (snail.y >= 228.0f) {
                    snail.y = 231.0f;
                    snail.surface = 1;
                    snail.dir = 1;
                }
            } else if (snail.surface == 2) {
                // Crawling along Right Glass Wall (x=309, y=54..228)
                snail.x = float(W - 11);
                snail.y -= float(snail.dir) * spd * dt;
                if (snail.y <= 54.0f) {
                    snail.y = 54.0f;
                    snail.dir = -1;
                } else if (snail.y >= 228.0f) {
                    snail.y = 231.0f;
                    snail.surface = 1;
                    snail.dir = -1;
                }
            } else if (snail.surface == 3) {
                // v26.0 Front-Glass Inner Pane Crawling (glides gently across front glass, then steps back onto sand!)
                if (time >= snail.frontStayUntil) {
                    snail.frontVy = std::max(6.8f, snail.frontVy + 9.0f * dt);
                }
                snail.x += snail.frontVx * nibbleSlow * dt;
                snail.y += snail.frontVy * nibbleSlow * dt;
                if (snail.x <= 30.0f) { snail.x = 30.0f; snail.frontVx = fabsf(snail.frontVx); }
                else if (snail.x >= float(W - 30)) { snail.x = float(W - 30); snail.frontVx = -fabsf(snail.frontVx); }
                const float minFrontY = std::max(54.0f, waterSurfaceYAt(snail.x) + 18.0f);
                if (snail.y <= minFrontY) { snail.y = minFrontY; snail.frontVy = fabsf(snail.frontVy); }
                if (time < snail.frontStayUntil && snail.y >= 196.0f) {
                    snail.y = 196.0f;
                    snail.frontVy = -fabsf(snail.frontVy);
                } else if (snail.y >= 226.0f) {
                    snail.y = 231.0f;
                    snail.surface = 1;
                    snail.dir = snail.frontVx >= 0.0f ? 1 : -1;
                    snail.frontCooldown = 52.0f;
                }
            } else {
                // Crawling across sandy floor (y=231, x=14..306) -> climbs left wall, right wall, or front glass!
                snail.y = 231.0f;
                snail.x += float(snail.dir) * (spd * 1.1f) * dt;
                if (snail.frontCooldown <= 0.0f && snail.x >= 72.0f && snail.x <= float(W - 72)) {
                    if ((nextV7() % 1000u) < static_cast<uint32_t>(dt * 110.0f + 0.5f)) {
                        summonSnailToFrontGlass();
                        snail.y = 204.0f;
                    }
                }
                if (snail.surface == 1) {
                    if (snail.x <= 13.0f) {
                        snail.x = 11.0f;
                        snail.y = 224.0f;
                        snail.surface = 0;
                        snail.dir = -1;
                    } else if (snail.x >= float(W - 13)) {
                        snail.x = float(W - 11);
                        snail.y = 224.0f;
                        snail.surface = 2;
                        snail.dir = 1;
                    }
                }
            }
        }
        }
        // 2.8. Floating Origami Paper Boat riding real gravity waterline!
        if (!boat.active) {
            if (!quiet) {
                const float rate = (liveWeather == WeatherKind::Rain || liveWeather == WeatherKind::Windy ||
                                    wonder.type == WonderType::RainRainbow) ? 4.5f : 1.0f;
                boat.nextBoatIn -= dt * rate;
                if (boat.nextBoatIn <= 0.0f) spawnPaperBoat();
            }
        } else {
            boat.elapsed += dt;
            boat.phase += dt * (liveWeather == WeatherKind::Windy ? 4.4f : 3.1f);
            boat.rock = std::max(0.0f, boat.rock - dt * 1.4f);
            // Surf smoothly along the tilted gravity waterline (brisker breeze on Windy days!)
            const float windPush = (liveWeather == WeatherKind::Windy) ? (8.5f + 5.5f * fastSin(time * 1.1f)) : 0.0f;
            boat.vx = clampf(boat.vx + (tiltX * 42.0f + windPush) * dt, -34.0f, 34.0f);
            boat.vx *= (1.0f - std::min(0.4f, dt * 0.35f));
            if (fabsf(boat.vx) < 3.5f && fabsf(tiltX) < 0.08f) {
                boat.vx += (boat.vx >= 0.0f ? 2.5f : -2.5f) * dt;
            }
            boat.x += boat.vx * dt;
            // v10.0 Paper Boat Wave-Hop: rapid rocking / board slosh charges up an adorable arc leap over the crest!
            const int8_t curTiltSign = (tiltX > 0.14f) ? 1 : (tiltX < -0.14f ? -1 : 0);
            if (curTiltSign != 0 && boat.lastTiltSign != 0 && curTiltSign != boat.lastTiltSign) {
                boat.waveCharge += 0.56f;
            }
            if (curTiltSign != 0) boat.lastTiltSign = curTiltSign;
            if (fabsf(sloshVelocity) > 20.0f) {
                boat.waveCharge += fabsf(sloshVelocity) * 0.016f * dt;
            } else {
                boat.waveCharge = std::max(0.0f, boat.waveCharge - dt * 0.25f);
            }
            if (boat.waveCharge >= 1.0f && boat.hopY <= 0.1f) {
                triggerBoatWaveHop();
            }
            if (boat.hopY > 0.0f || boat.hopVy > 0.0f) {
                boat.hopY += boat.hopVy * dt;
                boat.hopVy -= 155.0f * dt;
                if (boat.hopY <= 0.0f) {
                    if (boat.hopVy < -24.0f) {
                        const float bSurfY = waterSurfaceYAt(boat.x);
                        rippleX = boat.x;
                        rippleY = clampf(bSurfY + 4.0f, 12.0f, 108.0f);
                        rippleTime = 0.42f;
                        spawnTrailDot(boat.x - 6.0f, clampf(bSurfY + 4.0f, 14.0f, 110.0f), -10.0f, -10.0f, 2);
                        spawnTrailDot(boat.x + 6.0f, clampf(bSurfY + 4.0f, 14.0f, 110.0f), 10.0f, -10.0f, 2);
                    }
                    boat.hopY = 0.0f;
                    boat.hopVy = 0.0f;
                }
            }
            if (boat.elapsed < boat.duration - 6.0f) {
                if (boat.x < 28.0f) { boat.x = 28.0f; boat.vx = fabsf(boat.vx) * 0.8f + 4.0f; }
                if (boat.x > float(W - 28)) { boat.x = float(W - 28); boat.vx = -fabsf(boat.vx) * 0.8f - 4.0f; }
            } else if (boat.x < -24.0f || boat.x > float(W + 24) || boat.elapsed >= boat.duration) {
                boat.active = false;
                boat.nextBoatIn = 380.0f + float(nextV7() % 220u);
            }
        }
        // 2.9-2.11. Living Fish Rhythms & Micro-Theaters (outlined noinline so 360 lines stay out of hot swim I-Cache!)
        [&]() __attribute__((noinline)) {
        sunbatheCooldown = std::max(0.0f, sunbatheCooldown - dt);
        if (sunbatheCooldown <= 0.0f && isMiddaySunbatheHour()) {
            sunbatheCooldown = 26.0f + float(nextV7() % 18u);
            for (int i = 0; i < activeFishCount; ++i) {
                auto &f = fish[i];
                if (f.activity == FishActivity::Swim && f.quirk == FishQuirk::None && f.hunger < 0.65f) {
                    f.quirk = FishQuirk::Sunbathe;
                    f.quirkUntil = time + 4.8f;
                    f.quirkAnchorX = (i & 1) ? 162.0f : 78.0f;
                    f.quirkAnchorY = 76.0f + float(nextV7() % 28u);
                    setFishMood(f, FishMood::Note, 2.2f);
                    break;
                }
            }
        }
        bestieCooldown = std::max(0.0f, bestieCooldown - dt);
        if (bestieCooldown <= 0.0f && !quiet) {
            int bA = -1, bB = -1;
            if (bestFriendsPair(bA, bB) && fish[bA].activity == FishActivity::Swim && fish[bB].activity == FishActivity::Swim &&
                fish[bA].quirk == FishQuirk::None && fish[bB].quirk == FishQuirk::None) {
                bestieCooldown = 34.0f + float(nextV7() % 22u);
                fish[bA].quirk = FishQuirk::BestieSwim;
                fish[bB].quirk = FishQuirk::BestieSwim;
                fish[bA].buddyIndex = int8_t(bB);
                fish[bB].buddyIndex = int8_t(bA);
                fish[bA].quirkUntil = time + 4.2f;
                fish[bB].quirkUntil = time + 4.2f;
                setFishMood(fish[bA], FishMood::Heart, 2.4f);
                setFishMood(fish[bB], FishMood::Heart, 2.4f);
                spawnHeart((fish[bA].x + fish[bB].x) * 0.5f, std::min(fish[bA].y, fish[bB].y) - 14.0f);
                bestieBannerUntil = time + 3.0f;
            } else {
                bestieCooldown = 14.0f;
            }
        }
        // 2.10. Underwater Hide-and-Seek live timer & clue bubbles + Cold-weather fish warm breath puffs!
        if (hideSeek.active) {
            const float spotX[4] = {float(caveX), float(grassX[0]), float(grassX[1]), anemoneX};
            const float spotY[4] = {196.0f, float(grassY[0]) + 4.0f, float(grassY[1]) + 22.0f, anemoneY - 12.0f};
            if (time >= hideSeek.nextClueBubble) {
                hideSeek.nextClueBubble = time + 0.95f;
                for (uint8_t s = 0; s < hideSeek.totalCount; ++s) {
                    if (!hideSeek.spotFound[s]) {
                        spawnTrailDot(spotX[s] + float(int(nextV7() % 11u) - 5), spotY[s] - 4.0f, 0.0f, -18.0f, 2);
                    }
                }
            }
            if (time >= hideSeek.endAt) {
                hideSeek.active = false;
                hideSeek.bannerKind = 3;
                hideSeek.bannerUntil = time + 3.2f;
                emitSound(SoundEvent::BubblePop);
                for (uint8_t s = 0; s < hideSeek.totalCount; ++s) {
                    if (hideSeek.spotFound[s]) continue;
                    const int idx = hideSeek.fishIdx[s];
                    if (idx >= 0 && idx < activeFishCount) {
                        auto &f = fish[idx];
                        f.activity = FishActivity::Swim;
                        f.hiding = false;
                        f.grassPatch = -1;
                        f.x = clampf(spotX[s], 28.0f, float(W - 28));
                        f.y = clampf(spotY[s] - 16.0f, 48.0f, 178.0f);
                        f.vy = -18.0f;
                        f.nextRest = time + 20.0f;
                        setFishMood(f, FishMood::Note, 2.0f);
                    }
                }
            }
        }
        if (isColdWeatherActive() && !quiet) {
            coldBreathTimer -= dt;
            if (coldBreathTimer <= 0.0f) {
                coldBreathTimer = 2.2f + float(nextV7() % 14u) * 0.12f;
                const int pick = int(nextV7() % std::max<uint32_t>(1u, uint32_t(activeFishCount)));
                const auto &cf = fish[pick];
                if (cf.activity == FishActivity::Swim) {
                    const float mDir = cf.facing >= 0.0f ? 1.0f : -1.0f;
                    spawnTrailDot(clampf(cf.x + mDir * 12.0f, 8.0f, float(W - 8)), cf.y - 2.0f, mDir * 7.0f, -15.0f, 2);
                    spawnTrailDot(clampf(cf.x + mDir * 15.0f, 8.0f, float(W - 8)), cf.y - 5.0f, mDir * 5.0f, -19.0f, 1);
                }
            }
        }
        // 2.11. v9.0 Horizontal Ocean Current Wave, Hourly Parade ribbon bubbles & Cross-Species Living Theater!
        if (currentWaveTimer > 0.0f) {
            currentWaveTimer = std::max(0.0f, currentWaveTimer - dt);
            const float waveEnv = fastSin(clampf(currentWaveTimer / 2.8f, 0.0f, 1.0f) * 3.1415926f);
            const float push = float(currentWaveDir) * waveEnv;
            for (int i = 0; i < activeFishCount; ++i) {
                auto &f = fish[i];
                if (f.activity != FishActivity::Swim) continue;
                f.vx = clampf(f.vx + push * 68.0f * dt, -76.0f, 76.0f);
            }
            if (boat.active) {
                boat.vx = clampf(boat.vx + push * 36.0f * dt, -30.0f, 30.0f);
                boat.rock = std::max(boat.rock, 0.45f * waveEnv);
            }
            for (int fi = 0; fi < MAX_FOOD; ++fi) {
                if (food[fi].active && food[fi].settledAt < 0.0f) {
                    food[fi].x = clampf(food[fi].x + push * 38.0f * dt, 10.0f, float(W - 10));
                }
            }
            for (int pIdx = 0; pIdx < GrassCount; ++pIdx) {
                grassFishBrushVel[pIdx] = clampf(grassFishBrushVel[pIdx] + push * 46.0f * dt, -48.0f, 48.0f);
                grassFishBrush[pIdx] = clampf(grassFishBrush[pIdx] + push * 10.0f * dt, -10.0f, 10.0f);
            }
        }
        if (paradeTimer > 0.0f) {
            paradeTimer = std::max(0.0f, paradeTimer - dt);
            if (time >= paradeNextBubble) {
                paradeNextBubble = time + 0.55f;
                const float bx = 42.0f + float(nextV7() % uint32_t(W - 84));
                spawnBigBubble(bx, 48.0f + float(nextV7() % 24u), 4.8f, uint8_t(nextV7() % 3u));
            }
        }
        // (a) Crab x Hermit Crab seabed greeting or comic mutual startle!
        crabHermitCooldown = std::max(0.0f, crabHermitCooldown - dt);
        if (propEnabled(PropCrab) && propEnabled(PropHermit) &&
            crabHermitCooldown <= 0.0f && !isCrabShy() && !crabDragged && !crabSettling && !hermitHiding() &&
            time >= hermit.danceUntil && fabsf(crabX - hermit.x) <= 26.0f) {
            crabHermitCooldown = 16.0f;
            crabHermitMeetUntil = time + 1.8f;
            emitSoundAt(SoundEvent::CrabShy, (crabX + hermit.x) * 0.5f);
            if ((nextV7() % 10u) < 6u) {
                crabPause = 1.4f;
                crabWaveUntil = time + 1.6f;
                crabHop = 0.55f;
                hermit.danceUntil = time + 1.6f;
                const float mx = (crabX + hermit.x) * 0.5f;
                spawnHeart(mx, 214.0f);
                spawnTrailDot(mx, 218.0f, 0.0f, -18.0f, 2);
            } else {
                crabDir = (crabX >= hermit.x) ? 1.0f : -1.0f;
                crabPause = 0.0f;
                crabHop = 0.45f;
                hermit.hideUntil = time + 1.3f;
                spawnPopBurst(crabX, 222.0f, 0);
                spawnPopBurst(hermit.x, 222.0f, 1);
            }
        }
        // (b) Playful fish nose-booping the floating Origami Paper Boat hull!
        boatBoopCooldown = std::max(0.0f, boatBoopCooldown - dt);
        if (boat.active && !quiet && boatBoopCooldown <= 0.0f) {
            for (int i = 0; i < activeFishCount; ++i) {
                auto &f = fish[i];
                if (f.activity != FishActivity::Swim) continue;
                const float bSurfY = waterSurfaceYAt(boat.x);
                if (fabsf(f.x - boat.x) <= 22.0f && f.y <= std::max(66.0f, bSurfY + 46.0f)) {
                    boatBoopCooldown = 6.5f;
                    ++boatBoops;
                    boat.rock = 1.0f;
                    boat.vx = clampf(boat.vx + (f.vx >= 0.0f ? 10.0f : -10.0f), -28.0f, 28.0f);
                    f.vy = 24.0f;
                    f.reactionUntil = std::max(f.reactionUntil, time + 1.8f);
                    setFishMood(f, FishMood::Note, 2.0f);
                    addAffection(f.species, 2);
                    rippleX = boat.x;
                    rippleY = clampf(bSurfY + 4.0f, 14.0f, 108.0f);
                    rippleTime = 0.48f;
                    emitSoundAt(SoundEvent::BubblePop, boat.x);
                    spawnTrailDot(boat.x - 6.0f, clampf(bSurfY + 6.0f, 16.0f, 110.0f), -10.0f, -12.0f, 2);
                    spawnTrailDot(boat.x + 6.0f, clampf(bSurfY + 6.0f, 16.0f, 110.0f), 10.0f, -14.0f, 3);
                    spawnHeart(boat.x, clampf(bSurfY + 12.0f, 24.0f, 116.0f));
                    break;
                }
            }
        }
        // (c) Air Stone Bubble Elevator: curious fish catch an updraft ride up the shimmering oxygen curtain!
        elevatorCooldown = std::max(0.0f, elevatorCooldown - dt);
        if (propEnabled(PropAirStone) && airStoneMode > 0 && !airStoneDragged && !airStoneSettling && elevatorCooldown <= 0.0f && !quiet) {
            for (int i = 0; i < activeFishCount; ++i) {
                auto &f = fish[i];
                if (f.activity != FishActivity::Swim || f.quirk != FishQuirk::None) continue;
                if (fabsf(f.x - airStoneX) <= 20.0f && f.y >= 126.0f && f.y <= 204.0f) {
                    elevatorCooldown = 14.0f;
                    f.quirk = FishQuirk::BubbleElevator;
                    f.quirkUntil = time + 2.5f;
                    f.quirkAnchorX = airStoneX;
                    f.quirkMidFired = false;
                    setFishMood(f, FishMood::Note, 2.4f);
                    break;
                }
            }
        }
        // v26.0 Three Living Micro-Theater Moments (zero text, calm cooldowns!):
        // (1) Curious fish peeking at the slender garden eels -> eels shyly duck half-way & bubble!
        eelPeekCooldown = std::max(0.0f, eelPeekCooldown - dt);
        if (propEnabled(PropEels) && !quiet && eelPeekCooldown <= 0.0f && eels[1].retract < 0.25f) {
            for (int i = 0; i < activeFishCount; ++i) {
                auto &f = fish[i];
                if (f.activity != FishActivity::Swim || f.quirk != FishQuirk::None) continue;
                if (fabsf(f.x - eels[1].x) < 26.0f && f.y > 164.0f) {
                    eelPeekCooldown = 18.0f;
                    setFishMood(f, FishMood::Question, 1.8f);
                    f.vx *= 0.35f;
                    for (int ei = 0; ei < GardenEelCount; ++ei) {
                        eels[ei].retract = std::max(eels[ei].retract, 0.48f);
                    }
                    spawnTrailDot(eels[1].x, eels[1].y - 12.0f, 0.0f, -15.0f, 2);
                    break;
                }
            }
        }
        // (2) Upper-water fish playfully nudging the blooming floating lotus pad from underneath!
        lotusBoopCooldown = std::max(0.0f, lotusBoopCooldown - dt);
        if (!quiet && lotusBlooming && lotusBoopCooldown <= 0.0f) {
            const float lx = clampf(lotusBaseX() + fastSin(ambientTime * 0.9f + 2.3f) * 5.0f + slosh * 0.45f, 28.0f, float(W - 28));
            const float ly = waterSurfaceYAt(lx) + 2.0f;
            for (int i = 0; i < activeFishCount; ++i) {
                auto &f = fish[i];
                if (f.activity != FishActivity::Swim) continue;
                if (fabsf(f.x - lx) < 20.0f && f.y < ly + 36.0f) {
                    lotusBoopCooldown = 22.0f;
                    lotusWobble = 0.90f;
                    rippleX = lx;
                    rippleY = ly + 2.0f;
                    rippleTime = 0.45f;
                    spawnPetal(lx, ly + 2.0f, (f.vx >= 0.0f ? 8.0f : -8.0f), 7.5f, 0);
                    setFishMood(f, FishMood::Note, 1.6f);
                    emitSoundAt(SoundEvent::SurfaceKiss, lx);
                    break;
                }
            }
        }
        // (3) Dramatic glass-bowl tilt -> downhill fish playfully surf-glide along the big wave!
        waveSurfCooldown = std::max(0.0f, waveSurfCooldown - dt);
        if (!quiet && waveSurfCooldown <= 0.0f && fabsf(slosh) > 36.0f && fabsf(tiltX) > 0.36f) {
            const float surfDir = tiltX > 0.0f ? 1.0f : -1.0f;
            int surfers = 0;
            for (int i = 0; i < activeFishCount && surfers < 2; ++i) {
                auto &f = fish[i];
                if (f.activity != FishActivity::Swim || f.quirk != FishQuirk::None) continue;
                f.vx = clampf(f.vx + surfDir * 28.0f, -68.0f, 68.0f);
                f.swimEffort = std::max(f.swimEffort, 0.85f);
                setFishMood(f, FishMood::Note, 1.5f);
                spawnTrailDot(f.x - surfDir * 10.0f, f.y, -surfDir * 7.0f, -13.0f, 2);
                ++surfers;
            }
            if (surfers > 0) waveSurfCooldown = 8.5f;
        }
        // (4) v27.1 Curious swimming fish gently peeking at a placed seabed souvenir charm (zero text!)
        charmInspectCooldown = std::max(0.0f, charmInspectCooldown - dt);
        if (!quiet && equippedCharmsMask != 0 && charmInspectCooldown <= 0.0f) {
            bool peeked = false;
            for (int ci = 0; ci < SeabedCharmCount && !peeked; ++ci) {
                if (!isCharmEquipped(uint8_t(ci)) || charms[ci].settling || draggedCharmIdx == ci) continue;
                for (int i = 0; i < activeFishCount; ++i) {
                    auto &f = fish[i];
                    if (f.activity != FishActivity::Swim || f.quirk != FishQuirk::None) continue;
                    if (f.y > 152.0f && fabsf(f.x - charms[ci].x) < 28.0f) {
                        charmInspectCooldown = 19.0f;
                        charms[ci].glintUntil = time + 1.45f;
                        f.vx *= 0.42f;
                        setFishMood(f, (ci & 1) ? FishMood::Heart : FishMood::Question, 1.7f);
                        addAffection(f.species, 1);
                        spawnTrailDot(charms[ci].x, charms[ci].y - 10.0f, 0.0f, -15.0f, 2);
                        peeked = true;
                        break;
                    }
                }
            }
        }
        // (5) v29.7/v43.0 Anemone Snuggle Nest Micro-Theater: Clownfish (#3) gets cozy priority & bouncy tentacles!
        anemoneSnuggleCooldown = std::max(0.0f, anemoneSnuggleCooldown - dt);
        if (propEnabled(PropAnemone) && !anemoneDragged && !quiet && !stirring && anemoneSnuggleCooldown <= 0.0f) {
            int pick = -1;
            for (int i = 0; i < activeFishCount; ++i) {
                const auto &f = fish[i];
                if (f.activity != FishActivity::Swim || f.quirk != FishQuirk::None || f.hunger >= 0.72f) continue;
                const float maxYOk = (f.species == 3u) ? 116.0f : 136.0f;
                const float maxDxOk = (f.species == 3u) ? 68.0f : 58.0f;
                if (fabsf(f.x - anemoneX) < maxDxOk && f.y > maxYOk) {
                    if (f.species == 3u) { pick = i; break; } // Clownfish gets top symbiosis priority!
                    if (pick < 0) pick = i;
                }
            }
            if (pick >= 0 && triggerFishTrick(FishQuirk::AnemoneSnuggle, pick)) {
                v13Rng = v13Rng * 1664525u + 1013904223u;
                anemoneBounce = std::max(anemoneBounce, 0.72f);
                anemoneFishBrushVel += (fish[pick].vx >= 0.0f ? 14.0f : -14.0f);
                anemoneSnuggleCooldown = (fish[pick].species == 3u ? 18.0f : 30.0f) + float((v13Rng >> 16) % 10u);
            }
        }
        // (6) v29.7 Spontaneous Giant Pearl Clam Musical Bubble Vignette: clam yawns & floats a shimmering note bubble!
        clamSpontBubbleCooldown = std::max(0.0f, clamSpontBubbleCooldown - dt);
        if (propEnabled(PropClam) && !clamDragged && !quiet && time >= clamOpenUntil &&
            clamSpontBubbleCooldown <= 0.0f) {
            int nearbyPlayful = -1;
            for (int i = 0; i < activeFishCount; ++i) {
                const auto &f = fish[i];
                if (f.activity == FishActivity::Swim && f.quirk == FishQuirk::None &&
                    f.hunger < 0.72f && fabsf(f.x - clamX) < 92.0f) {
                    nearbyPlayful = i;
                    break;
                }
            }
            if (nearbyPlayful >= 0) {
                v13Rng = v13Rng * 1664525u + 1013904223u;
                clamSpontBubbleCooldown = 42.0f + float((v13Rng >> 16) % 14u);
                clamOpenUntil = time + 3.2f;
                spawnBigBubble(clamX, clamY - 20.0f, 6.4f, 2, int8_t((v13Rng >> 24) % 5u));
                auto &pf = fish[nearbyPlayful];
                pf.vy = -16.0f;
                setFishMood(pf, FishMood::Note, 2.0f);
                spawnTrailDot(clamX, clamY - 22.0f, 0.0f, -14.0f, 3);
            }
        }
        // (7) v29.7 Open Treasure Chest Curiosity Peek: nearby fish swim down to admire the golden treasure glow!
        chestPeekCooldown = std::max(0.0f, chestPeekCooldown - dt);
        if (propEnabled(PropChest) && !chestDragged && time < chestOpenUntil && chestPeekCooldown <= 0.0f) {
            int peekers = 0;
            for (int i = 0; i < activeFishCount && peekers < 2; ++i) {
                auto &f = fish[i];
                if (f.activity != FishActivity::Swim || f.quirk != FishQuirk::None) continue;
                if (fabsf(f.x - chestX) < 96.0f) {
                    f.quirk = FishQuirk::GouramiExplore;
                    f.quirkUntil = time + 2.2f;
                    f.quirkAnchorX = clampf(chestX + float(peekers == 0 ? -14 : 14), 24.0f, float(W - 24));
                    f.quirkAnchorY = clampf(chestY - 28.0f, 132.0f, 192.0f);
                    setFishMood(f, peekers == 0 ? FishMood::Question : FishMood::Note, 2.0f);
                    spawnTrailDot(chestX + float(peekers == 0 ? -4 : 4), chestY - 14.0f, 0.0f, -15.0f, 3);
                    ++peekers;
                }
            }
            if (peekers > 0) chestPeekCooldown = 7.5f;
        }
        // (8) v29.8 Rainy-Day Playful Fish Surface-Peck Micro-Theater: curious fed fish rises to kiss falling rain ripples!
        rainPeckCooldown = std::max(0.0f, rainPeckCooldown - dt);
        const bool rainingNow = (liveWeather == WeatherKind::Rain) || (wonder.type == WonderType::RainRainbow && wonder.stage == 0);
        if (rainingNow && !quiet && !stirring && rainPeckCooldown <= 0.0f) {
            for (int i = 0; i < activeFishCount; ++i) {
                auto &f = fish[i];
                if (f.activity != FishActivity::Swim || f.quirk != FishQuirk::None || f.hunger >= 0.72f) continue;
                if (f.y < 112.0f) {
                    v13Rng = v13Rng * 1664525u + 1013904223u;
                    rainPeckCooldown = 20.0f + float((v13Rng >> 16) % 10u);
                    if (triggerFishTrick(((v13Rng >> 24) & 1u) ? FishQuirk::SpyHop : FishQuirk::TailSplash, i)) {
                        setFishMood(f, FishMood::Note, 2.0f);
                    }
                    break;
                }
            }
        }
        // (d) Wall-Crawling Golden Snail x Glass-Peeking Fish curious greeting!
        snailFishCooldown = std::max(0.0f, snailFishCooldown - dt);
        if (propEnabled(PropSnail) && (snail.surface == 0 || snail.surface == 2) && !snailTucked() && !snail.falling && snailFishCooldown <= 0.0f) {
            for (int i = 0; i < activeFishCount; ++i) {
                auto &f = fish[i];
                if (f.activity != FishActivity::Swim) continue;
                const float sdx = f.x - snail.x, sdy = f.y - snail.y;
                if (sdx * sdx + sdy * sdy <= 40.0f * 40.0f) {
                    snailFishCooldown = 15.0f;
                    snailFishMeetUntil = time + 2.0f;
                    f.quirk = FishQuirk::None;
                    f.quirkUntil = 0.0f;
                    f.quirkAnchorX = clampf(snail.x + (f.x >= snail.x ? 18.0f : -18.0f), 32.0f, float(W - 32));
                    f.quirkAnchorY = clampf(snail.y, 48.0f, 182.0f);
                    f.glassPeekUntil = std::max(f.glassPeekUntil, time + 2.0f);
                    setFishMood(f, FishMood::Question, 1.0f);
                    addAffection(f.species, 2);
                    spawnHeart((f.x + snail.x) * 0.5f, std::min(f.y, snail.y) - 10.0f);
                    break;
                }
            }
        }
        }();
        // 2.12. v10.0 / v29.6 2D Gravity-Rolling Pearl Marble (tiltX left/right + tiltY front/back seabed depth!) + Night Bio-Sand!
        if (pearl.active) [&]() __attribute__((noinline)) {
            pearl.age += dt;
            pearl.boopCd = std::max(0.0f, pearl.boopCd - dt);
            pearl.vx = clampf(pearl.vx + tiltX * 145.0f * dt, -110.0f, 110.0f);
            pearl.vx *= (1.0f - std::min(0.35f, dt * 0.52f));
            pearl.x += pearl.vx * dt;
            const float oldFloorY = pearl.floorY;
            if (pearl.y >= pearl.floorY - 10.0f) {
                pearl.vFloor = clampf(pearl.vFloor - tiltY * 54.0f * dt, -34.0f, 34.0f);
                pearl.vFloor *= (1.0f - std::min(0.45f, dt * 1.40f));
                pearl.floorY += pearl.vFloor * dt;
                const float pearlMinFloor = sandMidSlopeY(pearl.x) + 1.0f;
                if (pearl.floorY < pearlMinFloor) {
                    pearl.floorY = pearlMinFloor;
                    pearl.vFloor = fabsf(pearl.vFloor) * 0.44f;
                } else if (pearl.floorY > 235.0f) {
                    pearl.floorY = 235.0f;
                    if (pearl.vFloor > 11.0f) emitSoundAt(SoundEvent::TapWater, pearl.x);
                    pearl.vFloor = -fabsf(pearl.vFloor) * 0.46f;
                }
            }
            pearl.rot += (pearl.vx * 0.18f + pearl.vFloor * 0.12f) * dt;
            if (pearl.y < pearl.floorY || pearl.vy < 0.0f) {
                pearl.y += pearl.vy * dt;
                pearl.vy += 260.0f * dt;
                if (pearl.y >= pearl.floorY) {
                    pearl.y = pearl.floorY;
                    if (pearl.vy > 36.0f) {
                        pearl.vy = -pearl.vy * 0.36f;
                        emitSoundAt(SoundEvent::TapWater, pearl.x);
                    } else {
                        pearl.vy = 0.0f;
                    }
                }
            } else {
                // Resting cleanly on the sandy seabed plane: track 2D pitch depth smoothly!
                if (fabsf(pearl.y - oldFloorY) < 2.5f || pearl.y > pearl.floorY) {
                    pearl.y = pearl.floorY;
                }
            }
            auto bouncePearl = [&](float newVx, float) {
                pearl.vx = newVx;
                pearl.vy = std::min(pearl.vy, -34.0f);
                ++pearlBounces;
                emitSoundAt(SoundEvent::TapWater, pearl.x);
                spawnTrailDot(pearl.x, pearl.y - 4.0f, -newVx * 0.14f, -16.0f, 2);
            };
            if (pearl.x < 18.0f) {
                pearl.x = 18.0f;
                bouncePearl(std::max(28.0f, fabsf(pearl.vx) * 0.86f), 0.0f);
            } else if (pearl.x > float(W - 18)) {
                pearl.x = float(W - 18);
                bouncePearl(-std::max(28.0f, fabsf(pearl.vx) * 0.86f), 2.0f);
            }
            if (pearl.y >= pearl.floorY - 12.0f) {
                const float obsX[4] = {float(caveX), anemoneX, chestX, airStoneX};
                const float obsY[4] = {float(caveY + 12), anemoneY, chestY, airStoneY};
                const float obsR[4] = {24.0f, 17.0f, 16.0f, 13.0f};
                for (int oi = 0; oi < 4; ++oi) {
                    if (fabsf(pearl.floorY - obsY[oi]) > 7.5f) continue;
                    const float dx = pearl.x - obsX[oi];
                    if (fabsf(dx) < obsR[oi] && ((dx < 0.0f && pearl.vx > 0.0f) || (dx >= 0.0f && pearl.vx < 0.0f))) {
                        const float pushDir = dx >= 0.0f ? 1.0f : -1.0f;
                        pearl.x = clampf(obsX[oi] + pushDir * (obsR[oi] + 1.0f), 18.0f, float(W - 18));
                        bouncePearl(pushDir * std::max(28.0f, fabsf(pearl.vx) * 0.88f), float(oi % 3));
                        break;
                    }
                }
            }
            // v29.7 Crab x Rolling Pearl Seabed Pinball Micro-Theater: sand crab excitedly hops & bats the pearl back!
            crabPearlBatCd = std::max(0.0f, crabPearlBatCd - dt);
            if (propEnabled(PropCrab) && !crabDragged && time >= crabShyUntil && crabPearlBatCd <= 0.0f &&
                fabsf(pearl.x - crabX) < 22.0f && pearl.y >= pearl.floorY - 6.0f && fabsf(pearl.floorY - crabY) < 9.5f) {
                crabPearlBatCd = 1.45f;
                crabHop = std::max(crabHop, 0.95f);
                crabWaveUntil = std::max(crabWaveUntil, time + 1.6f);
                const float batDir = (pearl.x >= crabX) ? 1.0f : -1.0f;
                pearl.vx = clampf(batDir * std::max(54.0f, fabsf(pearl.vx) * 0.95f), -96.0f, 96.0f);
                pearl.vy = -52.0f;
                ++pearlBounces;
                spawnHeart(crabX, crabY - 18.0f);
                spawnTrailDot(pearl.x, pearl.y - 4.0f, batDir * 12.0f, -18.0f, 3);
                emitSoundAt(SoundEvent::TapWater, crabX);
            }
            // Curious low-swimming fish happily nose-boop the rolling pearl!
            if (pearl.boopCd <= 0.0f) {
                for (int i = 0; i < activeFishCount; ++i) {
                    auto &f = fish[i];
                    if (f.activity != FishActivity::Swim) continue;
                    if (f.y >= 165.0f && fabsf(f.x - pearl.x) <= 26.0f) {
                        pearl.boopCd = 1.6f;
                        pearl.vx = clampf((f.vx >= 0.0f ? 52.0f : -52.0f), -96.0f, 96.0f);
                        pearl.vy = -44.0f;
                        f.reactionUntil = std::max(f.reactionUntil, time + 1.6f);
                        setFishMood(f, FishMood::Heart, 1.8f);
                        addAffection(f.species, 2);
                        spawnHeart(pearl.x, pearl.y - 10.0f);
                        emitSoundAt(SoundEvent::KeepyBoop, pearl.x);
                        break;
                    }
                }
            }
            if (pearl.age >= pearl.ttl) {
                pearl.active = false;
                for (int k = 0; k < 4; ++k) {
                    spawnBigBubble(pearl.x + float(k - 1) * 6.0f, pearl.y - 6.0f - float(k) * 4.0f, 4.8f, uint8_t(k % 3));
                }
                emitSoundAt(SoundEvent::BubblePop, pearl.x);
            }
        }();
        // Night-only bioluminescent sand footprints & gentle ripples!
        for (auto &bs : bioSand) {
            if (!bs.active) continue;
            bs.age += dt;
            if (bs.age >= 1.55f) bs.active = false;
        }
        if (isNightNow) {
            bioSandStepCd -= dt;
            if (bioSandStepCd <= 0.0f) {
                bioSandStepCd = 0.28f;
                if (propEnabled(PropCrab) && !crabDragged && crabPause <= 0.0f && time >= crabShyUntil) spawnBioSand(crabX, 232.0f, 5.5f);
                if (propEnabled(PropHermit) && time >= hermit.hideUntil && time >= hermit.danceUntil) spawnBioSand(hermit.x, 232.0f, 4.8f);
                if (pearl.active && pearl.y >= pearl.floorY - 4.0f) {
                    const float pSpeed = fabsf(pearl.vx) + fabsf(pearl.vFloor);
                    spawnBioSand(pearl.x, clampf(pearl.floorY + 1.0f, 206.0f, 236.0f), pSpeed > 12.0f ? 6.4f : 5.4f);
                }
                for (int i = 0; i < activeFishCount; ++i) {
                    if (fish[i].activity == FishActivity::Swim && fish[i].y >= 178.0f) {
                        spawnBioSand(fish[i].x, 224.0f, 6.2f);
                        break;
                    }
                }
            }
        }
        // Golden-hour water-skimming pastel Dragonfly!
        if (!dfly.active) {
            if (warmGlow > 0.16f && !quiet) {
                dfly.nextIn -= dt;
                if (dfly.nextIn <= 0.0f) spawnDragonfly();
            }
        } else {
            dfly.age += dt;
            dfly.wingPhase += dt * 44.0f;
            dfly.x += dfly.vx * dt;
            const float distKiss = fabsf(dfly.x - dfly.kissX);
            const float dip = distKiss < 46.0f ? (1.0f - distKiss / 46.0f) * 9.0f : 0.0f;
            dfly.y = 35.0f + dip + fastSin(dfly.age * 7.2f) * 1.8f;
            if (!dfly.kissed && distKiss <= 7.0f) {
                dfly.kissed = true;
                spawnMiniRipple(dfly.x, 44.0f);
                rippleX = dfly.x;
                rippleY = 44.0f;
                rippleTime = 0.45f;
                emitSoundAt(SoundEvent::TapWater, dfly.x);
                for (int i = 0; i < activeFishCount; ++i) {
                    auto &f = fish[i];
                    if (f.activity == FishActivity::Swim && fabsf(f.x - dfly.x) < 88.0f && f.y < 145.0f) {
                        setFishMood(f, FishMood::Question, 1.8f);
                        f.reactionUntil = std::max(f.reactionUntil, time + 1.4f);
                    }
                }
            }
            if ((dfly.dir > 0 && dfly.x > float(W + 22)) || (dfly.dir < 0 && dfly.x < -22.0f) || dfly.age > 11.0f) {
                dfly.active = false;
            }
        }
        // 2.13. v11.0 Front-Glass Gravity Sliding Dewdrops & Cozy 3★ Bubble-Ring + Octopus/Seahorse Theater 2.0!
        // + v12.0 Split-Flap Roll Timer, Windy Gust Leaves & Rain Distant Sky-Flash / Soft Underwater Thunder!
        if (flipAnimAge >= 0.0f) {
            flipAnimAge += dt;
            if (flipAnimAge >= 0.38f) flipAnimAge = -1.0f;
        }
        if (stormFlashAge >= 0.0f) {
            stormFlashAge += dt;
            if (stormFlashAge >= 0.48f) stormFlashAge = -1.0f;
        }
        if (stormThunderAt > 0.0f && time >= stormThunderAt) {
            stormThunderAt = -1.0f;
            emitSound(SoundEvent::DistantThunder);
        }
        const bool rainyNow = (liveWeather == WeatherKind::Rain || wonder.type == WonderType::RainRainbow);
        if (rainyNow) {
            nextStormFlashIn -= dt;
            if (nextStormFlashIn <= 0.0f) {
                v12Rng = v12Rng * 1664525u + 1013904223u;
                nextStormFlashIn = 28.0f + float((v12Rng >> 16) % 20u);
                triggerDistantThunder();
            }
        }
        if (liveWeather == WeatherKind::Windy) {
            nextWindLeafIn -= dt;
            if (nextWindLeafIn <= 0.0f) {
                v12Rng = v12Rng * 1664525u + 1013904223u;
                nextWindLeafIn = 1.6f + float((v12Rng >> 16) % 24u) * 0.1f;
                const float ly = 28.0f + float((v12Rng >> 10) % 44u);
                spawnPetal(8.0f, ly, 26.0f + float((v12Rng >> 6) % 14u), 5.0f + float((v12Rng >> 2) % 5u), 0);
            }
        }
        if (rainyNow && activeGlassDewdrops() < 2u) {
            nextDewdropIn -= dt;
            if (nextDewdropIn <= 0.0f) {
                v11Rng = v11Rng * 1664525u + 1013904223u;
                nextDewdropIn = 9.0f + float((v11Rng >> 16) % 10u);
                spawnGlassDewdrop(-1.0f, 36.0f);
            }
        }
        for (auto &d : dewdrops) {
            if (!d.active) continue;
            d.age += dt;
            if (d.pause > 0.0f) {
                d.pause -= dt;
                d.vx *= 0.85f;
                d.x = clampf(d.x + tiltX * 6.0f * dt, 16.0f, float(W - 16));
            } else {
                // Organic surface-tension slide driven by real board tilt!
                d.vx = clampf(d.vx + tiltX * 28.0f * dt, -26.0f, 26.0f);
                d.vx *= (1.0f - std::min(0.4f, dt * 1.4f));
                d.x = clampf(d.x + d.vx * dt, 14.0f, float(W - 14));
                const float gDown = std::max(0.35f, 1.0f + tiltY * 0.65f);
                d.y += d.vy * gDown * dt;
                v11Rng = v11Rng * 1664525u + 1013904223u;
                if (((v11Rng >> 18) % 140u) == 0u) d.pause = 0.45f + float((v11Rng >> 12) % 4u) * 0.15f;
            }
            if (d.y >= 224.0f || d.age >= 24.0f) d.active = false;
        }
        // Cozy 3★ relaxed fish blowing rising hollow Bubble Rings + Coral Octopus cave-nap camo + Seahorse petal sway!
        bubbleRingBreathCd -= dt;
        if (bubbleRingBreathCd <= 0.0f && !quiet) {
            v11Rng = v11Rng * 1664525u + 1013904223u;
            bubbleRingBreathCd = 19.0f + float((v11Rng >> 16) % 11u);
            for (int i = 0; i < activeFishCount; ++i) {
                auto &f = fish[i];
                if (f.activity != FishActivity::Swim || f.hunger >= 0.65f) continue;
                if (affectionStars(f.species) >= 3) {
                    const float dir = f.facing >= 0.0f ? 1.0f : -1.0f;
                    spawnBubbleRing(f.x + dir * 12.0f, f.y - 2.0f, dir * 10.0f);
                    setFishMood(f, FishMood::Note, 1.8f);
                    emitSoundAt(SoundEvent::BelugaRing, f.x);
                    break;
                }
            }
        }
        for (int i = 0; i < activeFishCount; ++i) {
            auto &f = fish[i];
            if (f.activity != FishActivity::Swim) continue;
            if (f.species == 16 && (time < f.fullUntil || quiet) && fabsf(f.x - float(caveX)) < 58.0f) {
                // Coral Octopus gently blends pastel pink-coral near the cave arch while snoozing!
                f.camoUntil = std::max(f.camoUntil, time + 1.4f);
                if (f.mood == FishMood::None) setFishMood(f, FishMood::Sleep, 1.8f);
            } else if (f.species == 10 && f.mood == FishMood::None) {
                for (const auto &pt : petals) {
                    if (!pt.active) continue;
                    const float pdx = pt.x - f.x, pdy = pt.y - f.y;
                    if (pdx * pdx + pdy * pdy < 34.0f * 34.0f) {
                        f.phase += dt * 3.0f;
                        setFishMood(f, FishMood::Note, 1.4f);
                        break;
                    }
                }
            }
        }
        // 2.14. v13.0 Distant Deep-Sea Silver Minnow School & Tactile Sand Puffs!
        school.phase += dt * (2.6f + school.boost * 3.4f);
        school.boost = std::max(0.0f, school.boost - dt * 0.85f);
        school.turnCd = std::max(0.0f, school.turnCd - dt);
        const float schoolSpd = (quiet ? 6.5f : 10.5f) + school.boost * 24.0f;
        school.vx = float(school.dir) * schoolSpd;
        school.cx += school.vx * dt;
        school.cy = 84.0f + fastSin(school.phase * 0.28f) * 18.0f;
        if (school.cx < 34.0f) { school.cx = 34.0f; school.dir = 1; }
        else if (school.cx > float(W - 34)) { school.cx = float(W - 34); school.dir = -1; }
        for (auto &sp : sandPuffs) {
            if (!sp.active) continue;
            sp.age += dt;
            sp.x = clampf(sp.x + (sp.vx + sloshVelocity * 0.08f) * dt, 8.0f, float(W - 8));
            sp.y = clampf(sp.y + sp.vy * dt, 186.0f, 236.0f);
            sp.vx *= (1.0f - std::min(0.45f, dt * 1.6f));
            sp.vy += 15.0f * dt;
            if (sp.age >= 1.35f) sp.active = false;
        }
    }();
    // 3. Shy Shell-Swapping Mini Hermit Crab + Garden Eels (outlined noinline to keep Scene::step hot I-Cache lean!)
    const bool tankAllFull = allSwimmingFishFull();
    [&]() __attribute__((noinline)) {
    hermitSleeping = false;
    if (propEnabled(PropHermit)) {
    if (!hermit.spareActive && !quiet && time >= hermit.hideUntil) {
        hermit.nextSpareIn -= dt;
        if (hermit.nextSpareIn <= 0.0f) spawnSpareHermitShell();
    }
    if (time < hermit.hideUntil) {
        // Safely tucked inside shell!
    } else if (hermit.spareActive) {
        const float dx = hermit.spareX - hermit.x;
        if (fabsf(dx) > 9.0f) {
            hermit.facing = dx >= 0.0f ? 1.0f : -1.0f;
            hermit.x = clampf(hermit.x + hermit.facing * 17.0f * dt, 52.0f, 124.0f);
            hermit.inspectUntil = -1.0f;
        } else {
            if (hermit.inspectUntil < 0.0f) {
                hermit.inspectUntil = time + 1.65f;
            } else if (time >= hermit.inspectUntil) {
                // Swap into the shiny new spiral shell!
                hermit.shellStyle = hermit.spareStyle;
                hermit.spareActive = false;
                hermit.inspectUntil = -1.0f;
                hermit.danceUntil = time + 2.8f;
                hermitBannerUntil = time + 3.2f;
                emitSoundAt(SoundEvent::BubblePop, hermit.x);
                spawnPopBurst(hermit.x, hermit.y - 10.0f, hermit.shellStyle);
                spawnHeart(hermit.x, hermit.y - 16.0f);
            }
        }
    } else {
        // v18.0 Shy Hermit Crab politely waits until pellets settle >= 1.6s and big Shy Crab isn't sweeping/full,
        // then tiptoes over to nibble 1 left-sand snack and celebrates with a happy claw dance!
        hermitTargetFood = -1;
        int bestHF = -1;
        float bestHD = 78.0f;
        if (time >= hermit.danceUntil && time >= hermitFullUntil && time >= crabFullUntil &&
            crabTargetFood < 0 && fabsf(tiltX) <= 0.22f) {
            for (int fi = 0; fi < MAX_FOOD; ++fi) {
                if (!food[fi].active || food[fi].settledAt < 0.0f) continue;
                if (time - food[fi].settledAt < 1.6f) continue;
                if (food[fi].x < 42.0f || food[fi].x > 136.0f) continue;
                const float d = fabsf(food[fi].x - hermit.x);
                if (d < bestHD && d + 12.0f < fabsf(food[fi].x - crabX)) { bestHD = d; bestHF = fi; }
            }
        }
        if (bestHF >= 0) {
            hermitTargetFood = int8_t(bestHF);
            const float dx = food[bestHF].x - hermit.x;
            hermit.facing = dx >= 0.0f ? 1.0f : -1.0f;
            hermit.x = clampf(hermit.x + hermit.facing * 26.0f * dt, 44.0f, 138.0f);
            if (fabsf(food[bestHF].x - hermit.x) <= 12.0f) {
                food[bestHF].active = false;
                food[bestHF].owner = -1;
                hermitTargetFood = -1;
                hermit.danceUntil = time + 2.1f;
                hermitFullUntil = time + 22.0f;
                ++meals;
                spawnHeart(hermit.x, hermit.y - 16.0f);
                spawnTrailDot(hermit.x - 4.0f, hermit.y - 12.0f, -5.0f, -15.0f, 2);
                spawnTrailDot(hermit.x + 4.0f, hermit.y - 12.0f, 5.0f, -15.0f, 2);
                emitSoundAt(SoundEvent::FeedEat, hermit.x);
            }
        } else if (isNightNow && time >= hermit.danceUntil && time >= hermitWakeUntil) {
            // True nighttime rest: amble gently to cozy sheltered sand beside the anemone, then snooze with 'zZ'!
            const float nestX = clampf(anemoneX - 2.0f, 54.0f, 118.0f);
            const float dx = nestX - hermit.x;
            if (fabsf(dx) > 10.0f) {
                hermit.facing = dx >= 0.0f ? 1.0f : -1.0f;
                hermit.x = clampf(hermit.x + hermit.facing * 4.2f * dt, 52.0f, 124.0f);
            } else {
                hermitSleeping = true;
            }
        } else {
            const float spd = (time < hermit.danceUntil) ? 0.0f : (quiet ? 3.2f : 6.8f);
            hermit.x += hermit.vx * (spd / 7.2f) * dt;
            // v43.0 Seabed Critter Friendships: Hermit Crab curiously greets Floor Snail or taps Treasure Chest!
            hermitFriendCd = std::max(0.0f, hermitFriendCd - dt);
            if (!quiet && hermitFriendCd <= 0.0f && time >= hermit.danceUntil && time >= hermit.hideUntil) {
                if (propEnabled(PropSnail) && snail.surface == 1 && time >= snail.tuckedUntil &&
                    fabsf(hermit.x - snail.x) <= 24.0f) {
                    hermitFriendCd = 28.0f;
                    hermit.danceUntil = time + 1.5f;
                    snailFishMeetUntil = std::max(snailFishMeetUntil, time + 2.0f);
                    const float mx = (hermit.x + snail.x) * 0.5f;
                    spawnHeart(mx, hermit.y - 16.0f);
                    emitSoundAt(SoundEvent::MusicNote1, mx);
                } else if (propEnabled(PropChest) && !chestDragged && fabsf(hermit.x - chestX) <= 30.0f) {
                    hermitFriendCd = 34.0f;
                    hermit.inspectUntil = time + 1.4f;
                    hermit.danceUntil = time + 1.8f;
                    spawnTrailDot(chestX, chestY - 14.0f, 0.0f, -15.0f, 2);
                    spawnTrailDot(chestX + 4.0f, chestY - 12.0f, 4.0f, -13.0f, 2);
                    emitSoundAt(SoundEvent::MusicNote3, chestX);
                }
            }
            // v36.0 Gentle anti-overlap spacing vs Sand Crab (keeps <=26px greeting active without body walk-through!)
            if (propEnabled(PropCrab) && !crabDragged && !crabSettling && !crabSleeping) {
                const float sepDx = hermit.x - crabX;
                if (fabsf(sepDx) < 19.0f) {
                    const float pushDir = (sepDx == 0.0f) ? -1.0f : copysignf(1.0f, sepDx);
                    hermit.x = clampf(crabX + pushDir * 19.0f, 52.0f, 124.0f);
                    hermit.vx = pushDir * fabsf(hermit.vx);
                }
            }
            if (hermit.x < 52.0f) { hermit.x = 52.0f; hermit.vx = fabsf(hermit.vx); }
            else if (hermit.x > 124.0f) { hermit.x = 124.0f; hermit.vx = -fabsf(hermit.vx); }
            hermit.facing = hermit.vx >= 0.0f ? 1.0f : -1.0f;
        }
    }
    }
    // 4. Midnight Shooting Star reflection
    if (star.active) {
        star.age += dt;
        if (star.age >= star.duration) star.active = false;
    } else if (isNightNow) {
        star.nextIn -= dt;
        if (star.nextIn <= 0.0f) spawnShootingStar();
    }
    // 5. Underwater Laser Dot Toy bounce, zig-zag & comic fish chase collision!
    if (laserActive()) {
        for (int k = 3; k > 0; --k) { laserTrailX[k] = laserTrailX[k - 1]; laserTrailY[k] = laserTrailY[k - 1]; }
        laserTrailX[0] = laserX; laserTrailY[0] = laserY;
        laserZigIn -= dt;
        laserBumpCd = std::max(0.0f, laserBumpCd - dt);
        if (laserZigIn <= 0.0f) {
            laserZigIn = 0.75f + float(random() % 7) * 0.14f;
            const float ang = float(random() % 628) * 0.01f;
            laserVx = fastCos(ang) * 98.0f;
            laserVy = fastSin(ang) * 72.0f;
        }
        laserX += laserVx * dt;
        laserY += laserVy * dt;
        if (laserX < 26.0f) { laserX = 26.0f; laserVx = fabsf(laserVx); }
        else if (laserX > W - 26.0f) { laserX = float(W - 26); laserVx = -fabsf(laserVx); }
        if (laserY < 42.0f) { laserY = 42.0f; laserVy = fabsf(laserVy); }
        else if (laserY > 192.0f) { laserY = 192.0f; laserVy = -fabsf(laserVy); }
        if (laserBumpCd <= 0.0f) {
            for (int a = 0; a < activeFishCount; ++a) {
                if (fish[a].activity != FishActivity::Swim) continue;
                const float adx = fish[a].x - laserX, ady = fish[a].y - laserY;
                if (adx * adx + ady * ady > 28.0f * 28.0f) continue;
                for (int b = a + 1; b < activeFishCount; ++b) {
                    if (fish[b].activity != FishActivity::Swim) continue;
                    const float dx = fish[b].x - fish[a].x, dy = fish[b].y - fish[a].y;
                    if (dx * dx + dy * dy < 17.0f * 17.0f) {
                        laserBumpCd = 1.15f;
                        fish[a].vx = dx >= 0.0f ? -36.0f : 36.0f;
                        fish[b].vx = dx >= 0.0f ? 36.0f : -36.0f;
                        fish[a].dizzyUntil = std::max(fish[a].dizzyUntil, time + 1.35f);
                        fish[b].dizzyUntil = std::max(fish[b].dizzyUntil, time + 1.35f);
                        setFishMood(fish[a], FishMood::Dizzy, 1.35f);
                        setFishMood(fish[b], FishMood::Dizzy, 1.35f);
                        emitSoundAt(SoundEvent::KeepyBoop, (fish[a].x + fish[b].x) * 0.5f);
                        spawnPopBurst((fish[a].x + fish[b].x) * 0.5f, (fish[a].y + fish[b].y) * 0.5f, 1);
                        break;
                    }
                }
                if (laserBumpCd > 0.0f) break;
            }
        }
    }
    // 6. 4-7-8 Underwater Breathing Guide harmonic phase cues & soothing bubble release!
    if (breathingActive()) {
        const uint8_t ph = breathingPhase();
        if (ph != lastBreathPhase) {
            lastBreathPhase = ph;
            emitSound(ph == 0 ? SoundEvent::MusicNote1 : ph == 1 ? SoundEvent::MusicNote3 : SoundEvent::MusicNote5);
        }
        if (ph == 2 && (random() % 18) == 0) {
            const float ang = float(random() % 628) * 0.01f;
            spawnTrailDot(160.0f + fastCos(ang) * 26.0f, 118.0f + fastSin(ang) * 20.0f, fastCos(ang) * 4.0f, -14.0f, 2);
        }
    }

    // 7. MusicBox & FFat Jukebox Rhythm Micro-Theater: lively fish gently bounce & hum musical notes on the beat!
    if ((ambMode == AmbientMode::MusicBox || ambMode == AmbientMode::Jukebox) && !muted && !quiet) {
        const float prevBeat = floorf(musicBeatClock);
        musicBeatClock += dt * 1.65f;
        if (floorf(musicBeatClock) > prevBeat && activeFishCount > 0) {
            const int beatIdx = int(musicBeatClock) % activeFishCount;
            auto &df = fish[beatIdx];
            if (df.activity == FishActivity::Swim && df.puffHold <= 0.0f && df.quirk == FishQuirk::None) {
                df.vy = clampf(df.vy - 9.5f, -24.0f, 18.0f);
                df.phase += 0.35f;
                if ((int(musicBeatClock) % 4) == 0 && df.mood == FishMood::None) {
                    setFishMood(df, FishMood::Note, 1.35f);
                }
            }
        }
    }
    if (!quiet && !stirring && wonder.type == WonderType::None) {
        nextGlassPeekIn -= dt;
        if (nextGlassPeekIn <= 0.0f) {
            nextGlassPeekIn = 38.0f + float(random() % 24);
            bool anyFood = false;
            for (const auto &pel : food) if (pel.active) { anyFood = true; break; }
            if (!anyFood) triggerGlassPeek();
        }
    }
    if (crabEatenStreak > 0 && time >= crabStreakResetAt) crabEatenStreak = 0;
    // Cute shy baby sand crab scuttling along the foreground sand bed (+ steep-tilt Water Slide + Night Nap + pellet scavenging!).
    crabTargetFood = -1;
    crabSleeping = false;
    if (!propEnabled(PropCrab)) {
        // Hidden via Scenery Studio
    } else if (crabDragged || crabSettling) {
        // Wiggle legs & wave claws excitedly while lifted or fluttering down to the sand!
        crabWalk += dt * 4.2f;
    } else if (time >= crabShyUntil) {
        if (fabsf(tiltX) > 0.22f) {
            const bool steepSlide = fabsf(tiltX) > 0.42f;
            crabDir = tiltX > 0 ? 1.0f : -1.0f;
            crabPause = 0.0f;
            crabX = clampf(crabX + tiltX * (steepSlide ? 86.0f : 48.0f) * dt, 44.0f, float(W - 44));
            crabWalk += dt * (steepSlide ? 3.8f : 2.2f);
            if (steepSlide && crabHop <= 0.1f) {
                crabHop = 0.72f;
                crabWaveUntil = std::max(crabWaveUntil, time + 0.90f);
                spawnTrailDot(crabX - crabDir * 8.0f, crabY - 8.0f, -crabDir * 10.0f, -14.0f, 2);
            }
        } else {
            // Check if any food pellet settled on the sandy floor for our little crab to gobble up
            // (until the crab itself gets happily stuffed after 4 treats!).
            int bestFood = -1;
            float bestDist = tankAllFull ? 240.0f : 155.0f;
            if (time >= crabFullUntil) {
                for (int fi = 0; fi < MAX_FOOD; ++fi) {
                    if (!food[fi].active || food[fi].settledAt < 0.0f) continue;
                    if (food[fi].x < 28.0f || food[fi].x > float(W - 28)) continue;
                    const float d = fabsf(food[fi].x - crabX);
                    if (d < bestDist) { bestDist = d; bestFood = fi; }
                }
            }
            if (bestFood >= 0) {
                crabTargetFood = int8_t(bestFood);
                crabPause = 0.0f;
                const float dx = food[bestFood].x - crabX;
                crabDir = dx >= 0.0f ? 1.0f : -1.0f;
                const float crabSpeed = tankAllFull ? 54.0f : 42.0f;
                crabX = clampf(crabX + crabDir * crabSpeed * dt, 34.0f, float(W - 34));
                crabWalk += dt * (tankAllFull ? 3.8f : 3.0f);
                crabWaveUntil = std::max(crabWaveUntil, time + 0.25f);
                if (fabsf(food[bestFood].x - crabX) <= 13.0f) {
                    food[bestFood].active = false;
                    crabTargetFood = -1;
                    ++crabEatenStreak;
                    crabStreakResetAt = time + 22.0f;
                    crabHop = crabEatenStreak >= 2 ? 1.0f : 0.92f;
                    crabWaveUntil = time + (crabEatenStreak >= 2 ? 2.4f : 1.7f);
                    crabPause = tankAllFull ? 0.38f : 0.72f;
                    ++meals;
                    spawnHeart(crabX, crabY - 22.0f);
                    if (crabEatenStreak >= 2) {
                        // Celebratory double-claw dance & extra heart when sweeping 2+ leftovers!
                        spawnHeart(crabX + crabDir * 7.0f, crabY - 28.0f);
                        spawnPopBurst(crabX, crabY - 16.0f, 0);
                    }
                    if (crabEatenStreak >= 4) {
                        // Happy stuffed crab takes a 25s rest so extra pellets gently sink into the sand!
                        crabFullUntil = time + 25.0f;
                        crabEatenStreak = 0;
                        for (int cb = 0; cb < 3; ++cb) {
                            spawnTrailDot(crabX + float(cb - 1) * 4.0f, crabY - 15.0f - cb * 3.0f,
                                          float(cb - 1) * 3.0f, -18.0f, 3 - (cb & 1));
                        }
                    } else {
                        spawnTrailDot(crabX - 5.0f, crabY - 14.0f, -6.0f, -16.0f, 2);
                        spawnTrailDot(crabX + 5.0f, crabY - 14.0f, 6.0f, -16.0f, 2);
                    }
                    emitSoundAt(SoundEvent::FeedEat, crabX);
                }
            } else if (isNightNow && time >= crabWaveUntil && time >= crabWakeUntil) {
                // True nighttime nap: gently tuck beside sheltered anemone/left sand clearing and doze with 'zZ'!
                const float nestX = clampf(anemoneX + 34.0f, 64.0f, 138.0f);
                const float ndx = nestX - crabX;
                if (fabsf(ndx) > 14.0f) {
                    crabDir = ndx >= 0.0f ? 1.0f : -1.0f;
                    crabX = clampf(crabX + crabDir * 6.5f * dt, 44.0f, float(W - 44));
                    crabWalk += dt * 0.55f;
                } else {
                    crabSleeping = true;
                }
            } else if (crabPause > 0.0f) {
                crabPause = std::max(0.0f, crabPause - dt);
            } else {
                const float speed = (13.0f - 5.0f * quietBlend);
                const float minPatrol = std::max(44.0f, crabHomeX - 46.0f);
                const float maxPatrol = std::min(float(W - 44), crabHomeX + 46.0f);
                crabX += crabDir * speed * dt;
                crabWalk += dt * (1.0f - 0.4f * quietBlend);
                if (propEnabled(PropHermit) && !hermitHiding() && !hermitSleeping) {
                    const float sepDx = crabX - hermit.x;
                    if (fabsf(sepDx) < 19.0f) {
                        const float awayDir = (sepDx == 0.0f) ? 1.0f : copysignf(1.0f, sepDx);
                        crabX = clampf(hermit.x + awayDir * 19.0f, minPatrol, maxPatrol);
                        crabDir = awayDir;
                        crabPause = 0.8f;
                    }
                }
                if (crabX <= minPatrol) { crabX = minPatrol; crabDir = 1.0f; crabPause = 1.8f; }
                else if (crabX >= maxPatrol) { crabX = maxPatrol; crabDir = -1.0f; crabPause = 1.8f; }
                else if (fmodf(ambientTime, 7.0f) < dt) { crabPause = 1.3f; }
            }
        }
        // Keep strolling crab strictly grounded inside the 3D sand contour as it walks across the basin!
        const float minCrabY = sandMidSlopeY(crabX) + 6.0f;
        if (crabY < minCrabY) crabY = minCrabY;
    }
    // Peeking seabed garden eels: burrow underground & pop up in new sandy spots periodically,
    // never dragged like solid props!
    if (propEnabled(PropEels)) {
    if (!quiet && time >= nextEelRelocateAt) {
        bool anyBusy = false;
        for (const auto &e : eels) anyBusy |= (time < e.hideUntil || e.pendingRelocate);
        if (!anyBusy) triggerGardenEelRelocate();
    }
    if (eelPeekabooCooldown > 0.0f) eelPeekabooCooldown = std::max(0.0f, eelPeekabooCooldown - dt);
    for (int ei = 0; ei < GardenEelCount; ++ei) {
        auto &e = eels[ei];
        const float prevRetract = e.retract;
        if (disturbance > 0.12f) e.hideUntil = std::max(e.hideUntil, time + 3.4f);
        const float targetRetract = (time < e.hideUntil || e.pendingRelocate) ? 1.0f : 0.0f;
        const float speed = targetRetract > e.retract ? 10.5f : 2.0f;
        e.retract += (targetRetract - e.retract) * std::min(1.0f, dt * speed);
        // Garden Eel Peekaboo Comedy!
        // A: Popping back up right beside a passing fish gives it a comical C-Start mini-jump!
        if (eelPeekabooCooldown <= 0.0f && prevRetract >= 0.45f && e.retract < 0.45f && !quiet) {
            for (int fi = 0; fi < activeFishCount; ++fi) {
                auto &f = fish[fi];
                if (f.activity != FishActivity::Swim || f.puffHold > 0.0f) continue;
                const float dx = f.x - e.x, dy = f.y - (e.y - e.maxH);
                if (dx * dx + dy * dy < 36.0f * 36.0f) {
                    f.scareUntil = time + 0.75f;
                    f.cStartTimer = 0.14f;
                    f.cStartDir = dx >= 0.0f ? 1.0f : -1.0f;
                    f.vx = f.cStartDir * 44.0f;
                    f.vy = -34.0f;
                    setFishMood(f, FishMood::Surprised, 1.15f);
                    eelPeekabooCooldown = 14.0f;
                    break;
                }
            }
        } else if (eelPeekabooCooldown <= 0.0f && e.retract < 0.20f && time >= e.hideUntil && !quiet) {
            // B: Curious low-swimming fish approaches extended eel -> eel ducks down, fish stares at empty burrow '?'!
            for (int fi = 0; fi < activeFishCount; ++fi) {
                auto &f = fish[fi];
                if (f.activity != FishActivity::Swim || f.quirk != FishQuirk::None) continue;
                const float dx = f.x - e.x, dy = f.y - (e.y - e.maxH);
                if (dx * dx + dy * dy < 24.0f * 24.0f) {
                    e.hideUntil = time + 2.2f;
                    f.vx *= 0.15f;
                    f.quirk = FishQuirk::DoryPause;
                    f.quirkUntil = time + 1.15f;
                    setFishMood(f, FishMood::Question, 1.3f);
                    eelPeekabooCooldown = 16.0f;
                    break;
                }
            }
        }
        // Once completely tucked underground, tunnel invisibly to the fresh sandy spot & emerge!
        if (e.pendingRelocate && e.retract >= 0.94f) {
            e.x = e.targetX;
            e.pendingRelocate = false;
            e.hideUntil = std::min(e.hideUntil, time + 0.45f + ei * 0.18f);
            spawnTrailDot(e.x, e.y - 2.0f, float(ei - 1) * 3.0f, -10.0f, 2);
        }
        e.phase += dt * (2.4f - 0.9f * quietBlend);
        // Cautious left-right glance while peeking back out after hiding, else track finger/fish!
        float targetLook = fastSin(ambientTime * 0.42f + ei * 2.15f) >= 0.0f ? 0.85f : -0.85f;
        if (time >= e.hideUntil && e.retract > 0.10f) {
            targetLook = fastSin(time * 5.2f + ei * 1.4f);
        } else if (stirring && ((stirX - e.x) * (stirX - e.x) + (stirY - e.y) * (stirY - e.y)) < 135.0f * 135.0f) {
            targetLook = clampf((stirX - e.x) / 34.0f, -1.0f, 1.0f);
        } else {
            float bestD2 = 105.0f * 105.0f;
            for (int fi = 0; fi < activeFishCount; ++fi) {
                if (fish[fi].activity != FishActivity::Swim) continue;
                const float dx = fish[fi].x - e.x, dy = fish[fi].y - (e.y - e.maxH);
                const float d2 = dx * dx + dy * dy;
                if (d2 < bestD2) {
                    bestD2 = d2;
                    targetLook = clampf(dx / 32.0f, -1.0f, 1.0f);
                }
            }
        }
        e.look += (targetLook - e.look) * std::min(1.0f, dt * 4.6f);
        // Shy Garden Eels secretly stretch out and peck any settled leftover pellet beside their burrows!
        if (e.retract < 0.25f && time >= e.hideUntil && time >= e.nibbleUntil) {
            for (int fi = 0; fi < MAX_FOOD; ++fi) {
                auto &pel = food[fi];
                if (!pel.active || pel.settledAt < 0.0f) continue;
                const float pdx = pel.x - e.x;
                if (fabsf(pdx) < 26.0f && time - pel.settledAt >= 0.45f) {
                    pel.active = false;
                    e.nibbleDir = pdx >= 0.0f ? 1.0f : -1.0f;
                    e.nibbleUntil = time + 0.95f;
                    e.look = e.nibbleDir;
                    ++meals;
                    spawnHeart(e.x + e.nibbleDir * 4.0f, e.y - e.maxH - 8.0f);
                    spawnTrailDot(e.x + e.nibbleDir * 5.0f, e.y - e.maxH - 2.0f, e.nibbleDir * 4.0f, -14.0f, 2);
                    emitSoundAt(SoundEvent::FeedEat, e.x);
                    break;
                }
            }
        }
    }
    }
    // Dumbo Octopus pastel galaxy ink puffs!
    for (auto &puff : inkPuffs) {
        if (!puff.active) continue;
        puff.age += dt;
        puff.y -= 5.0f * dt;
        if (puff.age >= 1.85f) puff.active = false;
    }
    // Expanding shockwaves (Puffer mega-blast, Koi Zen golden ripples, Starlight Jelly lantern glow)!
    for (auto &w : shockWaves) {
        if (!w.active) continue;
        w.age += dt;
        if (w.age >= w.duration) w.active = false;
    }
    // Beluga's signature expanding Aquarium Bubble Rings!
    for (auto &ring : bubbleRings) {
        if (!ring.active) continue;
        ring.age += dt;
        ring.x = clampf(ring.x + (ring.vx + tiltX * 24.0f) * dt, 22.0f, float(W - 22));
        ring.vx *= std::max(0.0f, 1.0f - dt * 1.1f);
        ring.y -= 13.5f * dt;
        ring.r = std::min(19.0f, 7.0f + ring.age * 4.2f);
        if (ring.age >= 3.8f || ring.y < 30.0f) ring.active = false;
    }
    // Floating sakura / koi petals & icy crystal sparks (coupled to real board gravity tilt!).
    for (auto &pt : petals) {
        if (!pt.active) continue;
        pt.age += dt;
        pt.x += (pt.vx + fastSin(time * 3.0f + pt.age * 4.5f) * 8.0f + tiltX * 32.0f) * dt;
        pt.y += (pt.vy + tiltY * 14.0f) * dt;
        pt.vy += 4.5f * dt;
        if (pt.age >= 2.2f || pt.y < 24.0f || pt.y > 212.0f) pt.active = false;
    }
    // Gentle corner glass mist condensation (~16-20 min calm daytime cadence if enabled).
    if (glassMistEnabled && !quiet && wonder.type == WonderType::None && !glassMistActive()) {
        nextMistIn -= dt;
        if (nextMistIn <= 0.0f) {
            spawnGlassMist();
        }
    }
    }();
    if (tankTheme == TankTheme::Aurora && !isUnlocked(21)) auroraVisitTimer += dt;
    // Hidden Mystery Visitor triggers & graceful 3D cameo drift (4 hidden friends; reboot-proof v40 milestones for #15 & #21!).
    if (!visitor.active && time >= visitorCooldown) [&]() __attribute__((noinline)) {
        const float nightNow = quiet ? 1.0f : clampf(1.0f - daylight, 0.0f, 1.0f);
        const bool anyNightWonderSeen = (wonderCounts[3] > 0 || wonderCounts[4] > 0 || wonderCounts[7] > 0 || wonderCounts[8] > 0);
        const bool jellyReady = !(unlockedHidden & 1) && (clamOpens >= 2 || bubblesPopped >= 4 || (quiet && ambientTime >= 15.0f));
        const bool axoReady = !(unlockedHidden & 2) && (
            (tankTheme == TankTheme::Sakura && (meals >= 3 || pets >= 3)) ||
            (pets >= 6 && meals >= 6) ||
            (crabTaps >= 5 && meals >= 3) ||
            (tankTheme == TankTheme::Sakura && meals >= 12)
        );
        const bool belugaReady = !(unlockedHidden & 4) && (focusSessions >= 1 || photoCalls >= 3 || meals >= 18);
        const bool dragonReady = !(unlockedHidden & 8) && (
            (tankTheme == TankTheme::Aurora && auroraVisitTimer >= 20.0f && (bubblesPopped >= 2 || nightBubblePops >= 1)) ||
            (nightNow > 0.5f && nightBubblePops >= 4) ||
            (tankTheme == TankTheme::Aurora && auroraVisitTimer >= 12.0f && anyNightWonderSeen)
        );
        if (jellyReady) spawnVisitor(0);
        else if (axoReady) spawnVisitor(1);
        else if (belugaReady) spawnVisitor(2);
        else if (dragonReady) spawnVisitor(3);
    }();
    if (visitor.active) [&]() __attribute__((noinline)) {
        const int hSlot = hiddenSlotForSpecies(visitor.species);
        const bool highFloat = hSlot == 0 || hSlot == 3;
        const bool celebrating = (visitor.celebrateQ > 0u);
        visitor.phase += dt * (celebrating ? 5.6f : 3.1f);
        visitor.ttl -= dt;
        const float curZ = float(visitor.zQ) * (1.0f / 255.0f);
        if (celebrating) {
            // v40.0 Celebratory 3D Unlock Finale: glides right to front glass (z->0.94), spirals/bows with species magic!
            const float prog = clampf((3.2f - visitor.ttl) * (1.0f / 3.2f), 0.0f, 1.0f);
            const float nextZ = clampf(curZ + (0.94f - curZ) * std::min(1.0f, dt * 3.8f), 0.18f, 0.96f);
            visitor.zQ = static_cast<uint8_t>(nextZ * 255.0f + 0.5f);
            visitor.celebrateQ = static_cast<uint8_t>(clampf((1.0f - prog) * 255.0f, 1.0f, 255.0f));
            if (visitor.species == 21) {
                // Ice Seadragon 3D Frost-Helix Ascension!
                visitor.x = clampf(visitor.x + fastCos(prog * 6.2831853f) * 20.0f * dt, 34.0f, float(W - 34));
                visitor.y = clampf(visitor.y - 11.0f * dt + fastSin(prog * 6.2831853f) * 6.0f * dt, 44.0f, 174.0f);
            } else if (visitor.species == 15) {
                // Sakura Axolotl joyful front-glass rosy bounce!
                visitor.x = clampf(visitor.x + fastSin(prog * 6.2831853f) * 10.0f * dt, 34.0f, float(W - 34));
                visitor.y = clampf(visitor.y - fastSin(prog * 3.1415926f) * 10.0f * dt, 58.0f, 178.0f);
            } else {
                visitor.x = clampf(visitor.x + visitor.vx * 0.45f * dt, 30.0f, float(W - 30));
                visitor.y = clampf(visitor.y - 6.0f * dt, 44.0f, 176.0f);
            }
            visitor.sparkleTimer -= dt;
            if (visitor.sparkleTimer <= 0.0f) {
                visitor.sparkleTimer = 0.22f;
                if (visitor.species == 15) {
                    spawnPetal(visitor.x + fastSin(visitor.phase) * 8.0f, visitor.y - 4.0f, fastCos(visitor.phase) * 8.0f, -12.0f, 0u);
                } else if (visitor.species == 21) {
                    spawnPetal(visitor.x + fastCos(visitor.phase) * 10.0f, visitor.y - 4.0f, fastSin(visitor.phase) * 10.0f, -13.0f, 2u);
                } else {
                    spawnTrailDot(visitor.x, visitor.y - 4.0f, 0.0f, -14.0f, 2);
                }
            }
        } else {
            // v40.0 True 3D Cameo Approach: emerges from deep back water (z: 0.18 -> 0.80) pausing gently near center!
            const float targetZ = (visitor.ttl < 2.4f) ? 0.22f : 0.80f;
            const float nextZ = clampf(curZ + (targetZ - curZ) * std::min(1.0f, dt * 1.15f), 0.16f, 0.88f);
            visitor.zQ = static_cast<uint8_t>(nextZ * 255.0f + 0.5f);
            const bool nearCenter = (visitor.x > 96.0f && visitor.x < float(W - 96) && visitor.ttl > 3.5f && visitor.ttl < 14.0f);
            const float speedMul = (nearCenter ? 0.62f : 1.0f) * fishDepthSpeedMul(nextZ);
            visitor.x += visitor.vx * speedMul * dt;
            const float baseY = hSlot == 0 ? 82.0f : hSlot == 1 ? 148.0f : hSlot == 2 ? 98.0f : 86.0f;
            visitor.y = baseY + fastSin(visitor.phase * (highFloat ? 1.3f : 0.9f)) * (highFloat ? 14.0f : 9.0f);
            if (visitor.x < 30.0f && visitor.vx < 0 && visitor.ttl > 3.0f) visitor.vx = -visitor.vx;
            if (visitor.x > W - 30.0f && visitor.vx > 0 && visitor.ttl > 3.0f) visitor.vx = -visitor.vx;
            visitor.sparkleTimer -= dt;
            if (visitor.sparkleTimer <= 0.0f) {
                visitor.sparkleTimer = 0.34f;
                if (visitor.species == 15) {
                    spawnPetal(visitor.x - copysignf(8.0f, visitor.vx), visitor.y + 2.0f, -copysignf(4.0f, visitor.vx), -10.0f, 0u);
                } else if (visitor.species == 21) {
                    spawnPetal(visitor.x - copysignf(8.0f, visitor.vx), visitor.y + 2.0f, -copysignf(5.0f, visitor.vx), -11.0f, 2u);
                } else {
                    spawnTrailDot(visitor.x - copysignf(8.0f, visitor.vx), visitor.y + 4.0f, 0.0f, -8.0f, 2);
                }
            }
        }
        if (visitor.ttl <= 0.0f || visitor.x < -28.0f || visitor.x > W + 28.0f) {
            visitor.active = false;
            visitor.celebrateQ = 0u;
            visitorCooldown = time + 25.0f;
        }
    }();
    // Graceful farewell swim-out for departing fish!
    for (auto &lf : leaving) {
        if (!lf.active) continue;
        lf.age += dt;
        lf.phase += dt * 4.2f;
        lf.x += lf.vx * dt;
        lf.y = clampf(lf.y + fastSin(lf.phase * 0.9f) * 8.0f * dt, 38.0f, 188.0f);
        if (fmodf(lf.age, 0.35f) < dt) {
            spawnTrailDot(lf.x - copysignf(9.0f, lf.vx), lf.y, -copysignf(6.0f, lf.vx), -12.0f, 2);
        }
        if (lf.x < -30.0f || lf.x > float(W + 30) || lf.age > 9.0f) lf.active = false;
    }
    // Natural eco-attracted Drop-In Wild Guest (~3-5 min cadence when tank is calm)!
    if (!dropIn.active && !visitor.active && !quiet && wonder.type == WonderType::None) {
        nextGuestIn -= dt;
        if (nextGuestIn <= 0.0f) {
            if (!spawnDropInGuest()) nextGuestIn = 180.0f;
        }
    }
    if (dropIn.active) {
        dropIn.elapsed += dt;
        dropIn.phase += dt * 3.4f;
        if (dropIn.mood != FishMood::None && time >= dropIn.moodUntil) dropIn.mood = FishMood::None;
        if (!dropIn.leaving && dropIn.elapsed >= dropIn.visitDuration) {
            dropIn.leaving = true;
            dropIn.dir = dropIn.x < float(W) * 0.5f ? int8_t(-1) : int8_t(1);
            dropIn.mood = FishMood::Note;
            dropIn.moodUntil = time + 3.0f;
            spawnBigBubble(clampf(dropIn.x, 18.0f, float(W - 18)), clampf(dropIn.y - 6.0f, 36.0f, 186.0f), 5.2f, 1);
        }
        if (dropIn.leaving) {
            const float targetVx = dropIn.dir * 42.0f;
            dropIn.vx += (targetVx - dropIn.vx) * std::min(1.0f, dt * 2.5f);
            dropIn.x += dropIn.vx * dt;
            dropIn.y = clampf(dropIn.y + fastSin(dropIn.phase) * 9.0f * dt, 42.0f, 182.0f);
            if (dropIn.x < -30.0f || dropIn.x > float(W + 30)) dropIn.active = false;
        } else {
            // Curious drop-in guest glides in, nibbles floating & seabed leftovers if fed, and says hi to residents!
            Food *guestFood = nullptr;
            float bestFood = 148.0f * 148.0f;
            for (auto &pel : food) {
                if (!pel.active) continue;
                const float fdx = pel.x - dropIn.x, fdy = pel.y - dropIn.y;
                const float d2 = fdx * fdx + fdy * fdy;
                if (d2 < bestFood) { bestFood = d2; guestFood = &pel; }
            }
            float desiredVx = dropIn.dir * 20.0f;
            float targetY = float(species[dropIn.species].preferredDepth) + fastSin(dropIn.phase * 0.5f) * 14.0f;
            if (guestFood) {
                const float fdx = guestFood->x - dropIn.x, fdy = guestFood->y - dropIn.y;
                desiredVx = clampf(fdx * 2.6f, -38.0f, 38.0f);
                targetY = guestFood->y;
                if (fdx * fdx + fdy * fdy < 196.0f) {
                    guestFood->active = false;
                    ++meals;
                    addAffection(dropIn.species, 8);
                    spawnHeart(dropIn.x, dropIn.y - 12.0f);
                    dropIn.mood = FishMood::Heart;
                    dropIn.moodUntil = time + 2.0f;
                    emitSoundAt(SoundEvent::FeedEat, dropIn.x);
                }
            } else if (dropIn.x < 42.0f && dropIn.elapsed > 1.8f) {
                dropIn.dir = 1;
            } else if (dropIn.x > float(W - 42) && dropIn.elapsed > 1.8f) {
                dropIn.dir = -1;
            }
            dropIn.vx += (desiredVx - dropIn.vx) * std::min(1.0f, dt * 2.2f);
            dropIn.vy += (clampf((targetY - dropIn.y) * 1.1f, -26.0f, 26.0f) - dropIn.vy) * std::min(1.0f, dt * 2.5f);
            dropIn.x += dropIn.vx * dt;
            dropIn.y = clampf(dropIn.y + dropIn.vy * dt, 40.0f, 184.0f);
        }
        if (fabsf(dropIn.vx) > 1.2f) {
            const float gDir = dropIn.vx >= 0.0f ? 1.0f : -1.0f;
            if (dropIn.facing < gDir) dropIn.facing = std::min(gDir, dropIn.facing + dt * 12.5f);
            else if (dropIn.facing > gDir) dropIn.facing = std::max(gDir, dropIn.facing - dt * 12.5f);
        }
    }
    if (charm.active) {
        charm.age += dt;
        charm.y -= 14.0f * dt;
        if (charm.age >= 2.8f) charm.active = false;
    }
    stepFocusAndBreakTimers(dt);
    // v43.6 I-Cache fast-path guards: skip cold stepWonder (2.7 KiB) & stepSocialTheater (2.2 KiB) when only timers tick!
    if (wonder.type == WonderType::None && !stirring && nightStirAccum <= 0.0f &&
        nextWonderIn > dt && nextRainIn > dt * 4.0f) {
        const float rainPace = liveWeather == WeatherKind::Rain ? 4.0f : 1.0f;
        if (nextRainIn > 0.0f) nextRainIn = std::max(0.0f, nextRainIn - dt * rainPace);
        nextWonderIn -= dt;
    } else {
        stepWonder(dt);
    }
    if (socialCooldown > dt && dramaCooldown > dt && pufferBumpCooldown > dt) {
        socialCooldown -= dt;
        dramaCooldown -= dt;
        pufferBumpCooldown -= dt;
        if (juvenileFollowCooldown > 0.0f) juvenileFollowCooldown = std::max(0.0f, juvenileFollowCooldown - dt);
    } else {
        stepSocialTheater(dt);
    }
    stepBabies(dt);
    stepLivingEcosystem(dt);
    if (!isNightlightMode() && (bubbleCat.active || bubbleCat.nextIn <= dt)) {
        stepBubbleCat(dt);
    } else if (pureViewMode != PureViewMode::Nightlight) {
        bubbleCat.nextIn -= dt;
    }
    for (auto &heart : hearts) {
        if (!heart.active) continue;
        heart.age += dt;
        if (heart.age >= HeartLifetime) heart.active = false;
    }
    bool anyFoodActive = false;
    for (const auto &pellet : food) { if (pellet.active) { anyFoodActive = true; break; } }
    Food *targets[N]{};
    bool foodAvailable = false;
    if (anyFoodActive) [&]() __attribute__((noinline)) {
    const float bottomHold = tankAllFull ? 10.0f : 6.0f;
    const float maxFoodLife = tankAllFull ? 22.0f : 14.0f;
    for (auto &pellet : food) {
        if (!pellet.active) continue;
        const bool expiredBottom = (pellet.settledAt >= 0.0f && time - pellet.settledAt >= bottomHold);
        if (expiredBottom || time - pellet.readyAt >= maxFoodLife) {
            // Natural eco-dissolve into sand: 2 gentle rising micro-bubbles + nourish nearest water plant!
            spawnTrailDot(pellet.x - 2.0f, pellet.y - 2.0f, -3.0f, -13.0f, 2);
            spawnTrailDot(pellet.x + 2.0f, pellet.y - 3.0f, 3.0f, -16.0f, 1);
            int nearestWp = 0;
            if (fabsf(pellet.x - float(waterPlantX[1])) < fabsf(pellet.x - float(waterPlantX[0]))) nearestWp = 1;
            plantNourish[nearestWp] = 1.0f;
            // Closed-loop nutrient return: dissolved leftover pellet genuinely nourishes nearest seagrass bed!
            int nearestGrass = 0;
            if (fabsf(pellet.x - float(grassX[1])) < fabsf(pellet.x - float(grassX[0]))) nearestGrass = 1;
            auto &pe = plantEco[nearestGrass];
            pe.growth = std::min(1.0f, pe.growth + 0.13f * (1.0f - pe.growth * 0.45f));
            ecoDirty = true;
            spawnBigBubble(clampf(float(waterPlantX[nearestWp]) + float(int(random() % 11) - 5), 20.0f, float(W - 20)),
                           clampf(waterPlantY[nearestWp] - 28.0f, 60.0f, 186.0f), 4.6f, 1);
            pellet.active = false;
            continue;
        }
        if (pellet.settledAt >= 0) {
            // Steep board tilt gently rolls settled pellets downhill along the sandy bed!
            if (fabsf(tiltX) > 0.30f) {
                pellet.x = clampf(pellet.x + tiltX * 26.0f * dt, 18.0f, 302.0f);
            }
            continue;
        }
        if (pellet.inAir) {
            // v29.5 Dropped into open air above a tilted waterline: free-fall fast until hitting the real waterline ("plop!")
            const float surfY = waterSurfaceYAt(pellet.x);
            pellet.x = clampf(pellet.x + pellet.drift * 0.35f * dt, 18.0f, 302.0f);
            pellet.y += 84.0f * dt;
            if (pellet.y >= surfY) {
                pellet.inAir = false;
                pellet.y = clampf(surfY + 1.5f, 12.0f, 198.0f);
                spawnMiniRipple(pellet.x, surfY + 1.0f);
                spawnTrailDot(clampf(pellet.x - 3.0f, 12.0f, float(W - 12)), surfY + 1.0f, -11.0f, -13.0f, 1);
                spawnTrailDot(clampf(pellet.x + 3.0f, 12.0f, float(W - 12)), surfY + 1.0f,  11.0f, -13.0f, 1);
                rippleX = pellet.x;
                rippleY = clampf(surfY + 1.0f, 10.0f, 108.0f);
                rippleTime = 0.42f;
                emitSoundAt(SoundEvent::SurfaceKiss, pellet.x);
            }
            continue;
        }
        float swirlPushX = 0.0f, swirlPushY = 0.0f;
        if (stirEnergy > 0.1f) {
            const float sdx = pellet.x - stirX, sdy = pellet.y - stirY;
            if (sdx * sdx + sdy * sdy < 48.0f * 48.0f) {
                swirlPushX = stirVx * 0.42f * stirEnergy;
                swirlPushY = stirVy * 0.28f * stirEnergy;
            }
        }
        pellet.x = clampf(pellet.x + (tiltX * 44 + sloshVelocity * .10f + pellet.drift + swirlPushX) * dt, 18, 302);
        pellet.drift *= 1 - dt * .9f;
        const float nextY = pellet.y + dt * (pellet.sink + tiltY * 15 + swirlPushY);
        // Don't let food pass through the fishes' reachable depth band.
        // It settles just above the sand and remains available for a while.
        if (nextY >= 203) {
            pellet.y = 203;
            pellet.settledAt = time;
            pellet.drift = 0;
        } else {
            pellet.y = nextY;
        }
    }
    // Each pellet invites one fish. Keep its assignment until eaten or the
    // owner leaves, so nearby fish don't all target the very same pixel.
    for (auto &pellet : food) {
        if (!pellet.active || pellet.inAir) continue;
        foodAvailable = true;
        if (pellet.owner >= 0 && pellet.owner < activeFishCount &&
            fish[pellet.owner].activity == FishActivity::Swim &&
            time >= fish[pellet.owner].fedUntil &&
            time >= fish[pellet.owner].fullUntil && !targets[pellet.owner]) {
            targets[pellet.owner] = &pellet;
        } else {
            pellet.owner = -1;
        }
    }
    // v24.0 Two-Pass Smart Spatial Pellet Assignment:
    // Pass 0 gives swimming fish first dibs on well-spaced pellets (>=30px from any already-claimed pellet)
    // so fish naturally fan out across a sprinkled scatter instead of clumping noses; Pass 1 assigns remaining pellets!
    for (int pass = 0; pass < 2; ++pass) {
        for (auto &pellet : food) {
            if (!pellet.active || pellet.inAir || pellet.owner >= 0) continue;
            if (pass == 0) {
                bool crowded = false;
                for (int j = 0; j < activeFishCount; ++j) {
                    if (!targets[j]) continue;
                    const float cdx = pellet.x - targets[j]->x;
                    const float cdy = pellet.y - targets[j]->y;
                    if (cdx * cdx + cdy * cdy < 30.0f * 30.0f) { crowded = true; break; }
                }
                if (crowded) continue;
            }
            float best = 90000;
            for (int i = 0; i < activeFishCount; ++i) {
                const auto &f = fish[i];
                if (targets[i] || f.activity != FishActivity::Swim ||
                    time < f.fedUntil || time < f.fullUntil) continue;
                const float dx = pellet.x - f.x, dy = pellet.y - f.y;
                const float d2 = dx * dx + dy * dy;
                const auto &profile = species[f.species];
                const bool isYoungOrSlim = (speciesGrowth[f.species] < 20u) || (speciesPlumpF[f.species] <= 34.0f);
                const bool closeSpotFeed = (d2 < 32.0f * 32.0f && isYoungOrSlim);
                if (!closeSpotFeed && d2 > 30 * 30 &&
                    time - pellet.readyAt < profile.hesitation * (1 - .65f * f.hunger)) continue;
                const float politePenalty = f.hunger < 0.22f ? 9000.0f : 0.0f;
                // Targeted spot-feeding ("偏心开小灶") + natural bully/slim foraging contrast!
                const float spotFeedBonus = (d2 < 46.0f * 46.0f)
                    ? (isYoungOrSlim ? -4600.0f : -1400.0f) : 0.0f;
                const float conditionDrive = (speciesPlumpF[f.species] <= 32.0f) ? -1800.0f
                    : (speciesPlumpF[f.species] >= 68.0f && profile.hesitation <= 0.25f && f.hunger >= 0.35f) ? -900.0f
                    : 0.0f;
                // v17.0 3-star proud parents gently yield nearby pellets to babies/fry,
                // and grown Adult/Elder fish politely yield to nearby Juvenile or Slim tankmates!
                float sharePenalty = 0.0f;
                if (affectionStars(f.species) >= 3 && f.hunger < 0.72f) {
                    bool babyNearPellet = false;
                    for (const auto &h : fry) {
                        if (!h.active || h.graduating) continue;
                        const float hdx = pellet.x - h.x, hdy = pellet.y - h.y;
                        if (hdx * hdx + hdy * hdy <= 64.0f * 64.0f) { babyNearPellet = true; break; }
                    }
                    if (!babyNearPellet) {
                        for (const auto &b : babies) {
                            if (!b.active || b.parentIdx != uint8_t(i)) continue;
                            const float bdx = pellet.x - b.x, bdy = pellet.y - b.y;
                            if (bdx * bdx + bdy * bdy <= 54.0f * 54.0f) { babyNearPellet = true; break; }
                        }
                    }
                    if (babyNearPellet) {
                        sharePenalty = 16000.0f;
                        if (fish[i].mood == FishMood::None) setFishMood(fish[i], FishMood::Heart, 1.4f);
                    }
                }
                if (sharePenalty == 0.0f && speciesGrowth[f.species] >= 50u && f.hunger < 0.65f) {
                    for (int j = 0; j < activeFishCount; ++j) {
                        if (j == i || targets[j]) continue;
                        const auto &small = fish[j];
                        if (small.activity != FishActivity::Swim || time < small.fedUntil || time < small.fullUntil) continue;
                        if (speciesGrowth[small.species] >= 20u && speciesPlumpF[small.species] > 32.0f) continue;
                        if (small.hunger + 0.12f < f.hunger) continue;
                        const float sdx = pellet.x - small.x, sdy = pellet.y - small.y;
                        if (sdx * sdx + sdy * sdy <= 58.0f * 58.0f) {
                            sharePenalty = 10500.0f;
                            if (fish[i].mood == FishMood::None && (random() % 4u) == 0u) {
                                setFishMood(fish[i], FishMood::Heart, 1.2f);
                            }
                            break;
                        }
                    }
                }
                // v43.1 Bottom-forager personality: Sakura Axolotl (#15) & Goldfish (#0) politely vacuum settled bottom crumbs!
                const float bottomBonus = (pellet.settledAt >= 0.0f)
                    ? (f.species == 15 ? -6500.0f : (f.species == 0 ? -3600.0f : 0.0f)) : 0.0f;
                const float distance = d2 - f.hunger * 2200 + politePenalty + sharePenalty + bottomBonus + spotFeedBonus + conditionDrive;
                if (distance < best) { best = distance; pellet.owner = i; }
            }
            if (pellet.owner >= 0) targets[pellet.owner] = &pellet;
        }
    }
    }();

    float avoidX[N]{}, avoidY[N]{};
    for (int i = 0; i < activeFishCount; ++i) {
        if (fish[i].activity != FishActivity::Swim) continue;
        for (int j = i + 1; j < activeFishCount; ++j) {
            if (fish[j].activity != FishActivity::Swim) continue;
            const float dx = fish[i].x - fish[j].x;
            const float dy = fish[i].y - fish[j].y;
            if (fabsf(dx) >= 39 || fabsf(dy) >= 25) continue;
            const float distance = dx * dx / (39 * 39) + dy * dy / (25 * 25);
            if (distance >= 1) continue;
            const float dz = fish[i].z - fish[j].z;
            const float zClose = 1.0f - 0.42f * clampf(fabsf(dz) * 1.6f, 0.0f, 1.0f);
            const float push = (1 - distance) * 28 * zClose;
            // The closer two swimmers are in 3D, the more they yield vertically & gently separate in Z depth!
            const float side = dy == 0 ? (dx < 0 ? -1 : 1) : copysignf(1, dy);
            avoidY[i] += side * push;
            avoidY[j] -= side * push;
            avoidX[i] += dx * push / 39;
            avoidX[j] -= dx * push / 39;
            if (distance < 0.48f && fabsf(dz) < 0.22f &&
                fish[i].quirk == FishQuirk::None && fish[j].quirk == FishQuirk::None &&
                time >= fish[i].glassPeekUntil && time >= fish[j].glassPeekUntil) {
                const float zDir = (fabsf(dz) > 0.01f) ? copysignf(1.0f, dz) : ((i & 1) ? 1.0f : -1.0f);
                const float zNudge = (0.48f - distance) * 0.42f * dt;
                fish[i].zTarget = clampf(fish[i].zTarget + zDir * zNudge, 0.14f, 0.90f);
                fish[j].zTarget = clampf(fish[j].zTarget - zDir * zNudge, 0.14f, 0.90f);
            }
        }
    }

    // Reserve individual spots as the fish start swimming toward cover.
    // At night the two cave spots plus three grass spots leave three fish out.
    bool grassOccupied[GrassCount][MaxGrassSlots]{};
    for (int i = 0; i < activeFishCount; ++i) {
        if (fish[i].grassPatch >= 0) grassOccupied[fish[i].grassPatch][fish[i].grassSlot] = true;
    }
    int reserved = 0;
    for (int i = 0; i < activeFishCount; ++i) reserved += inCave(fish[i].activity);
    int feedAnticipateCount = 0;
    const bool fullMoonNow = quiet && ((currentHoliday() == HolidayKind::MidAutumn) || isFullMoonPhase(currentLunarPhase()));
    const bool lowBatDrowsy = isLowBatteryDrowsy();
    const bool anyGlobalSpecial = breathingActive() || laserActive() ||
                                  time < snowglobeUntil || time < deskKnockUntil ||
                                  (wonder.type == WonderType::Whale && wonder.x > -135.0f && wonder.x < W + 135.0f) ||
                                  (wonder.type == WonderType::RainRainbow && wonder.stage == 0) ||
                                  lantern.active || time < clamOpenUntil || hydratePrompt ||
                                  (begAttentionIdx >= 0 && time < begAttentionUntil) || glassMistActive();
    uint32_t plumpDecayedMask = 0u;
    for (int i = 0; i < activeFishCount; ++i) {
        auto &f = fish[i];
        // Smooth edge slide-in animation (visibly glides from off-screen while keeping logical x in [18, 302]!).
        if (fabsf(f.edgeOffset) > 0.1f) {
            const float stepOff = 30.0f * dt;
            if (fabsf(f.edgeOffset) <= stepOff) f.edgeOffset = 0.0f;
            else f.edgeOffset -= copysignf(stepOff, f.edgeOffset);
        }
        // Mega-balloon charge finishes -> comical shockwave BOOM blast!
        if (f.puffBlastAt > 0.0f && time >= f.puffBlastAt) {
            triggerPufferBlast(i);
        }
        if (f.puffHold > 0) {
            f.puffHold = std::max(0.0f, f.puffHold - dt);
            const float puffTarget = f.puffLevel >= 2 ? 1.50f : 1.0f;
            f.puff += (puffTarget - f.puff) * std::min(1.0f, dt * 9.5f);
        } else if (f.puff > 0) {
            f.puff = std::max(0.0f, f.puff - dt * (f.puffLevel >= 2 ? 1.25f : .72f));
            if (f.puff <= 0.01f) f.puffLevel = 0;
        }
        if (f.mood != FishMood::None && time >= f.moodUntil) f.mood = FishMood::None;
        if (f.quirk != FishQuirk::None && time >= f.quirkUntil) {
            // When Dory-pause finishes, Blue Tang abruptly snaps into a playful U-turn!
            if (f.quirk == FishQuirk::DoryPause) {
                f.vx = (f.vx >= 0 ? -48.0f : 48.0f);
                f.vy = -8.0f;
            } else if (f.quirk == FishQuirk::LoopRoll || f.quirk == FishQuirk::HorizontalTwirl ||
                       f.quirk == FishQuirk::FigureEight || f.quirk == FishQuirk::DolphinArc ||
                       f.quirk == FishQuirk::SpyHop || f.quirk == FishQuirk::SpiralClimb ||
                       f.quirk == FishQuirk::SideWaveDance || f.quirk == FishQuirk::TailSplash ||
                       f.quirk == FishQuirk::AnemoneSnuggle) {
                const bool wasSpyOrSpiral = (f.quirk == FishQuirk::SpyHop || f.quirk == FishQuirk::SpiralClimb ||
                                             f.quirk == FishQuirk::TailSplash || f.quirk == FishQuirk::AnemoneSnuggle);
                const bool wasSideDance = (f.quirk == FishQuirk::SideWaveDance);
                f.rollAngle = 0.0f;
                const float exitDir = f.trickStartDir >= 0.0f ? 1.0f : -1.0f;
                f.facing = exitDir;
                f.vx = exitDir * 24.0f;
                f.vy = 0.0f;
                f.quirkTimer = std::max(f.quirkTimer, 2.5f);
                if (wasSpyOrSpiral) f.zTarget = clampf(f.trickAnchorZ, 0.24f, 0.80f);
                else if (wasSideDance) f.zTarget = 0.56f;
            } else if (f.quirk == FishQuirk::TailChase) {
                f.rollAngle = 0.0f;
                f.vx = (f.facing >= 0.0f ? 12.0f : -12.0f);
                f.vy = 0.0f;
                setFishMood(f, (random() & 1) ? FishMood::Dizzy : FishMood::Question, 1.35f);
            } else if (f.quirk == FishQuirk::BellyFloat) {
                f.rollAngle = 0.0f;
                f.vx = (f.facing >= 0.0f ? 18.0f : -18.0f);
                f.vy = 0.0f;
            } else if (f.quirk == FishQuirk::Squabble) {
                // Both fish huff and whip-tail apart at the end of a territorial face-off!
                const float away = (f.buddyIndex >= 0 && f.buddyIndex < activeFishCount && f.x < fish[f.buddyIndex].x) ? -1.0f : 1.0f;
                f.vx = away * 36.0f;
                f.turnWhip = away * 0.9f;
            } else if (f.quirk == FishQuirk::GoldfishSpin || f.quirk == FishQuirk::GuppyWaltz ||
                       f.quirk == FishQuirk::AngelGlide || f.quirk == FishQuirk::SeahorseTwirl ||
                       f.quirk == FishQuirk::KoiZen || f.quirk == FishQuirk::AngelHeart ||
                       f.quirk == FishQuirk::BoxfishHover || f.quirk == FishQuirk::BelugaRingBow ||
                       f.quirk == FishQuirk::OctoJetPeek) {
                f.rollAngle = 0.0f;
                const float exitDir = f.trickStartDir >= 0.0f ? 1.0f : -1.0f;
                f.facing = exitDir;
                if (fabsf(f.vx) < 10.0f) f.vx = exitDir * 16.0f;
                f.vy *= 0.4f;
            }
            f.tailLookBackAt = 0.0f;
            f.quirkMidFired = false;
            f.quirk = FishQuirk::None;
        }
        auto prefersVisibleNightNap = [](uint8_t sp) {
            // Signature nighttime sleepers stay visibly tucked in their unique spots (seagrass stem, sand bed,
            // anemone, mushroom curl, glowing drift) instead of vanishing invisibly inside the cave/grass!
            return sp == 3 || sp == 10 || sp == 12 || sp == 13 || sp == 14 || sp == 16 || sp == 17 || sp == 21;
        };
        int grassCountNow = 0;
        for (int g = 0; g < activeFishCount; ++g) grassCountNow += (fish[g].grassPatch >= 0);
        const bool wantDayPeek = !quiet && f.activity == FishActivity::Swim && time >= f.nextRest &&
                                 !foodAvailable && grassCountNow == 0 && species[f.species].startle >= 0.72f &&
                                 (random() % 3 == 0);
        if (((quiet && !prefersVisibleNightNap(f.species)) || wantDayPeek) && f.activity == FishActivity::Swim &&
            time >= f.nextRest && !foodAvailable) {
            int bestPatch = -1, bestSlot = 0;
            const float cdx = f.x - float(caveX), cdy = f.y - float(caveY);
            const float caveDistance = sqrtf(cdx * cdx + cdy * cdy);
            float closest = (!wantDayPeek && !caveDragged && !caveSettling && reserved < CaveCapacity)
                          ? caveDistance : 1000;
            for (int patch = 0; patch < GrassCount; ++patch) {
                if (draggedGrass == patch || grassSettling[patch]) continue;
                const float gdx = f.x - float(grassX[patch]), gdy = f.y - grassY[patch];
                const float distance = sqrtf(gdx * gdx + gdy * gdy)
                    + fabsf(species[f.species].preferredDepth - grassY[patch]) * .30f;
                for (int slot = 0; slot < Grass[patch].nightSlots; ++slot) {
                    if (grassOccupied[patch][slot] || distance >= closest) continue;
                    closest = distance;
                    bestPatch = patch;
                    bestSlot = slot;
                }
            }
            if (bestPatch >= 0) {
                f.activity = FishActivity::EnterGrass;
                f.grassPatch = bestPatch;
                f.grassSlot = bestSlot;
                f.hiding = false;
                grassOccupied[bestPatch][bestSlot] = true;
            }
        }
        if (f.grassPatch >= 0) {
            const auto &patch = Grass[f.grassPatch];
            const int patchX = grassX[f.grassPatch];
            const float patchY = grassY[f.grassPatch];
            const float exitX = patchX + patch.exitDirection * 40;
            switch (f.activity) {
                case FishActivity::EnterGrass: {
                    f.phase += 9 * dt;
                    const int bedX = patchX - f.grassSlot * 10;
                    const int bedY = int(patchY + f.grassSlot * 7);
                    if (swimTo(f, bedX, bedY, f.hiding ? 83 : 42, dt)) {
                        f.activity = FishActivity::HiddenGrass;
                        // Startled or playful daytime fish tuck in briefly, then peek out adorably!
                        f.wakeTime = f.hiding ? time + 3.2f + (random() % 24) * .10f
                                   : quiet ? time + 54.0f + float(random() % 23)
                                           : time + 1.8f + (random() % 14) * .12f;
                    }
                    break;
                }
                case FishActivity::HiddenGrass:
                    if (time >= f.wakeTime && disturbance < .08f) {
                        f.activity = FishActivity::PeekGrass;
                        // Randomly choose classic front-facing eyes peering straight out through leaves OR side-profile peek!
                        f.peekFront = ((random() >> 8) & 1) != 0;
                        f.wakeTime = time + 2.8f + (random() % 18) * .15f;
                    }
                    break;
                case FishActivity::PeekGrass: {
                    const float peekX = f.peekFront ? float(patchX + (f.grassSlot ? 6 : -5))
                                                    : float(patchX + patch.exitDirection * 14);
                    if (swimTo(f, peekX, patchY, 42, dt) && time >= f.wakeTime) {
                        f.activity = FishActivity::LeaveGrass;
                    }
                    break;
                }
                case FishActivity::LeaveGrass:
                    f.phase += 4 * dt;
                    if (swimTo(f, exitX, patchY - 9, 35, dt)) {
                        f.activity = FishActivity::Swim;
                        f.hiding = false;
                        f.grassPatch = -1;
                        f.nextRest = std::max(f.nextRest, time + (quiet ? 6u + random() % 7 : 6u));
                    }
                    break;
                default: break;
            }
            continue;
        }
        if (f.activity == FishActivity::Swim && !caveDragged && !caveSettling &&
            reserved < CaveCapacity && time >= f.nextRest && !foodAvailable &&
            !(quiet && prefersVisibleNightNap(f.species))) {
            f.activity = FishActivity::EnterCave;
            f.hiding = false;
            ++reserved;
        }
        if (f.activity == FishActivity::Hidden && time >= f.wakeTime) {
            f.activity = FishActivity::LeaveCave;
        }
        if (f.activity != FishActivity::Swim) {
            if (f.activity != FishActivity::Hidden) {
                const bool entering = f.activity == FishActivity::EnterCave;
                const float dx = (entering ? caveX : caveExitX) - f.x;
                const float dy = (entering ? caveY : caveExitY - (i % 3) * 7) - f.y;
                const float length = sqrtf(dx * dx + dy * dy);
                const float distance = (f.hiding ? 67 : 42) * dt;
                f.phase += 6 * dt;
                if (length <= distance) {
                    f.x += dx;
                    f.y += dy;
                    if (entering) {
                        f.activity = FishActivity::Hidden;
                        f.wakeTime = time + (f.hiding ? 3 : quiet ? 53 : 10) + random() % (quiet && !f.hiding ? 23 : 5);
                    } else {
                        f.activity = FishActivity::Swim;
                        f.nextRest = time + (quiet ? 12 + random() % 12 : 24 + random() % 24);
                        --reserved;
                    }
                } else {
                    f.vx = dx * distance / (length * dt);
                    f.vy = dy * distance / (length * dt);
                    f.x += f.vx * dt;
                    f.y += f.vy * dt;
                    const float caveDir = f.vx >= 0.0f ? 1.0f : -1.0f;
                    f.facing += (caveDir - f.facing) * std::min(1.0f, dt * 8.0f);
                    const float caveGoalYaw = entering
                        ? (caveDir >= 0.0f ? -0.45f : -2.69f)
                        : (caveDir >= 0.0f ?  0.35f :  2.79f);
                    float dCaveYaw = caveGoalYaw - f.yaw3D;
                    while (dCaveYaw > 3.1415926f) dCaveYaw -= 6.2831853f;
                    while (dCaveYaw < -3.1415926f) dCaveYaw += 6.2831853f;
                    f.yaw3D += dCaveYaw * std::min(1.0f, dt * 7.5f);
                    while (f.yaw3D > 3.1415926f) f.yaw3D -= 6.2831853f;
                    while (f.yaw3D < -3.1415926f) f.yaw3D += 6.2831853f;
                }
            }
            continue;
        }
        const auto &profile = species[f.species];
        if (f.chompPulse > 0.0f) f.chompPulse = std::max(0.0f, f.chompPulse - dt);
        if (f.cStartTimer > 0.0f) {
            const float prevC = f.cStartTimer;
            f.cStartTimer = std::max(0.0f, f.cStartTimer - dt);
            if (prevC > 0.07f && f.cStartTimer <= 0.07f) {
                // Midpoint C-Start snap: energetic caudal whip + twin wake bubbles!
                f.turnWhip = f.cStartDir * 0.85f;
                f.swimEffort = std::max(f.swimEffort, 0.84f);
                spawnTrailDot(f.x - f.cStartDir * 12.0f, f.y - 1.0f, -f.cStartDir * 10.0f, -9.0f, 2);
                spawnTrailDot(f.x - f.cStartDir * 15.0f, f.y + 2.0f, -f.cStartDir * 7.0f, -12.0f, 1);
            }
        }
        f.gaitPhase += dt * (1.0f - 0.30f * quietBlend);
        f.breathePhase += dt * (2.15f - 0.45f * quietBlend);
        if (fabsf(f.turnWhip) > 0.005f) {
            const float decay = dt * 3.0f;
            if (fabsf(f.turnWhip) <= decay) f.turnWhip = 0.0f;
            else f.turnWhip -= copysignf(decay, f.turnWhip);
        }
        // Playful fast-snackable metabolism tuned per species (~28-43 min full -> visibly hungry).
        f.hunger = clampf(f.hunger + dt * 0.00034f * profile.digestRate, 0, 1);
        // Reversible short-term belly plumpness: trims slowly when hungry, settles gently if over-stuffed; permanent growth never shrinks!
        if (f.species < TotalSpeciesCount && (plumpDecayedMask & (1u << f.species)) == 0u) {
            plumpDecayedMask |= (1u << f.species);
            const float prevPlump = speciesPlumpF[f.species];
            float nextPlump = prevPlump;
            if (f.hunger >= 0.78f) {
                nextPlump = std::max(4.0f, prevPlump - dt * 0.045f * profile.digestRate);
            } else if (f.hunger >= 0.45f) {
                nextPlump = std::max(14.0f, prevPlump - dt * 0.022f * profile.digestRate);
            } else if (prevPlump > 76.0f) {
                nextPlump = std::max(76.0f, prevPlump - dt * 0.008f * profile.digestRate);
            }
            if (int(nextPlump) != int(prevPlump)) growthDirty = true;
            speciesPlumpF[f.species] = nextPlump;
        }
        // Gentle crown-protection grace: prolonged extreme hunger (>=0.94) for 10 min -> -2 affection (floor 20 = 1 star).
        if (f.hunger >= 0.94f && !foodAvailable) {
            f.starveTimer += dt;
            if (f.starveTimer >= 600.0f) {
                f.starveTimer = 0.0f;
                const uint8_t prevStars = affectionStars(f.species);
                decayAffection(f.species, 2, 20);
                if (prevStars >= 3 && affectionStars(f.species) < 3) {
                    setFishMood(f, FishMood::Question, 2.8f);
                    spawnTrailDot(f.x, f.y - 10.0f, 0.0f, -12.0f, 2);
                }
            }
        } else if (f.hunger < 0.80f) {
            f.starveTimer = std::max(0.0f, f.starveTimer - dt * 2.0f);
        }
        const uint8_t stars = affectionStars(f.species);
        // Gentle 3D depth buoyancy shift on forward/backward tilt (forward tilt draws fish slightly nearer front glass!)
        if (f.activity == FishActivity::Swim && fabsf(tiltY) > 0.14f && f.quirk == FishQuirk::None) {
            f.zTarget = clampf(f.zTarget - tiltY * 0.10f * dt, 0.16f, 0.90f);
        }
        float targetY = profile.preferredDepth + 13 * fastSin(time * .16f + i) + tiltY * 42;
        if (speciesPlumpF[f.species] <= 32.0f && f.hunger >= 0.58f && !quiet) {
            // Slim hungry fish eagerly cruise a bit higher near the surface awaiting snacks!
            targetY = std::max(48.0f, targetY - 10.0f);
        }
        Food *target = targets[i];
        // v24.0 Staggered Morning Wake-Up Yawn & Stretch Ritual (zero text, pure pet charm!)
        if (f.morningYawnAt > 0.0f && time >= f.morningYawnAt) {
            f.morningYawnAt = 0.0f;
            if (!quiet && f.quirk == FishQuirk::None && !target && disturbance <= 0.05f) {
                f.quirk = FishQuirk::YawnStretch;
                f.quirkUntil = time + 1.45f;
                f.quirkMidFired = false;
                spawnTrailDot(f.x + (f.facing >= 0.0f ? 9.0f : -9.0f), f.y - 5.0f, 0.0f, -15.0f, 2);
            }
        }
        const float bodySpeedScale = (speciesGrowth[f.species] < 20u) ? 1.08f
                                   : (speciesPlumpF[f.species] >= 68.0f) ? 0.93f : 1.0f;
        float cruise = (14 + i) * profile.speed * bodySpeedScale * (1 - .36f * quietBlend)
                     * (1 - .38f * f.puff);
        if (time < f.fullUntil) cruise *= 0.68f; // Happy stuffed food-coma leisurely glide!
        if (time < f.chewUntil && !target) cruise *= 0.66f; // Briefly slow to savor each yummy bite!
        if (lowBatDrowsy) {
            // v43.2 Gentle low-battery escort (<=12% pure battery): slow serene cruise + occasional sleepy yawn!
            cruise *= 0.80f;
            if (!quiet && f.quirk == FishQuirk::None && !target && disturbance <= 0.05f && (random() % 520) == 0) {
                f.quirk = FishQuirk::YawnStretch;
                f.quirkUntil = time + 1.45f;
                f.quirkMidFired = false;
                spawnTrailDot(f.x + (f.facing >= 0.0f ? 9.0f : -9.0f), f.y - 5.0f, 0.0f, -14.0f, 1);
            }
        }
        if (snowActive() && (f.species == 20 || f.species == 21)) cruise *= 1.12f; // Winter lovers thrive in snow/frost!
        // 5 Species-Authentic Biological Gaits (Burst-and-Coast, Jet-Pulse, Flipper-Stroke, Hover-Brake, S-Wave)!
        float bioCruise = cruise;
        float gaitEffortBoost = 0.0f;
        float gaitPitchBias = 0.0f;
        const bool burstCoastSpecies = (f.species == 0 || f.species == 1 || f.species == 3 ||
                                        f.species == 5 || f.species == 7 || f.species == 12);
        const bool hoverSpecies = (f.species == 6 || f.species == 10 || f.species == 13 || f.species == 18);
        const bool regalGlideSpecies = (f.species == 2 || f.species == 4 || f.species == 8 || f.species == 9);
        if (f.species == 17) {
            // Sea Turtle: phase-locked to biomechanical figure-8 power downstroke & serene glide!
            const TurtleFlightKinematics tk = computeTurtleFlightKinematics(
                f.phase, f.quirk == FishQuirk::TurtleTuck, f.napPose);
            const float stroke = tk.powerSurge;
            bioCruise = cruise * (0.52f + 0.94f * stroke);
            gaitEffortBoost = 0.34f * stroke;
            gaitPitchBias = -0.062f * stroke + tk.bodyLift * 0.025f;
        } else if (f.species == 14) {
            // Starlight Jellyfish: phase-locked hydrodynamic contraction jet -> buoyant glide -> wide blossom float!
            const JellyPulseKinematics jk = computeJellyPulseKinematics(
                f.phase, (time < f.reactionUntil ? 1.0f : 0.0f), f.napPose);
            bioCruise = cruise * (0.28f + 1.48f * jk.powerSurge);
            targetY += (-34.0f * jk.verticalLift);
            gaitEffortBoost = 0.48f * jk.powerSurge;
        } else if (f.species == 16) {
            // Coral Baby Octopus: phase-locked mantle-siphon jet surge -> weightless 8-arm curled hover!
            const OctoSwimKinematics ok = computeOctoSwimKinematics(
                f.phase, (time < f.reactionUntil ? 1.0f : 0.0f), f.napPose);
            bioCruise = cruise * (0.34f + 1.38f * ok.powerSurge);
            targetY += (-20.0f * ok.verticalLift);
            gaitEffortBoost = 0.44f * ok.powerSurge;
        } else if (f.species == 20) {
            // Smiling Baby Beluga: phase-locked serene cetacean downstroke -> poised lift -> long calm glide!
            const BelugaSwimKinematics bk = computeBelugaSwimKinematics(
                f.phase, (time < f.reactionUntil ? 1.0f : 0.0f), f.napPose);
            bioCruise = cruise * (0.68f + 0.44f * bk.powerSurge);
            targetY += (-5.5f * bk.verticalLift);
            gaitEffortBoost = 0.16f * bk.powerSurge;
            gaitPitchBias = bk.pitchBias;
        } else if (f.species == 21) {
            // Ice Leafy Seadragon: serene kelp-drift hover-glide!
            const float driftWave = 0.5f + 0.5f * fastSin(f.phase * 0.48f);
            bioCruise = cruise * (0.74f + 0.38f * driftWave);
            targetY += fastSin(f.phase * 0.52f) * 9.0f;
            gaitEffortBoost = 0.14f * driftWave;
        } else if (burstCoastSpecies && !target && !stirring && f.quirk == FishQuirk::None) {
            // Burst-and-Coast: rapid 2-3 tail kicks -> relaxed gliding coast!
            const float gRaw = f.gaitPhase * 0.56f;
            const float gCyc = gRaw - float(int(gRaw));
            if (gCyc < 0.36f) {
                const float kick = fastSin(gCyc * (3.1415926f / 0.36f));
                bioCruise = cruise * (0.72f + 0.58f * kick);
                gaitEffortBoost = 0.38f * kick;
            } else {
                bioCruise = cruise * 0.66f;
                gaitEffortBoost = -0.10f;
            }
        } else if (hoverSpecies && !target && !stirring && f.quirk == FishQuirk::None) {
            // Hover & Micro-Brake: calm helicopter pauses & tiny backing adjustments (Boxfish/Seahorse)!
            const float hRaw = f.gaitPhase * 0.34f;
            const float hCyc = hRaw - float(int(hRaw));
            if (hCyc > 0.72f) {
                bioCruise = cruise * ((f.species == 18 || f.species == 10) && hCyc > 0.86f ? -0.18f : 0.24f);
                gaitEffortBoost = -0.14f;
            }
            if (f.species == 10) {
                // v37.0 3D Seahorse gentle upright vertical bobbing cruise cadence!
                targetY += fastSin(f.gaitPhase * 1.45f + float(i)) * 5.0f;
            }
        } else if (regalGlideSpecies && !target && !stirring && f.quirk == FishQuirk::None) {
            // Regal Pectoral Glide (Betta / Pearl Gourami / Angelfish / Discus): poised silk-fin drifts & serene mid-water pauses!
            const float rRaw = f.gaitPhase * 0.28f;
            const float rCyc = rRaw - float(int(rRaw));
            if (rCyc < 0.48f) {
                const float stroke = fastSin(rCyc * (3.1415926f / 0.48f));
                bioCruise = cruise * (0.48f + 0.60f * stroke);
                gaitEffortBoost = 0.16f * stroke;
            } else {
                bioCruise = cruise * 0.38f;
                gaitEffortBoost = -0.12f;
            }
            targetY += fastSin(f.gaitPhase * 0.42f + float(i)) * 5.0f;
        } else if (f.species == 11 && !target && !stirring && f.quirk == FishQuirk::None) {
            // Lionfish Stealth Hover: slow hypnotic stalk-and-poise ambush cadence!
            const float lRaw = f.gaitPhase * 0.22f;
            const float lCyc = lRaw - float(int(lRaw));
            if (lCyc < 0.38f) {
                const float stalk = fastSin(lCyc * (3.1415926f / 0.38f));
                bioCruise = cruise * (0.26f + 0.66f * stalk);
                gaitEffortBoost = 0.10f * stalk;
            } else {
                bioCruise = cruise * 0.22f;
                gaitEffortBoost = -0.18f;
            }
        } else if (f.species == 15 && !target && !stirring && f.quirk == FishQuirk::None && f.y >= 174.0f) {
            // #15 Sakura Axolotl near-seabed 4-leg slow sand-stroll with tiny golden sand puffs!
            bioCruise = cruise * 0.56f;
            targetY = clampf(183.0f + fastSin(f.gaitPhase * 0.55f) * 3.0f, 175.0f, 189.0f);
            gaitEffortBoost = -0.08f;
            if ((random() % 75) == 0 && fabsf(f.vx) > 6.0f) {
                spawnSandPuff(f.x - (f.vx >= 0 ? 5.0f : -5.0f), std::min(224.0f, f.y + 10.0f), 2.2f);
            }
        } else if (f.species == 19 && !target && !stirring && f.quirk == FishQuirk::None) {
            // Tancho Koi: graceful sweeping pond S-curve ribbon glide!
            const float koiWave = 0.5f + 0.5f * fastSin(f.gaitPhase * 1.15f);
            bioCruise = cruise * (0.72f + 0.44f * koiWave);
            targetY += fastSin(f.gaitPhase * 0.72f + float(i) * 1.3f) * 10.5f;
            gaitEffortBoost = 0.20f * koiWave;
        }
        float desired = f.vx > 0 ? bioCruise : -bioCruise;
        float eatPitchBias = 0.0f;
        bool openMouthAim = false;
        bool anticipatingNow = false;
        if (disturbance > .05f) {
            const float calmScale = stars >= 2 ? 0.58f : 1.0f;
            desired += (f.x < W / 2 ? -1 : 1) * disturbance * (47 + 70 * profile.startle) * calmScale;
            targetY += (i % 2 ? -1 : 1) * disturbance * 60 * calmScale;
        } else if (time < rallyUntil && profile.schooling >= .45f) {
            desired = clampf((rallyX - f.x) * 1.1f, -35, 35);
            targetY = rallyY;
        } else if (target) [&]() __attribute__((noinline)) {
            // Stage 1 Eating: aim the fish's REAL calibrated mouth straight at the pellet!
            const auto &spr = fish_sprites::sprites[f.species];
            const float visW = float(spr.width) * float(spr.displayHeight) / float(spr.height);
            const float faceDir = f.facing >= 0.0f ? 1.0f : -1.0f;
            const float mouthOffX = (profile.mouthU - 0.5f) * visW * faceDir;
            const float mouthOffY = (profile.mouthV - 0.5f) * float(spr.displayHeight);
            const float dx = target->x - f.x, dy = target->y - f.y;
            float mdx = target->x - (f.x + mouthOffX);
            float mdy = target->y - (f.y + mouthOffY);
            float mdist2 = mdx * mdx + mdy * mdy;
            const float mdist = (mdist2 < 38.0f * 38.0f) ? sqrtf(mdist2) : 99.0f;
            // Goldfish is the most enthusiastic foodie in the tank!
            const float foodCap = f.species == 0 ? 50.0f : 42.0f;
            desired = clampf(dx * (f.species == 0 ? 3.5f : 3.0f), -foodCap, foodCap);
            targetY = target->y - mouthOffY * 0.65f;
            // v43.1 Seahorse (#10) & Ice Leafy Seadragon (#21) signature snout suction micro-vortex slurp!
            if ((f.species == 10 || f.species == 21) && mdist < 38.0f && mdist > 2.0f && fabsf(f.facing) > 0.30f) {
                const float invMd = 1.0f / mdist;
                const float pullRate = 18.0f + (1.0f - mdist * (1.0f / 38.0f)) * 56.0f;
                target->x = clampf(target->x - mdx * invMd * pullRate * dt, 16.0f, float(W - 16));
                target->y = clampf(target->y - mdy * invMd * pullRate * dt, 26.0f, 226.0f);
                mdx = target->x - (f.x + mouthOffX);
                mdy = target->y - (f.y + mouthOffY);
                mdist2 = mdx * mdx + mdy * mdy;
                if (mdist < 26.0f) desired *= 0.45f; // Poised mid-water hover while slurping!
                if ((random() % 7) == 0) {
                    spawnTrailDot(target->x, target->y, -mdx * invMd * 22.0f, -mdy * invMd * 22.0f, 1);
                }
            }
            // Anticipatory mouth-opening & eager nose tilt as mouth closes within 36px of pellet!
            if (mdist < 36.0f && fabsf(f.facing) > 0.35f) {
                openMouthAim = true;
                const float goalOpen = clampf((34.0f - mdist) / 22.0f, 0.0f, 1.0f);
                f.eatOpen += (goalOpen - f.eatOpen) * clampf(dt * 14.0f, 0.0f, 1.0f);
                eatPitchBias = clampf(mdy / std::max(14.0f, fabsf(mdx)) * 0.24f, -0.24f, 0.24f);
            }
            // Bite when calibrated mouth reaches pellet (or forgiving center fallback).
            // Outlined as noinline so 140-line eating/rivalry/fairy code stays out of hot swim I-Cache!
            if (mdist2 < 115.0f || dx * dx + dy * dy < 169.0f) [&]() __attribute__((noinline)) {
                const bool isStar = target->starlight;
                const bool isFairy = target->fairy;
                const float eatenX = target->x, eatenY = target->y;
                target->active = false;
                f.fedUntil = time + .78f;
                f.chewUntil = time + 1.05f;
                f.chompPulse = 0.28f;
                f.eatOpen = 0.0f;
                ++meals;
                // Feeding Rivalry Drama: nearby hungry rival whose pellet was just snatched reacts with cute 'o o' / '?' & tail-whip!
                // Exception: Tank Best Friends happily share meals with warm double hearts instead of startling each other!
                int bfA = -1, bfB = -1;
                const bool haveBesties = bestFriendsPair(bfA, bfB);
                for (int rj = 0; rj < activeFishCount; ++rj) {
                    if (rj == i || fish[rj].activity != FishActivity::Swim) continue;
                    auto &rival = fish[rj];
                    if (rival.hunger <= 0.28f || time < rival.fullUntil || time < rival.fedUntil) continue;
                    const float rdx = eatenX - rival.x, rdy = eatenY - rival.y;
                    if (rdx * rdx + rdy * rdy < 62.0f * 62.0f && rdx * rival.vx > -4.0f) {
                        const bool isBestie = haveBesties && ((i == bfA && rj == bfB) || (i == bfB && rj == bfA));
                        if (isBestie) {
                            setFishMood(rival, FishMood::Heart, 1.4f);
                            spawnHeart(rival.x, rival.y - 14.0f);
                        } else {
                            // v11.0 Feeding Frenzy Race: winner cheers with victory twirl & ♪ (+1 aff), runner-up brakes with '?'!
                            ++foodRaces;
                            f.reactionUntil = std::max(f.reactionUntil, time + 1.4f);
                            setFishMood(f, FishMood::Note, 1.5f);
                            addAffection(f.species, 1);
                            rival.scareUntil = std::max(rival.scareUntil, time + 0.48f);
                            setFishMood(rival, FishMood::Question, 1.6f);
                            const float rDir = rival.facing >= 0.0f ? 1.0f : -1.0f;
                            rival.turnWhip = -rDir * 0.85f;
                            rival.cStartTimer = 0.12f;
                            rival.cStartDir = -rDir;
                            rival.vx *= 0.22f;
                        }
                        break;
                    }
                }
                spawnHeart(f.x, f.y - 14.0f);
                // Stage 2 Chomp Impact: crisp golden crumb sparkles + bite micro-bubbles right at mouth!
                const float biteDir = f.facing >= 0.0f ? 1.0f : -1.0f;
                const float biteX = clampf(f.x + mouthOffX, 10.0f, float(W - 10));
                const float biteY = clampf(f.y + mouthOffY, 30.0f, float(H - 10));
                spawnTrailDot(biteX + biteDir * 2.0f, biteY - 1.0f, biteDir * 9.0f, -14.0f, 2);
                spawnTrailDot(biteX + biteDir * 4.0f, biteY - 4.0f, biteDir * 5.0f, -18.0f, 1);
                spawnTrailDot(biteX, biteY + 1.0f, -biteDir * 7.0f, -6.0f, 0);
                spawnTrailDot(biteX + biteDir * 3.0f, biteY + 2.0f, biteDir * 8.0f, -4.0f, 0);
                if (f.species == 0 && (random() % 3 == 0)) {
                    // Goldfish satisfied little bubble burp!
                    spawnTrailDot(biteX, biteY - 3.0f, biteDir * 5.0f, -17.0f, 3);
                    spawnTrailDot(biteX + biteDir * 4.0f, biteY - 8.0f, biteDir * 4.0f, -20.0f, 2);
                    setFishMood(f, FishMood::Note, 1.4f);
                } else if (f.species == 16) {
                    // v43.1 Coral Baby Octopus playful tentacle hug-bite + rosy heart & pastel petal burst!
                    f.giggleUntil = std::max(f.giggleUntil, time + 0.95f);
                    f.reactionUntil = std::max(f.reactionUntil, time + 1.15f);
                    spawnHeart(clampf(biteX + biteDir * 5.0f, 14.0f, float(W - 14)), std::max(34.0f, biteY - 12.0f));
                    for (int k = 0; k < 3; ++k) {
                        const float ang = float(k) * 2.0944f + f.phase;
                        spawnPetal(biteX, biteY, fastCos(ang) * 14.0f, fastSin(ang) * 10.0f - 8.0f, 1u);
                    }
                } else if (f.species == 10 || f.species == 21) {
                    // v43.1 Seahorse & Ice Leafy Seadragon crisp snout-slurp micro-vortex bubbles!
                    spawnTrailDot(biteX + biteDir * 3.0f, biteY - 2.0f, biteDir * 12.0f, -15.0f, 2);
                    spawnTrailDot(biteX - biteDir * 2.0f, biteY - 5.0f, -biteDir * 7.0f, -18.0f, 1);
                    setFishMood(f, FishMood::Note, 1.3f);
                }
                if (isFairy) {
                    // Rainbow Fairy Treat: instant joyful 360° LoopRoll + 3 rainbow hearts + petals + full energy!
                    spawnHeart(f.x - 10.0f, f.y - 18.0f);
                    spawnHeart(f.x + 10.0f, f.y - 22.0f);
                    spawnShockWave(biteX, biteY, 46.0f, 0.85f, 3);
                    for (int k = 0; k < 6; ++k) {
                        const float ang = float(k) * 1.0472f;
                        spawnPetal(biteX, biteY, fastCos(ang) * 18.0f, fastSin(ang) * 13.0f - 8.0f, uint8_t(k % 3));
                    }
                    f.hunger = 0.0f;
                    f.reactionUntil = std::max(f.reactionUntil, time + 2.8f);
                    addAffection(f.species, 15);
                    if (!isPuffer(f.species) && f.puffHold <= 0.0f) {
                        triggerFishTrick(FishQuirk::LoopRoll, i);
                    }
                    emitSoundAt(SoundEvent::BubbleComboMax, f.x);
                } else if (isStar) {
                    // Golden starlight pellets from drift bottles grant double affection & festive double hearts!
                    spawnHeart(f.x + 8.0f, f.y - 20.0f);
                    spawnPopBurst(biteX, biteY - 4.0f, 0);
                    f.reactionUntil = std::max(f.reactionUntil, time + 2.2f);
                }
                const float prevHunger = f.hunger;
                const bool wasNearlyFull = prevHunger <= 0.14f;
                const float fillAmt = profile.pelletFill * (isStar ? 1.55f : 1.0f);
                f.hunger = clampf(f.hunger - fillAmt, 0, 1);
                f.starveTimer = 0.0f;
                // Dual-track feeding growth (permanent lifetime growth + reversible belly plumpness!)
                const uint8_t growthAdd = isFairy ? 12u
                    : isStar ? (prevHunger < 0.22f ? 3u : 8u)
                    : (prevHunger >= 0.65f ? 5u : prevHunger >= 0.22f ? 4u : 1u);
                const float plumpAdd = isFairy ? 24.0f
                    : isStar ? 16.0f
                    : (speciesPlumpF[f.species] >= 85.0f ? 6.0f : 11.0f);
                addSpeciesGrowthAndPlump(f.species, growthAdd, plumpAdd, i);
                if (isPuffer(f.species) && prevHunger <= 0.42f && f.puffHold <= 0.0f) {
                    // v43.1 Puffers (#6/#12/#13) satisfied mini-puff + round happy burp bubble!
                    f.puff = std::max(f.puff, 0.44f);
                    setFishMood(f, FishMood::Note, 1.8f);
                    spawnTrailDot(biteX, biteY - 4.0f, biteDir * 4.5f, -19.0f, 3);
                    spawnTrailDot(biteX + biteDir * 3.0f, biteY - 9.0f, biteDir * 3.0f, -22.0f, 2);
                    emitSoundAt(SoundEvent::CuteBurp, f.x);
                }
                if (calDate.valid()) {
                    const uint32_t todayCode = calDate.code();
                    if (lastFedDateCode != todayCode) {
                        lastFedDateCode = todayCode;
                        lastFedDirty = true;
                    }
                }
                if (wasNearlyFull) {
                    // Happy stuffed burp & leisurely 25s food-coma nap (yields pellets to hungrier tankmates)!
                    f.fullUntil = time + 25.0f;
                    f.nextRest = std::min(f.nextRest, time + 3.0f);
                    setFishMood(f, FishMood::Note, 2.2f);
                    for (int bb = 0; bb < 3; ++bb) {
                        spawnTrailDot(biteX + biteDir * float(bb * 3), biteY - 2.0f - bb * 3.0f,
                                      biteDir * 3.0f, -18.0f - bb * 2.0f, 3 - (bb & 1));
                    }
                }
                // Tiered fair affection: hungry rescue (+8/+16 & extra heart), normal (+5/+12), full snack (+1/+6).
                if (prevHunger >= 0.65f) {
                    spawnHeart(f.x - 6.0f, f.y - 19.0f);
                    addAffection(f.species, isStar ? 16 : 8);
                } else if (prevHunger >= 0.22f) {
                    addAffection(f.species, isStar ? 12 : 5);
                } else {
                    addAffection(f.species, isStar ? 6 : 1);
                }
                // 3-star crowned besties occasionally gift a shimmering starlight play bubble after a meal!
                if (affectionStars(f.species) >= 3 && time >= crownGiftCooldown && (random() % 4) == 0) {
                    crownGiftCooldown = time + 45.0f;
                    spawnBigBubble(clampf(f.x, 22.0f, float(W - 22)), clampf(f.y - 8.0f, 44.0f, 186.0f), 7.4f, 0);
                    spawnPopBurst(f.x, f.y - 8.0f, 0);
                }
                // v43.3 Parent-Child Care Feeding Theater: 3-star parent lovingly puffs a glowing golden crumb to its baby!
                if (!quiet) {
                    for (auto &b : babies) {
                        if (!b.active || b.parentIdx != uint8_t(i) || b.treatActive || time < b.happyUntil) continue;
                        b.treatActive = true;
                        b.treatX = clampf(biteX, 22.0f, float(W - 22));
                        b.treatY = clampf(biteY, 38.0f, 188.0f);
                        const float bdx = b.x - b.treatX, bdy = b.y - b.treatY;
                        const float dLen = sqrtf(std::max(1.0f, bdx * bdx + bdy * bdy));
                        b.treatVx = clampf((bdx / dLen) * 18.0f, -22.0f, 22.0f);
                        b.treatVy = clampf((bdy / dLen) * 12.0f - 4.0f, -14.0f, 12.0f);
                        b.treatAge = 0.0f;
                        b.wandering = false;
                        setFishMood(f, FishMood::Heart, 1.9f);
                        spawnTrailDot(b.treatX, b.treatY - 2.0f, b.treatVx * 0.25f, -12.0f, 2);
                        break;
                    }
                }
                emitSoundAt((f.species == 10 || f.species == 21) ? SoundEvent::SeahorseSlurp : SoundEvent::FeedEat, f.x);
            }();
        }(); else if (stirring && f.puffHold <= 0.0f &&
                   (starlightWandActive() ||
                    (fabsf(stirX - f.x) < (stars >= 2 ? 150.0f : 115.0f) &&
                     fabsf(stirY - f.y) < (stars >= 2 ? 110.0f : 90.0f)))) {
            // Curious fish playfully follow the user's fingertip — when Starlight Wand blooms (>=1.2s),
            // ALL swimming fish form an adorable trailing parade circling around the wand!
            const float orbit = starlightWandActive() ? float(i) * 0.95f + time * 1.4f : 0.0f;
            const float wx = starlightWandActive() ? clampf(stirX + fastCos(orbit) * 28.0f, 22.0f, float(W - 22)) : stirX;
            const float wy = starlightWandActive() ? clampf(stirY + fastSin(orbit) * 18.0f, 40.0f, 186.0f) : stirY;
            const float dx = wx - f.x, dy = wy - f.y;
            if (dx * dx + dy * dy > 14.0f * 14.0f) {
                desired = clampf(dx * (starlightWandActive() ? 1.75f : 1.45f), -44.0f, 44.0f);
                targetY = clampf(wy + (i % 3 - 1) * 7.0f, 38.0f, 190.0f);
            } else {
                desired = f.vx * 0.55f;
                targetY = f.y;
            }
        } else if (time < feedAnticipateUntil && f.puffHold <= 0.0f &&
                   (f.hunger > 0.12f || fabsf(feedAnticipateX - f.x) < 92.0f) &&
                   fabsf(feedAnticipateX - f.x) < 152.0f && feedAnticipateCount < 3) {
            // v28.3 Lifelike Pinch-Charge Feed Anticipation: 1-3 eager fish rise & gather right beneath your poised fingertip!
            anticipatingNow = true;
            const int slot = feedAnticipateCount++;
            const float spreadX = slot == 0 ? 0.0f : (slot == 1 ? -18.0f : 18.0f);
            const float gx = clampf(feedAnticipateX + spreadX, 22.0f, float(W - 22));
            const float gy = clampf(feedAnticipateY + 22.0f + float(slot * 9), 50.0f, 168.0f);
            const float dx = gx - f.x, dy = gy - f.y;
            desired = clampf(dx * 1.45f, -38.0f, 38.0f);
            targetY = gy;
            if (fabsf(dx) < 38.0f && fabsf(dy) < 42.0f) {
                openMouthAim = true;
                f.eatOpen = std::min(0.65f, f.eatOpen + dt * 3.8f);
                eatPitchBias = clampf((feedAnticipateY - f.y) / 68.0f, -0.26f, -0.05f);
                if (f.mood == FishMood::None) setFishMood(f, stars >= 3 ? FishMood::Heart : FishMood::Note, 0.9f);
                if ((random() % 45) == 0) spawnTrailDot(f.x + (f.facing >= 0 ? 6.0f : -6.0f), f.y - 4.0f, 0.0f, -19.0f, 2);
            }
        } else if (profile.schooling > 0 || f.species == 3) {
            // Enhanced Mini Schooling: nearby peers align velocity & softly sync burst-and-coast gait phase!
            float groupX = 0, groupY = 0, groupV = 0, groupGait = 0;
            unsigned peers = 0;
            for (int j = 0; j < activeFishCount; ++j) {
                const auto &other = fish[j];
                if (&other == &f || other.activity != FishActivity::Swim) continue;
                const bool compat = (other.species == f.species) ||
                                    (species[other.species].schooling >= .35f && profile.schooling >= .35f);
                if (!compat || fabsf(other.x - f.x) > 105.0f || fabsf(other.y - f.y) > 74.0f) continue;
                groupX += other.x;
                groupY += other.y;
                groupV += other.vx;
                groupGait += other.gaitPhase;
                // v17.0 Gently harmonize 3D depth Z so schooling peers form true layered underwater ribbons!
                f.zTarget = clampf(f.zTarget + (other.z - f.z) * dt * 0.24f, 0.14f, 0.94f);
                ++peers;
            }
            if (peers) {
                const float w = std::max(0.45f, profile.schooling);
                desired += w * (clampf((groupX / peers - f.x) * .15f, -14, 14)
                    + clampf((groupV / peers - desired) * .42f, -11, 11));
                targetY += w * clampf((groupY / peers - targetY) * .62f, -24, 24);
                // Softly synchronize burst-and-coast rhythm when swimming side-by-side!
                const float avgGait = groupGait / float(peers);
                f.gaitPhase += fastSin((avgGait - f.gaitPhase) * 3.5f) * dt * 0.85f;
            } else if (f.species == 3) {
                targetY = clampf(166.0f + 12.0f * fastSin(time * 0.45f + i), 130.0f, 186.0f);
                if (f.x < anemoneX - 48.0f) desired = cruise;
                if (f.x > anemoneX + 48.0f) desired = -cruise;
            }
        } else if (f.species == 2 || isPuffer(f.species) ||
                   f.species == 10 || f.species == 11) {
            // Distinct cozy home micro-territories for non-schooling reef residents!
            float home = f.species == 2 ? 85.0f
                       : f.species == 3 ? anemoneX
                       : f.species == 13 ? float(caveX - 30)
                       : isPuffer(f.species) ? 215.0f : 58.0f;
            if (f.species == 3) targetY = clampf(166.0f + 12.0f * fastSin(time * 0.45f + i), 130.0f, 186.0f);
            if (f.species == 13) targetY = clampf(float(caveY - 12), 145.0f, 184.0f);
            if (f.species == 10) {
                const int patch = fabsf(f.x - grassX[0]) < fabsf(f.x - grassX[1]) ? 0 : 1;
                home = float(grassX[patch]);
                targetY = grassY[patch] - 20.0f;
            }
            if (f.x < home - 48) desired = cruise;
            if (f.x > home + 48) desired = -cruise;
        }
        // v36.0 Corrected & reachable reef micro-territory preferences (fixed species IDs: 16=Octopus, 17=Sea Turtle!)
        if (!target && disturbance <= .05f && !stirring && time >= rallyUntil &&
            time >= feedAnticipateUntil && f.quirk == FishQuirk::None) {
            if (f.species == 16 || f.species == 15 || f.species == 18) {
                // Coral Octopus / Sakura Axolotl / Yellow Boxfish gently favor sunny lower sand & clam clearing
                const float sandBias = clampf(162.0f + 12.0f * fastSin(time * 0.42f + float(i)), 142.0f, 184.0f);
                targetY += (sandBias - targetY) * 0.35f;
                if (f.x < clamX - 78.0f) desired += cruise * 0.18f;
                if (f.x > clamX + 78.0f) desired -= cruise * 0.18f;
            } else if (f.species == 0 || f.species == 17 || f.species == 19) {
                // Goldfish / Baby Sea Turtle / Tancho Koi gracefully favor bright upper-mid sunbeams
                const float skyBias = clampf(92.0f + 18.0f * fastSin(time * 0.36f + float(i) * 1.1f), 62.0f, 134.0f);
                targetY += (skyBias - targetY) * 0.25f;
            }
        }
        if (fullMoonNow && !target && !stirring && time >= feedAnticipateUntil &&
            f.quirk == FishQuirk::None && f.x >= 220.0f && f.x <= 286.0f && f.y >= 54.0f && f.y <= 182.0f) {
            // v28.3 Serene Full-Moon Silver-Pearl Moonbeam Glide: night fish drift dreamily through moonlight!
            desired *= 0.68f;
            targetY = std::max(54.0f, targetY - 6.0f);
            if ((random() % 160) == 0) {
                spawnTrailDot(f.x, f.y - 6.0f, 0.0f, -14.0f, 2);
            }
        }
        if (!openMouthAim && f.eatOpen > 0.0f) {
            f.eatOpen = std::max(0.0f, f.eatOpen - dt * 6.5f);
        }
        // Autonomous species-specific daily personality quirks (even without user taps!).
        if (!target && disturbance <= .05f && !stirring && f.puffHold <= 0.0f && time >= f.puffJetUntil) {
            if (f.quirk == FishQuirk::None && !quiet) {
                f.quirkTimer -= dt;
                if (f.quirkTimer <= 0.0f) [&]() __attribute__((noinline)) {
                    // v25.2 Calm, organic pacing (12.5..23.5s per fish + global 9..15s acrobatic cooldown)
                    f.quirkTimer = 12.5f + float(random() % 12);
                    const uint32_t trickRoll = random() % 100;
                    const bool bellySpec = (f.species == 0 || isPuffer(f.species) || f.species == 17);
                    const bool acroSpec = (f.species == 0 || f.species == 1 || f.species == 3 || f.species == 5 ||
                                           f.species == 15 || f.species == 17 || f.species == 18 ||
                                           f.species == 19 || f.species == 20);
                    const bool chaseSpec = (f.species == 0 || f.species == 5 || f.species == 15 || f.species == 18);
                    const bool bubbleSpec = (f.species == 0 || f.species == 3 || f.species == 10 || isPuffer(f.species));
                    const bool chubbyNow = speciesPlumpF[f.species] >= 72.0f;
                    if (bellySpec && (time < f.fullUntil || f.hunger < 0.28f || chubbyNow) &&
                        trickRoll < (chubbyNow ? 28u : 22u)) {
                        triggerFishTrick(FishQuirk::BellyFloat, i);
                    } else if (stars >= 1 && !foodAvailable && trickRoll >= 92 && time >= f.glassPeekUntil) {
                        // v37.0 Autonomous Curious Front-Glass Inspection (1 fish at a time gently glides to z=0.92 & faces user!)
                        bool someonePeeking = false;
                        for (int k = 0; k < activeFishCount; ++k) {
                            if (time < fish[k].glassPeekUntil) { someonePeeking = true; break; }
                        }
                        if (!someonePeeking) {
                            f.glassPeekUntil = time + 3.6f;
                            f.zTarget = 0.92f;
                            f.reactionUntil = std::max(f.reactionUntil, time + 2.4f);
                            f.quirkAnchorX = clampf(108.0f + float(random() % 104), 104.0f, 216.0f);
                            f.quirkAnchorY = clampf(92.0f + float(random() % 42), 88.0f, 138.0f);
                            setFishMood(f, stars >= 2 ? FishMood::Heart : FishMood::Question, 2.2f);
                        }
                    } else if (trickRoll < 14) {
                        triggerFishTrick(FishQuirk::YawnStretch, i);
                    } else if (acroSpec && f.hunger < 0.62f && tankTrickCooldown <= 0.0f &&
                               trickRoll >= 14 && trickRoll < 34) {
                        // v29.0 / v29.7 Rotate organically among 9 distinct swim paradigms — never repeating twice!
                        static constexpr FishQuirk pool[9] = {
                            FishQuirk::LoopRoll, FishQuirk::HorizontalTwirl, FishQuirk::FigureEight,
                            FishQuirk::DolphinArc, FishQuirk::SpyHop, FishQuirk::SpiralClimb,
                            FishQuirk::SideWaveDance, FishQuirk::TailSplash, FishQuirk::TailChase
                        };
                        const uint8_t count = chaseSpec ? 9u : 8u;
                        uint8_t pick = uint8_t(random() % count);
                        if (pick == lastAutoTrick) pick = uint8_t((pick + 1u + (random() % (count - 1u))) % count);
                        lastAutoTrick = pick;
                        if (triggerFishTrick(pool[pick], i)) {
                            tankTrickCooldown = 8.5f + float(random() % 7);
                        }
                    } else if (bubbleSpec && f.hunger < 0.68f && trickRoll >= 34 && trickRoll < 48) {
                        triggerFishTrick(FishQuirk::ChaseOwnBubble, i);
                    } else if (f.species == 1) {
                        // Blue Tang "Dory moment" (or playful algae nibble on tall water plant tips)!
                        if (random() & 1) {
                            f.quirk = FishQuirk::DoryPause;
                            f.quirkUntil = time + 0.90f;
                            setFishMood(f, FishMood::Question, 0.95f);
                        } else {
                            f.quirk = FishQuirk::GouramiExplore;
                            f.quirkUntil = time + 2.2f;
                            const int wp = random() & 1;
                            f.quirkAnchorX = float(waterPlantX[wp]);
                            f.quirkAnchorY = clampf(waterPlantY[wp] - 58.0f, 82.0f, 150.0f);
                        }
                    } else if (f.species == 0 || f.species == 19) {
                        // Goldfish / Tancho Koi floats up to give the water surface a playful 'boop' kiss ripple!
                        f.quirk = FishQuirk::SurfaceKiss;
                        f.quirkUntil = time + 2.6f;
                    } else if (f.species == 2) {
                        // Betta glides gracefully up to the surface to blow a cute 3-bubble nest!
                        f.quirk = FishQuirk::SurfaceBreath;
                        f.quirkUntil = time + 2.4f;
                    } else if (f.species == 3 && fabsf(f.x - anemoneX) < 62.0f) {
                        // Clownfish spontaneously snuggles into the swaying coral-pink sea anemone!
                        f.quirk = FishQuirk::ClownAnemone;
                        f.quirkUntil = time + 2.6f;
                        anemoneBounce = std::max(anemoneBounce, 0.65f);
                        spawnHeart(f.x, f.y - 10.0f);
                    } else if (f.species == 4) {
                        // Pearl Gourami probes seagrass/clam/anemone with delicate feelers OR rises for a dainty surface kiss!
                        const uint32_t roll = random() % 3u;
                        if (roll == 0u) {
                            f.quirk = FishQuirk::SurfaceKiss;
                            f.quirkUntil = time + 2.6f;
                        } else if (roll == 1u) {
                            f.quirk = FishQuirk::GouramiExplore;
                            f.quirkUntil = time + 3.0f;
                            const int wp = random() & 1;
                            f.quirkAnchorX = float(waterPlantX[wp]) + (wp ? -14.0f : 14.0f);
                            f.quirkAnchorY = clampf(waterPlantY[wp] - 46.0f, 94.0f, 166.0f);
                            f.reactionUntil = std::max(f.reactionUntil, time + 2.4f);
                            setFishMood(f, FishMood::Question, 1.8f);
                        } else {
                            f.quirk = FishQuirk::GouramiExplore;
                            f.quirkUntil = time + 3.0f;
                            f.quirkAnchorX = (random() & 1) ? clamX : anemoneX;
                            f.quirkAnchorY = 178.0f;
                            f.reactionUntil = std::max(f.reactionUntil, time + 2.4f);
                            setFishMood(f, FishMood::Question, 1.8f);
                        }
                    } else if (f.species == 5 && f.y < 105.0f) {
                        // Sunlit Guppy twinkles in high shallow God Rays with a joyful S-waltz or surface kiss!
                        if ((random() % 3) == 0) {
                            f.quirk = FishQuirk::SurfaceKiss;
                            f.quirkUntil = time + 2.2f;
                        } else {
                            f.quirk = FishQuirk::GuppyWaltz;
                            f.quirkUntil = time + 2.0f;
                            setFishMood(f, FishMood::Note, 1.4f);
                        }
                    } else if (f.species == 7) {
                        // Neon Tetra spontaneous school shimmer!
                        f.quirk = FishQuirk::NeonFlash;
                        f.quirkUntil = time + 1.8f;
                    } else if (f.species == 10 && draggedGrass < 0 && draggedWaterPlant < 0) {
                        // Seahorse curls its tail beside a water plant or grass blade for a cozy swaying nap!
                        f.quirk = FishQuirk::SeahorseCling;
                        f.quirkUntil = time + 6.5f;
                        const int plantIdx = fabsf(f.x - waterPlantX[0]) < fabsf(f.x - waterPlantX[1]) ? 0 : 1;
                        f.quirkAnchorX = float(waterPlantX[plantIdx] + (plantIdx == 0 ? 10 : -10));
                        f.quirkAnchorY = clampf(waterPlantY[plantIdx] - 34.0f, 118.0f, 174.0f);
                        setFishMood(f, FishMood::Sleep, 5.5f);
                    } else if (f.species == 13) {
                        // Coral Puffer lazily naps by the cave doorstep!
                        setFishMood(f, FishMood::Sleep, 2.2f);
                    } else if (f.species == 15) {
                        // Sakura Axolotl pads along the sunlit sand with cute gill-flutter & yawn bubble!
                        f.quirk = FishQuirk::AxolotlStroll;
                        f.quirkUntil = time + 3.4f;
                        spawnTrailDot(f.x + (f.vx >= 0 ? 10.0f : -10.0f), f.y - 3.0f, 0.0f, -15.0f, 3);
                    } else if (f.species == 16) {
                        // v37.0 3D Coral Octopus: curious stealth scout near clam/cave OR playful upward jet-hop!
                        if (random() & 1) {
                            f.quirk = FishQuirk::GouramiExplore;
                            f.quirkUntil = time + 2.8f;
                            f.quirkAnchorX = (random() & 1) ? clamX : float(caveX - 24);
                            f.quirkAnchorY = 168.0f;
                            setFishMood(f, FishMood::Question, 1.6f);
                        } else {
                            f.vy = -34.0f;
                            f.swimEffort = 0.92f;
                            f.reactionUntil = std::max(f.reactionUntil, time + 1.4f);
                            setFishMood(f, FishMood::Note, 1.5f);
                            spawnTrailDot(f.x - 4.0f, f.y + 8.0f, -5.0f, -14.0f, 2);
                            spawnTrailDot(f.x + 4.0f, f.y + 10.0f, 5.0f, -16.0f, 2);
                        }
                    } else if (f.species == 18) {
                        // Yellow Boxfish helicopter hover pause & curious left-right scout!
                        f.quirk = FishQuirk::BoxfishHover;
                        f.quirkUntil = time + 1.35f;
                        setFishMood(f, FishMood::Question, 1.1f);
                    } else if (f.species == 21) {
                        // v37.0 3D Ice Leafy Seadragon: serene floating canopy drift + twinkling frost mote!
                        if ((random() % 3) == 0 && tankTrickCooldown <= 0.0f) {
                            triggerFishTrick(FishQuirk::HorizontalTwirl, i);
                            tankTrickCooldown = 8.0f;
                        } else {
                            f.quirk = FishQuirk::GouramiExplore;
                            f.quirkUntil = time + 3.4f;
                            f.quirkAnchorX = clampf(f.x + ((random() & 1) ? 36.0f : -36.0f), 42.0f, float(W - 42));
                            f.quirkAnchorY = clampf(60.0f + float(random() % 28), 54.0f, 92.0f);
                            spawnTrailDot(f.x, f.y - 6.0f, 0.0f, -11.0f, 2);
                        }
                    } else if (f.species == 20 && activeBubbleRings() < 2) {
                        // Smiling Beluga playfully blows a spontaneous bubble ring!
                        const float bd = f.vx >= 0 ? 1.0f : -1.0f;
                        spawnBubbleRing(f.x + bd * 18.0f, f.y - 6.0f, bd * 9.0f);
                        setFishMood(f, FishMood::Note, 1.5f);
                    }
                }();
            }
            // Active quirk motion behaviors (outlined as noinline so 22 KB of rare trick code stays out of hot swim I-Cache!):
            if (f.quirk != FishQuirk::None) [&]() __attribute__((noinline)) {
            if (f.quirk == FishQuirk::DoryPause || f.quirk == FishQuirk::TurtleTuck) {
                desired = f.vx * 0.10f;
                targetY = f.y;
                if (f.quirk == FishQuirk::TurtleTuck) {
                    f.zTarget = std::max(f.zTarget, 0.80f);
                }
            } else if (f.quirk == FishQuirk::TerritorialFlare) {
                // #2 Betta & #11 Lionfish: proud front-glass 3/4 veil/mane presentation!
                desired = f.vx * 0.12f;
                targetY = clampf(f.y + fastSin(time * 4.5f + float(i)) * 2.5f, 44.0f, 184.0f);
                f.zTarget = (f.species == 2) ? 0.88f : 0.86f;
                f.swimEffort = std::max(f.swimEffort, 0.80f);
            } else if (f.quirk == FishQuirk::BoxfishHover) {
                // #18 Yellow Boxfish: silky front-glass hover-kiss (+90 deg) with rhythmic mouth puckers (no 2D vx snap!)
                desired = f.vx * 0.08f;
                targetY = clampf(f.y + fastSin(time * 5.2f) * 2.2f, 44.0f, 182.0f);
                f.zTarget = 0.92f;
                f.rollAngle = fastSin(time * 10.5f) * 0.11f;
                openMouthAim = true;
                f.eatOpen = std::max(f.eatOpen, 0.35f + 0.45f * (0.5f + 0.5f * fastSin(time * 12.0f)));
            } else if (f.quirk == FishQuirk::GoldfishSpin) {
                // #0 Goldfish: joyful 3D forward-approaching eased 360-deg barrel-twirl!
                const float dur = 1.65f;
                const float p = clampf((dur - (f.quirkUntil - time)) / dur, 0.0f, 1.0f);
                const float pEase = p * p * (3.0f - 2.0f * p);
                const float sDir = f.trickStartDir >= 0.0f ? 1.0f : -1.0f;
                const float baseY = (sDir >= 0.0f) ? 0.0f : 3.1415926f;
                float y3 = baseY + pEase * 6.2831853f * sDir;
                while (y3 > 3.1415926f) y3 -= 6.2831853f;
                while (y3 <= -3.1415926f) y3 += 6.2831853f;
                f.yaw3D = y3;
                f.facing = fastCos(y3);
                f.turnSide = (fastSin(y3) >= 0.0f) ? 1 : -1;
                f.zTarget = clampf(f.trickAnchorZ + fastSin(p * 3.1415926f) * 0.22f, 0.20f, 0.94f);
                f.rollAngle = fastSin(p * 6.2831853f) * 0.18f * sDir;
                f.swimEffort = 0.92f;
                desired = fastCos(y3) * 18.0f;
                targetY = clampf(f.quirkAnchorY - fastSin(p * 3.1415926f) * 10.0f, 44.0f, 184.0f);
                if (!f.quirkMidFired && p >= 0.48f) {
                    f.quirkMidFired = true;
                    spawnTrailDot(f.x, f.y - 6.0f, sDir * 4.0f, -15.0f, 3);
                }
            } else if (f.quirk == FishQuirk::GuppyWaltz) {
                // #5 Fancy Guppy: true 3D ribbon-tail 360-deg corkscrew pirouette!
                const float dur = 2.0f;
                const float p = clampf((dur - (f.quirkUntil - time)) / dur, 0.0f, 1.0f);
                const float pEase = p * p * (3.0f - 2.0f * p);
                const float sDir = f.trickStartDir >= 0.0f ? 1.0f : -1.0f;
                const float baseY = (sDir >= 0.0f) ? 0.0f : 3.1415926f;
                float y3 = baseY + pEase * 6.2831853f * sDir;
                while (y3 > 3.1415926f) y3 -= 6.2831853f;
                while (y3 <= -3.1415926f) y3 += 6.2831853f;
                f.yaw3D = y3;
                f.facing = fastCos(y3);
                f.turnSide = (fastSin(y3) >= 0.0f) ? 1 : -1;
                f.zTarget = clampf(f.trickAnchorZ + fastSin(p * 6.2831853f) * 0.16f, 0.20f, 0.92f);
                f.bankRoll = fastSin(p * 6.2831853f) * 0.18f;
                f.swimEffort = 0.96f;
                desired = fastCos(y3) * 28.0f;
                targetY = clampf(f.quirkAnchorY + fastSin(p * 6.2831853f) * 12.0f, 44.0f, 178.0f);
                if (!f.quirkMidFired && p >= 0.50f) {
                    f.quirkMidFired = true;
                    spawnTrailDot(f.x, f.y - 4.0f, -sDir * 6.0f, -14.0f, 2);
                }
            } else if (f.quirk == FishQuirk::NeonFlash) {
                // #7 Neon Tetra: electric cyan shimmer + synchronized 3D schooling Z+X sweep!
                desired = (f.vx >= 0.0f ? 1.0f : -1.0f) * 48.0f;
                f.swimEffort = 0.95f;
                f.reactionUntil = std::max(f.reactionUntil, time + 0.35f);
            } else if (f.quirk == FishQuirk::AngelGlide) {
                // #8 Angelfish: regal slow-mo 3D vertical sail-display flourish!
                const float dur = 2.1f;
                const float p = clampf((dur - (f.quirkUntil - time)) / dur, 0.0f, 1.0f);
                const float pEase = p * p * (3.0f - 2.0f * p);
                const float sDir = f.trickStartDir >= 0.0f ? 1.0f : -1.0f;
                const float baseY = (sDir >= 0.0f) ? 0.0f : 3.1415926f;
                float y3 = baseY + pEase * 6.2831853f * sDir;
                while (y3 > 3.1415926f) y3 -= 6.2831853f;
                while (y3 <= -3.1415926f) y3 += 6.2831853f;
                f.yaw3D = y3;
                f.facing = fastCos(y3);
                f.turnSide = (fastSin(y3) >= 0.0f) ? 1 : -1;
                f.zTarget = clampf(f.trickAnchorZ + fastSin(p * 3.1415926f) * 0.18f, 0.22f, 0.92f);
                gaitPitchBias -= fastSin(p * 3.1415926f) * 0.16f;
                f.swimEffort = 0.62f;
                desired = fastCos(y3) * 14.0f;
                targetY = clampf(f.quirkAnchorY - fastSin(p * 3.1415926f) * 10.0f, 48.0f, 178.0f);
            } else if (f.quirk == FishQuirk::DiscusParade) {
                // #9 Discus: stately serene 3D crescent glide + forward parade sweep!
                const float dur = 3.4f;
                const float p = clampf((dur - (f.quirkUntil - time)) / dur, 0.0f, 1.0f);
                desired = (f.trickStartDir >= 0.0f ? 1.0f : -1.0f) * 20.0f;
                targetY = clampf(f.y + fastSin(p * 6.2831853f) * 6.0f, 48.0f, 180.0f);
                f.zTarget = clampf(f.trickAnchorZ + 0.14f, 0.26f, 0.90f);
                f.swimEffort = 0.48f;
            } else if (f.quirk == FishQuirk::SeahorseTwirl) {
                // #10 Seahorse: joyful 3D vertical 360-deg spiral twirl + bouncy bob!
                const float dur = 1.9f;
                const float p = clampf((dur - (f.quirkUntil - time)) / dur, 0.0f, 1.0f);
                const float pEase = p * p * (3.0f - 2.0f * p);
                const float sDir = f.trickStartDir >= 0.0f ? 1.0f : -1.0f;
                const float baseY = (sDir >= 0.0f) ? 0.0f : 3.1415926f;
                float y3 = baseY + pEase * 6.2831853f * sDir;
                while (y3 > 3.1415926f) y3 -= 6.2831853f;
                while (y3 <= -3.1415926f) y3 += 6.2831853f;
                f.yaw3D = y3;
                f.facing = fastCos(y3);
                f.turnSide = (fastSin(y3) >= 0.0f) ? 1 : -1;
                f.zTarget = clampf(f.trickAnchorZ + fastSin(p * 3.1415926f) * 0.16f, 0.22f, 0.90f);
                f.swimEffort = 0.90f;
                desired = (f.quirkAnchorX - f.x) * 0.9f;
                targetY = clampf(f.quirkAnchorY - fastSin(p * 3.1415926f) * 14.0f, 44.0f, 182.0f);
                if (!f.quirkMidFired && p >= 0.48f) {
                    f.quirkMidFired = true;
                    spawnTrailDot(f.x + fastCos(y3) * 5.0f, f.y - 8.0f, 0.0f, -18.0f, 3);
                }
            } else if (f.quirk == FishQuirk::JellyPulse) {
                // #14 Starlight Jellyfish: 2-beat rhythmic bioluminescent bell pulse + starlight drift!
                const float dur = 2.1f;
                const float p = clampf((dur - (f.quirkUntil - time)) / dur, 0.0f, 1.0f);
                const float pulseWave = 0.5f + 0.5f * fastSin(p * 12.56637f);
                f.phase += dt * (2.6f + pulseWave * 4.4f);
                f.zTarget = clampf(f.trickAnchorZ + 0.16f * fastSin(p * 3.1415926f), 0.22f, 0.92f);
                f.swimEffort = 0.55f + 0.45f * pulseWave;
                desired = fastSin(p * 6.2831853f) * 12.0f;
                targetY = clampf(f.y - pulseWave * 16.0f, 44.0f, 174.0f);
                if (!f.quirkMidFired && p >= 0.52f) {
                    f.quirkMidFired = true;
                    spawnShockWave(f.x, f.y, 44.0f, 0.72f, 2);
                }
            } else if (f.quirk == FishQuirk::KoiZen) {
                // #19 Tancho Koi: serene 3D Zen S-arc displaying flowing ribbon fins & golden petals!
                const float dur = 2.4f;
                const float p = clampf((dur - (f.quirkUntil - time)) / dur, 0.0f, 1.0f);
                const float sDir = f.trickStartDir >= 0.0f ? 1.0f : -1.0f;
                const float baseY = (sDir >= 0.0f) ? 0.0f : 3.1415926f;
                float y3 = baseY + fastSin(p * 6.2831853f) * 0.72f;
                while (y3 > 3.1415926f) y3 -= 6.2831853f;
                while (y3 <= -3.1415926f) y3 += 6.2831853f;
                f.yaw3D = y3;
                f.facing = fastCos(y3);
                f.zTarget = clampf(f.trickAnchorZ + fastSin(p * 6.2831853f) * 0.16f, 0.22f, 0.92f);
                f.swimEffort = 0.65f;
                desired = sDir * 22.0f;
                targetY = clampf(f.y + fastSin(p * 6.2831853f) * 8.0f, 48.0f, 180.0f);
                if (!f.quirkMidFired && p >= 0.50f) {
                    f.quirkMidFired = true;
                    spawnPetal(f.x, f.y - 4.0f, -sDir * 6.0f, -10.0f, 1u);
                }
            } else if (f.quirk == FishQuirk::BelugaRingBow) {
                // #20 Baby Beluga: front-glass 3D joyful pitch bow + mouth pucker!
                const float dur = 1.85f;
                const float p = clampf((dur - (f.quirkUntil - time)) / dur, 0.0f, 1.0f);
                f.zTarget = 0.88f;
                gaitPitchBias += fastSin(p * 3.1415926f) * 0.24f;
                if (p < 0.42f) {
                    openMouthAim = true;
                    f.eatOpen = std::max(f.eatOpen, fastSin((p / 0.42f) * 3.1415926f) * 0.78f);
                }
                desired = (f.trickStartDir >= 0.0f ? 1.0f : -1.0f) * 14.0f;
                targetY = clampf(f.y - fastSin(p * 3.1415926f) * 8.0f, 44.0f, 178.0f);
            } else if (f.quirk == FishQuirk::OctoJetPeek) {
                // #16 Coral Octopus: tentacles-first jet hop keeping cute 3/4-front eyes locked on user!
                desired = f.vx * 0.78f;
                targetY = clampf(f.y - 4.0f, 44.0f, 182.0f);
                f.zTarget = std::max(f.zTarget, 0.80f);
                f.swimEffort = 0.86f;
            } else if (f.quirk == FishQuirk::SurfaceBreath) {
                targetY = 39.0f;
                desired *= 0.6f;
                if (f.y <= 46.0f) {
                    // Betta blows a cute 3-bubble floating nest right under the water surface!
                    const float bd = f.vx >= 0 ? 1.0f : -1.0f;
                    spawnMiniRipple(f.x + bd * 6.0f, 30.0f);
                    for (int nb = 0; nb < 3; ++nb) {
                        spawnTrailDot(f.x + bd * (4.0f + nb * 4.0f), 35.0f + (nb % 2) * 2.0f, 0.0f, -4.0f, 3);
                    }
                    setFishMood(f, FishMood::Note, 1.1f);
                    f.quirk = FishQuirk::None;
                    f.quirkUntil = 0.0f;
                }
            } else if (f.quirk == FishQuirk::SurfaceKiss) {
                // Playful surface kiss: floats up to waterline, opens little mouth 'boop!', ripples surface & dives back!
                targetY = 36.0f;
                desired *= 0.52f;
                if (f.y <= 52.0f) {
                    openMouthAim = true;
                    f.eatOpen = std::max(f.eatOpen, 0.58f);
                }
                if (f.y <= 41.0f) {
                    const float bd = f.facing >= 0.0f ? 1.0f : -1.0f;
                    spawnMiniRipple(f.x + bd * 8.0f, 30.0f);
                    spawnTrailDot(f.x + bd * 8.0f, 35.0f, bd * 4.0f, -12.0f, 2);
                    spawnTrailDot(f.x + bd * 11.0f, 37.0f, -bd * 3.0f, -10.0f, 1);
                    setFishMood(f, FishMood::Note, 1.4f);
                    emitSoundAt(SoundEvent::SurfaceKiss, f.x);
                    f.vy = 18.0f;
                    f.quirk = FishQuirk::None;
                    f.quirkUntil = 0.0f;
                }
            } else if (f.quirk == FishQuirk::SeahorseCling) {
                desired = clampf((f.quirkAnchorX - f.x) * 1.8f, -16.0f, 16.0f);
                targetY = f.quirkAnchorY + fastSin(time * 2.1f) * 3.5f;
                f.zTarget = 0.42f;
            } else if (f.quirk == FishQuirk::ClownAnemone) {
                const float rem = f.quirkUntil - time;
                const float ax = rem > 1.3f ? anemoneX : clampf(anemoneX + 46.0f, 36.0f, float(W - 36));
                const float ay = rem > 1.3f ? clampf(anemoneY - 32.0f, 64.0f, 186.0f) : 148.0f;
                desired = clampf((ax - f.x) * 1.4f, -38.0f, 38.0f);
                targetY = ay;
                f.zTarget = 0.84f;
                if (fabsf(f.x - anemoneX) < 28.0f && rem > 1.0f) {
                    f.rollAngle = fastSin(time * 14.0f) * 0.14f;
                }
            } else if (f.quirk == FishQuirk::GouramiExplore) {
                desired = clampf((f.quirkAnchorX - f.x) * 0.9f, -20.0f, 20.0f);
                targetY = f.quirkAnchorY;
                f.zTarget = std::max(f.zTarget, 0.82f);
                if (f.species == 4) {
                    f.reactionUntil = std::max(f.reactionUntil, time + 0.45f);
                }
            } else if (f.quirk == FishQuirk::AxolotlStroll) {
                targetY = clampf(sandBackHorizonY(f.x) - 18.0f, 166.0f, 186.0f);
                desired *= 0.56f;
                f.zTarget = 0.86f;
                f.breathePhase += dt * 3.0f;
                f.swimEffort = 0.30f + 0.22f * (0.5f + 0.5f * fastSin(time * 4.8f + float(i)));
                // Sakura Axolotl is besties with the foreground Sand Crab -> shared heart, sakura petals & excited claw wave!
                if (fabsf(f.x - crabX) < 38.0f) {
                    crabWaveUntil = std::max(crabWaveUntil, time + 2.4f);
                    if (f.mood != FishMood::Heart) {
                        setFishMood(f, FishMood::Heart, 1.8f);
                        spawnHeart((f.x + crabX) * 0.5f, 192.0f);
                        spawnPetal(f.x, f.y - 6.0f, -6.0f, -12.0f, 0);
                        spawnPetal(crabX, 202.0f, 6.0f, -14.0f, 0);
                    }
                }
            } else if (f.quirk == FishQuirk::AngelHeart) {
                // #21 Ice Leafy Seadragon: mythical 3D Frost-Helix Flourish displaying all 7 leaf-wings!
                const float dur = 2.4f;
                const float p = clampf((dur - (f.quirkUntil - time)) / dur, 0.0f, 1.0f);
                const float ang = p * 6.2831853f;
                const float hx = clampf(f.quirkAnchorX + fastSin(ang) * 22.0f, 28.0f, float(W - 28));
                const float hy = clampf(f.quirkAnchorY + fastSin(ang * 2.0f) * 11.0f, 44.0f, 172.0f);
                const float sDir = f.trickStartDir >= 0.0f ? 1.0f : -1.0f;
                const float baseY = (sDir >= 0.0f) ? 0.0f : 3.1415926f;
                float y3 = baseY + fastSin(ang) * 0.82f;
                while (y3 > 3.1415926f) y3 -= 6.2831853f;
                while (y3 <= -3.1415926f) y3 += 6.2831853f;
                f.yaw3D = y3;
                f.facing = fastCos(y3);
                f.zTarget = clampf(f.trickAnchorZ + fastSin(ang) * 0.22f, 0.20f, 0.92f);
                f.swimEffort = 0.84f;
                desired = clampf((hx - f.x) * 2.2f, -34.0f, 34.0f);
                targetY = hy;
                if (!f.quirkMidFired && p >= 0.48f) {
                    f.quirkMidFired = true;
                    spawnPetal(f.x, f.y - 4.0f, 0.0f, -12.0f, 2u);
                }
            } else if (f.quirk == FishQuirk::HeadPet) {
                // Cozy head-pet bliss: slows gently, bobs softly toward finger!
                desired = clampf((f.quirkAnchorX - f.x) * 0.55f, -12.0f, 12.0f);
                targetY = clampf(f.quirkAnchorY + fastSin(time * 5.2f) * 3.0f, 42.0f, 184.0f);
            } else if (f.quirk == FishQuirk::BellyTickle) {
                // Playful giggle-wiggle hovering & lightly twisting!
                desired = f.vx * 0.25f;
                targetY = clampf(f.y + fastSin(time * 10.5f) * 2.5f, 42.0f, 184.0f);
            } else if (f.quirk == FishQuirk::TailBoop) {
                // Brief startled dash -> then cheeky snap U-turn to stare back with '?'!
                if (f.tailLookBackAt > 0.0f && time >= f.tailLookBackAt) {
                    const float rev = f.facing >= 0.0f ? -1.0f : 1.0f;
                    f.vx = rev * 16.0f;
                    f.vy = -4.0f;
                    f.scareUntil = 0.0f;
                    f.tailLookBackAt = 0.0f;
                    setFishMood(f, FishMood::Question, 1.35f);
                }
                desired = f.tailLookBackAt > 0.0f ? f.vx : (f.vx * 0.35f);
                targetY = f.y;
            } else if (f.quirk == FishQuirk::SulkyPout) {
                // Haughty "Hmph!" slow sulky drift facing away
                desired = (f.vx >= 0.0f ? 1.0f : -1.0f) * 10.0f;
                targetY = clampf(f.y - 3.0f, 46.0f, 182.0f);
            } else if (f.quirk == FishQuirk::LoopRoll) {
                // v25.2 Smooth eased 360° vertical loop-de-loop: randomly Upward back-loop (0) OR Downward dive-loop (1)!
                const float loopDur = 1.16f;
                const float pLoop = clampf((loopDur - (f.quirkUntil - time)) / loopDur, 0.0f, 1.0f);
                const float pEased = pLoop - 0.04f * fastSin(pLoop * 6.2831853f) / 6.2831853f;
                const float loopDir = f.trickStartDir >= 0.0f ? 1.0f : -1.0f;
                const float vSign = (f.trickVariant & 1) ? -1.0f : 1.0f;
                const float theta = pEased * 6.2831853f;
                f.rollAngle = -loopDir * vSign * theta;
                const float lx = clampf(f.quirkAnchorX + fastSin(theta) * 21.0f * loopDir, 22.0f, float(W - 22));
                const float minY = std::max(38.0f, waterSurfaceYAt(lx) + 12.0f);
                const float ly = clampf(f.quirkAnchorY - vSign * (1.0f - fastCos(theta)) * 16.0f, minY, 188.0f);
                f.x = lx;
                f.y = ly;
                desired = fastCos(theta) * 24.0f * loopDir;
                targetY = ly;
                if (fmodf(pLoop * 6.0f, 1.0f) < dt * 6.0f) {
                    spawnTrailDot(f.x, f.y, -fastCos(theta) * 5.0f * loopDir, -10.0f, (random() & 1) ? 2 : 1);
                }
            } else if (f.quirk == FishQuirk::TailChase) {
                // v25.2 Gentler eased 1.6-loop tail-chasing whirl (randomly Upward or Downward)!
                const float dur = 1.50f;
                const float pSpin = clampf((dur - (f.quirkUntil - time)) / dur, 0.0f, 1.0f);
                const float pEased = pSpin - 0.12f * fastSin(pSpin * 6.2831853f) / 6.2831853f;
                const float spinDir = f.trickStartDir >= 0.0f ? 1.0f : -1.0f;
                const float vSign = (f.trickVariant & 1) ? -1.0f : 1.0f;
                const float theta = pEased * 10.0531f; // Playful 1.6 loops
                f.rollAngle = -spinDir * vSign * theta;
                const float sx = clampf(f.quirkAnchorX + fastSin(theta) * 10.5f * spinDir, 22.0f, float(W - 22));
                const float minY = std::max(38.0f, waterSurfaceYAt(sx) + 12.0f);
                const float sy = clampf(f.quirkAnchorY - vSign * (1.0f - fastCos(theta)) * 8.0f, minY, 188.0f);
                f.x = sx;
                f.y = sy;
                desired = fastCos(theta) * 24.0f * spinDir;
                targetY = sy;
                if (fmodf(pSpin * 7.0f, 1.0f) < dt * 7.0f) {
                    spawnTrailDot(f.x, f.y, -fastCos(theta) * 4.5f * spinDir, -11.0f, 1);
                }
            } else if (f.quirk == FishQuirk::HorizontalTwirl) {
                // v25.2 Graceful 3D Left-Right Horizontal Ballet Circle (CW front-pass OR CCW back-pass)!
                const float dur = 1.65f;
                const float p = clampf((dur - (f.quirkUntil - time)) / dur, 0.0f, 1.0f);
                const float pEased = p - 0.12f * fastSin(p * 6.2831853f) / 6.2831853f;
                const float dir = f.trickStartDir >= 0.0f ? 1.0f : -1.0f;
                const float zSign = (f.trickVariant & 1) ? -1.0f : 1.0f;
                const float theta = pEased * 6.2831853f;
                const float lx = clampf(f.quirkAnchorX + fastSin(theta) * 24.0f * dir, 24.0f, float(W - 24));
                const float minY = std::max(38.0f, waterSurfaceYAt(lx) + 12.0f);
                const float ly = clampf(f.quirkAnchorY - fastSin(theta * 2.0f) * 4.5f * zSign, minY, 186.0f);
                f.x = lx;
                f.y = ly;
                f.z = clampf(f.trickAnchorZ + (1.0f - fastCos(theta)) * 0.21f * zSign, 0.14f, 0.94f);
                f.zTarget = f.z;
                f.facing = fastCos(theta) * dir;
                const float twirlVz = fastSin(theta) * zSign;
                f.turnSide = (twirlVz >= 0.0f) ? 1 : -1;
                f.yaw3D = atan2f(twirlVz, fastCos(theta) * dir);
                f.bankRoll = fastSin(theta) * 0.16f * dir * zSign;
                f.rollAngle = fastSin(theta) * 0.20f * dir * zSign;
                desired = fastCos(theta) * 24.0f * dir;
                targetY = ly;
                if (!f.quirkMidFired && p >= 0.50f) {
                    f.quirkMidFired = true;
                    spawnTrailDot(f.x, f.y - 3.0f, -dir * 4.0f, -12.0f, 2);
                }
            } else if (f.quirk == FishQuirk::FigureEight) {
                // v25.2 Dreamy Horizontal Figure-8 '∞' Ribbon Waltz (up-first OR down-first)!
                const float dur = 2.05f;
                const float p = clampf((dur - (f.quirkUntil - time)) / dur, 0.0f, 1.0f);
                const float pEased = p - 0.10f * fastSin(p * 6.2831853f) / 6.2831853f;
                const float dir = f.trickStartDir >= 0.0f ? 1.0f : -1.0f;
                const float vSign = (f.trickVariant & 1) ? -1.0f : 1.0f;
                const float theta = pEased * 6.2831853f;
                const float lx = clampf(f.quirkAnchorX + fastSin(theta) * 26.0f * dir, 24.0f, float(W - 24));
                const float minY = std::max(40.0f, waterSurfaceYAt(lx) + 12.0f);
                const float ly = clampf(f.quirkAnchorY - fastSin(theta * 2.0f) * 11.5f * vSign, minY, 186.0f);
                f.x = lx;
                f.y = ly;
                f.z = clampf(f.trickAnchorZ + (1.0f - fastCos(theta)) * 0.14f * vSign, 0.16f, 0.90f);
                f.zTarget = f.z;
                f.facing = fastCos(theta) * dir;
                const float figVz = fastSin(theta) * 0.65f * vSign;
                f.turnSide = (figVz >= 0.0f) ? 1 : -1;
                f.yaw3D = atan2f(figVz, fastCos(theta) * dir);
                f.bankRoll = -fastCos(theta * 2.0f) * 0.16f * vSign * dir;
                f.rollAngle = -fastCos(theta * 2.0f) * 0.24f * vSign * dir;
                desired = fastCos(theta) * 26.0f * dir;
                targetY = ly;
                if (fmodf(p * 6.0f, 1.0f) < dt * 6.0f) {
                    spawnTrailDot(f.x, f.y, -fastCos(theta) * 4.0f * dir, -10.0f, 1);
                }
            } else if (f.quirk == FishQuirk::DolphinArc) {
                // v25.2 Cheerful Double Dolphin Wave-Hop (upward arches OR downward swoops)!
                const float dur = 1.70f;
                const float p = clampf((dur - (f.quirkUntil - time)) / dur, 0.0f, 1.0f);
                const float dir = f.trickStartDir >= 0.0f ? 1.0f : -1.0f;
                const float vSign = (f.trickVariant & 1) ? -1.0f : 1.0f;
                const float startX = clampf(f.quirkAnchorX - dir * 16.0f, 24.0f, float(W - 24));
                const float lx = clampf(startX + p * 36.0f * dir, 22.0f, float(W - 22));
                const float sWave = fastSin(p * 6.2831853f);
                const float minY = std::max(38.0f, waterSurfaceYAt(lx) + 12.0f);
                const float ly = clampf(f.quirkAnchorY - vSign * fabsf(sWave) * 15.0f, minY, 188.0f);
                const float slopeCos = fastCos(p * 6.2831853f) * (sWave >= 0.0f ? 1.0f : -1.0f);
                f.x = lx;
                f.y = ly;
                f.facing = dir;
                f.rollAngle = -slopeCos * 0.36f * dir * vSign;
                desired = 24.0f * dir;
                targetY = ly;
                if (!f.quirkMidFired && p >= 0.48f) {
                    f.quirkMidFired = true;
                    spawnTrailDot(f.x, f.y - 4.0f, -dir * 4.0f, -14.0f, 2);
                    spawnTrailDot(f.x - dir * 5.0f, f.y - 2.0f, -dir * 3.0f, -11.0f, 1);
                }
            } else if (f.quirk == FishQuirk::SpyHop) {
                // v29.0 Curious vertical nose-up dolphin spy-hop peeking near the surface + 3 cheek bubbles!
                const float dur = 2.15f;
                const float p = clampf((dur - (f.quirkUntil - time)) / dur, 0.0f, 1.0f);
                const float dir = f.trickStartDir >= 0.0f ? 1.0f : -1.0f;
                const float riseEnv = fastSin(p * 3.1415926f);
                const float holdCurve = clampf(riseEnv * 1.45f, 0.0f, 1.0f);
                const float swayX = fastSin(p * 6.2831853f) * 5.0f * (f.trickVariant ? -1.0f : 1.0f);
                const float lx = clampf(f.quirkAnchorX + swayX, 26.0f, float(W - 26));
                const float surfMinY = std::max(38.0f, waterSurfaceYAt(lx) + 12.0f);
                const float peakY = std::max(surfMinY, std::min(f.quirkAnchorY - 34.0f, surfMinY + 12.0f));
                const float ly = clampf(f.quirkAnchorY + (peakY - f.quirkAnchorY) * holdCurve + fastSin(time * 5.2f) * 1.8f * holdCurve, surfMinY, 188.0f);
                f.x = lx;
                f.y = ly;
                f.facing = dir;
                f.rollAngle = -dir * 0.80f * holdCurve;
                f.swimEffort = 0.68f;
                desired = dir * 4.0f;
                targetY = ly;
                if (!f.quirkMidFired && p >= 0.44f) {
                    f.quirkMidFired = true;
                    for (int k = 0; k < 3; ++k) {
                        spawnTrailDot(f.x + dir * (4.0f + float(k) * 2.0f), f.y - 8.0f - float(k) * 3.0f,
                                      dir * (2.5f + float(k)), -14.0f - float(k) * 2.0f, k == 0 ? 3 : 2);
                    }
                    sloshVelocity = clampf(sloshVelocity + (dir * 10.0f), -48.0f, 48.0f);
                    rippleX = f.x;
                    rippleY = std::max(30.0f, waterSurfaceYAt(f.x));
                    rippleTime = std::max(rippleTime, 0.36f);
                }
            } else if (f.quirk == FishQuirk::SpiralClimb) {
                // v29.0 Graceful 3D spiral helix climb upward with shimmering bubble ribbon!
                const float dur = 2.30f;
                const float p = clampf((dur - (f.quirkUntil - time)) / dur, 0.0f, 1.0f);
                const float dir = (f.trickStartDir >= 0.0f ? 1.0f : -1.0f) * ((f.trickVariant & 1) ? -1.0f : 1.0f);
                const float theta = p * 9.424778f; // 1.5 full 3D turns
                const float radius = 22.0f * (1.0f - p * 0.25f);
                const float lx = clampf(f.quirkAnchorX + fastSin(theta) * radius * dir, 24.0f, float(W - 24));
                const float lz = clampf(f.trickAnchorZ + fastCos(theta) * 0.24f, 0.14f, 0.92f);
                const float surfMinY = std::max(40.0f, waterSurfaceYAt(lx) + 14.0f);
                const float ly = clampf(f.quirkAnchorY - p * 68.0f, surfMinY, 186.0f);
                const float faceTurn = fastCos(theta) * dir;
                f.x = lx;
                f.y = ly;
                f.z = lz;
                f.zTarget = lz;
                f.facing = fabsf(faceTurn) > 0.08f ? faceTurn : (faceTurn >= 0.0f ? 0.08f : -0.08f);
                const float helixVz = -fastSin(theta);
                f.turnSide = (helixVz >= 0.0f) ? 1 : -1;
                f.yaw3D = atan2f(helixVz, faceTurn);
                f.bankRoll = clampf(dir * 0.16f, -0.20f, 0.20f);
                f.rollAngle = -0.34f * (f.facing >= 0.0f ? 1.0f : -1.0f);
                f.swimEffort = 0.85f;
                desired = fastCos(theta) * 24.0f * dir;
                targetY = ly;
                if (fmodf(p * 8.0f, 1.0f) < dt * 8.0f) {
                    spawnTrailDot(f.x - f.facing * 6.0f, f.y + 2.0f, -f.facing * 4.0f, -15.0f, 2);
                }
            } else if (f.quirk == FishQuirk::SideWaveDance) {
                // v29.0 Joyful front-glass puppy-wiggle dance with rosy cheeks & floating heart!
                const float dur = 1.85f;
                const float p = clampf((dur - (f.quirkUntil - time)) / dur, 0.0f, 1.0f);
                const float dir = f.trickStartDir >= 0.0f ? 1.0f : -1.0f;
                const float env = fastSin(p * 3.1415926f);
                const float wiggle = fastSin(p * 25.13274f); // 4 playful wiggles!
                const float lx = clampf(f.quirkAnchorX + wiggle * 7.5f * dir * env, 26.0f, float(W - 26));
                const float surfMinY = std::max(44.0f, waterSurfaceYAt(lx) + 16.0f);
                const float ly = clampf(f.quirkAnchorY + fastSin(p * 18.84956f) * 5.8f * env, surfMinY, 182.0f);
                f.x = lx;
                f.y = ly;
                f.zTarget = 0.90f;
                f.facing = dir;
                f.rollAngle = wiggle * 0.21f * env;
                f.swimEffort = 1.0f;
                f.phase += dt * 8.5f;
                desired = wiggle * 16.0f * dir;
                targetY = ly;
                if (!f.quirkMidFired && p >= 0.50f) {
                    f.quirkMidFired = true;
                    spawnHeart(f.x, std::max(30.0f, f.y - 16.0f));
                    spawnTrailDot(f.x + dir * 7.0f, f.y - 6.0f, dir * 3.0f, -16.0f, 2);
                }
            } else if (f.quirk == FishQuirk::TailSplash) {
                // v29.7 Playful surface-crest tail-flick splash crown + live waterline ripple + arc dive!
                const float dur = 1.80f;
                const float p = clampf((dur - (f.quirkUntil - time)) / dur, 0.0f, 1.0f);
                const float dir = f.trickStartDir >= 0.0f ? 1.0f : -1.0f;
                const float arc = fastSin(p * 3.1415926f);
                const float lx = clampf(f.quirkAnchorX + dir * (p - 0.5f) * 58.0f, 24.0f, float(W - 24));
                const float surfY = waterSurfaceYAt(lx);
                const float crestY = clampf(surfY + 7.0f, 28.0f, 126.0f);
                const float ly = clampf(f.quirkAnchorY + (crestY - f.quirkAnchorY) * arc, crestY, 186.0f);
                f.x = lx;
                f.y = ly;
                f.facing = dir;
                f.rollAngle = -dir * fastCos(p * 3.1415926f) * 0.58f;
                f.swimEffort = 0.95f;
                f.phase += dt * 7.2f;
                desired = dir * 32.0f;
                targetY = ly;
                if (!f.quirkMidFired && p >= 0.46f) {
                    f.quirkMidFired = true;
                    const float ry = std::max(12.0f, surfY);
                    spawnMiniRipple(lx, ry);
                    rippleX = lx;
                    rippleY = ry;
                    rippleTime = std::max(rippleTime, 0.42f);
                    sloshVelocity = clampf(sloshVelocity + dir * 13.0f, -54.0f, 54.0f);
                    spawnTrailDot(lx - dir * 8.0f, ry + 1.0f, -dir * 12.0f, -20.0f, 2);
                    spawnTrailDot(lx - dir * 4.0f, ry + 1.0f, -dir * 5.0f, -24.0f, 3);
                    spawnTrailDot(lx + dir * 2.0f, ry + 1.0f, dir * 8.0f, -18.0f, 2);
                    emitSoundAt(SoundEvent::SurfaceKiss, lx);
                }
            } else if (f.quirk == FishQuirk::AnemoneSnuggle) {
                // v29.7 Cozy clownfish / reef-fish cuddle dive into swaying pink sea anemone tentacles!
                const float dur = 2.55f;
                const float p = clampf((dur - (f.quirkUntil - time)) / dur, 0.0f, 1.0f);
                const float nest = clampf(fastSin(p * 3.1415926f) * 1.45f, 0.0f, 1.0f);
                const float dir = f.trickStartDir >= 0.0f ? 1.0f : -1.0f;
                const float wiggle = fastSin(p * 18.84956f) * 4.5f * nest;
                const float lx = clampf(anemoneX + wiggle, 24.0f, float(W - 24));
                const float ly = clampf(anemoneY - 12.0f - (1.0f - nest) * 26.0f + fastSin(time * 5.5f) * 1.6f, 136.0f, 212.0f);
                f.x = f.x + (lx - f.x) * std::min(1.0f, dt * 5.2f);
                f.y = f.y + (ly - f.y) * std::min(1.0f, dt * 5.2f);
                f.facing = dir;
                f.rollAngle = fastSin(p * 18.84956f) * 0.18f * nest;
                f.swimEffort = 0.45f;
                desired = wiggle * 3.0f;
                targetY = ly;
                if (nest > 0.72f) anemoneBounce = std::max(anemoneBounce, 0.32f);
                if (!f.quirkMidFired && p >= 0.50f) {
                    f.quirkMidFired = true;
                    anemoneBounce = std::max(anemoneBounce, 0.78f);
                    spawnHeart(f.x, std::max(34.0f, f.y - 14.0f));
                    spawnTrailDot(f.x - 4.0f, f.y - 8.0f, -3.0f, -15.0f, 1);
                    spawnTrailDot(f.x + 4.0f, f.y - 6.0f, 3.0f, -17.0f, 2);
                }
            } else if (f.quirk == FishQuirk::BellyFloat) {
                // Happy full-belly upside-down daydream float with rosy blush, '^ ^' eyes & cute burp bubble!
                const float dur = 2.10f;
                const float elapsed = clampf(dur - (f.quirkUntil - time), 0.0f, dur);
                const float fDir = f.facing >= 0.0f ? 1.0f : -1.0f;
                if (elapsed < 0.34f) {
                    const float t = elapsed / 0.34f;
                    f.rollAngle = fDir * 3.1415926f * (0.5f - 0.5f * fastCos(t * 3.1415926f));
                } else if (elapsed < 1.72f) {
                    f.rollAngle = fDir * 3.1415926f + fastSin(time * 3.6f) * 0.09f;
                    if (!f.quirkMidFired && elapsed >= 1.00f) {
                        f.quirkMidFired = true;
                        spawnTrailDot(f.x - fDir * 7.0f, f.y - 6.0f, 0.0f, -18.0f, 3);
                        spawnTrailDot(f.x - fDir * 3.0f, f.y - 9.0f, 3.0f, -21.0f, 2);
                        emitSoundAt(SoundEvent::CuteBurp, f.x);
                    }
                } else {
                    const float t = clampf((elapsed - 1.72f) / 0.38f, 0.0f, 1.0f);
                    f.rollAngle = fDir * 3.1415926f * (0.5f + 0.5f * fastCos(t * 3.1415926f));
                }
                desired = fDir * 3.5f;
                targetY = clampf(f.quirkAnchorY - 4.0f + fastSin(time * 2.5f) * 3.0f, 44.0f, 174.0f);
            } else if (f.quirk == FishQuirk::YawnStretch) {
                // Cute sleepy big 'O' yawn + cat-stretch elongation + slow rising yawn bubble!
                const float dur = 0.95f;
                const float pYawn = clampf((dur - (f.quirkUntil - time)) / dur, 0.0f, 1.0f);
                openMouthAim = true;
                f.eatOpen = std::max(f.eatOpen, 0.90f * fastSin(pYawn * 3.1415926f));
                if (!f.quirkMidFired && pYawn >= 0.48f) {
                    f.quirkMidFired = true;
                    const float bd = f.facing >= 0.0f ? 1.0f : -1.0f;
                    spawnTrailDot(f.x + bd * 11.0f, f.y - 2.0f, bd * 2.0f, -11.0f, 3);
                }
                desired = f.vx * 0.18f;
                targetY = f.y;
            } else if (f.quirk == FishQuirk::ChaseOwnBubble) {
                // Blows a personal bubble, spots it with starry eyes, then dashes to boop-pop it!
                const float dur = 2.25f;
                const float elapsed = clampf(dur - (f.quirkUntil - time), 0.0f, dur);
                f.quirkAnchorY -= 6.5f * dt;
                f.quirkAnchorX = clampf(f.quirkAnchorX + fastSin(time * 4.5f + i) * 5.0f * dt, 22.0f, float(W - 22));
                if (elapsed < 0.25f) {
                    desired = f.vx * 0.25f;
                    targetY = f.y;
                } else {
                    const float bdx = f.quirkAnchorX - f.x, bdy = f.quirkAnchorY - f.y;
                    desired = clampf(bdx * 3.2f, -64.0f, 64.0f);
                    f.vx += (desired - f.vx) * clampf(dt * 3.2f, 0.0f, 1.0f);
                    f.vy += (clampf(bdy * 2.8f, -44.0f, 44.0f) - f.vy) * clampf(dt * 3.5f, 0.0f, 1.0f);
                    targetY = clampf(f.quirkAnchorY, 38.0f, 186.0f);
                    if (bdx * bdx + bdy * bdy < 16.5f * 16.5f || f.quirkAnchorY <= 36.0f) {
                        spawnPopBurst(f.quirkAnchorX, f.quirkAnchorY, 1);
                        setFishMood(f, FishMood::Note, 1.5f);
                        f.reactionUntil = std::max(f.reactionUntil, time + 1.2f);
                        emitSoundAt(SoundEvent::BubblePop, f.quirkAnchorX);
                        f.quirk = FishQuirk::None;
                        f.quirkUntil = 0.0f;
                    }
                }
            } else if (f.quirk == FishQuirk::RingDive) {
                // v18.0 Joyful dolphin-like dart straight through a floating hollow Bubble Ring!
                const float rdx = f.quirkAnchorX - f.x, rdy = f.quirkAnchorY - f.y;
                if (!f.quirkMidFired) {
                    desired = clampf(rdx * 3.0f, -66.0f, 66.0f);
                    targetY = clampf(f.quirkAnchorY, 42.0f, 184.0f);
                    f.vy += (clampf(rdy * 2.8f, -42.0f, 42.0f) - f.vy) * clampf(dt * 4.0f, 0.0f, 1.0f);
                    if (rdx * rdx + rdy * rdy <= 15.0f * 15.0f) {
                        f.quirkMidFired = true;
                        ++ringDives;
                        ringDiveBannerUntil = time + 3.0f;
                        setFishMood(f, FishMood::Note, 1.8f);
                        f.reactionUntil = std::max(f.reactionUntil, time + 1.5f);
                        addAffection(f.species, 3);
                        spawnPopBurst(f.quirkAnchorX, f.quirkAnchorY, uint8_t(ringDives % 3u));
                        spawnHeart(f.quirkAnchorX, std::max(36.0f, f.quirkAnchorY - 12.0f));
                        emitSoundAt(SoundEvent::BubblePop, f.quirkAnchorX);
                    }
                } else {
                    // Graceful celebratory glide + joyful 360-deg flourish out the far side of the ring!
                    const float outDir = f.facing >= 0.0f ? 1.0f : -1.0f;
                    desired = outDir * 36.0f;
                    targetY = clampf(f.quirkAnchorY - 8.0f, 42.0f, 182.0f);
                    const float remOut = clampf(f.quirkUntil - time, 0.0f, 1.0f);
                    f.rollAngle = -outDir * (1.0f - remOut) * 6.2831853f;
                }
            } else if (f.quirk == FishQuirk::NoseKiss) {
                // v18.0 Two affectionate friends pause gently nose-to-nose sharing a warm double heart!
                desired = clampf((f.quirkAnchorX - f.x) * 1.2f, -14.0f, 14.0f);
                targetY = clampf(f.quirkAnchorY + fastSin(time * 4.5f) * 2.0f, 42.0f, 184.0f);
            } else if (f.quirk == FishQuirk::TrainFollow && f.buddyIndex >= 0 && f.buddyIndex < activeFishCount &&
                       fish[f.buddyIndex].activity == FishActivity::Swim) {
                // Conga-line follow-the-leader: juveniles tuck slightly closer (26px) behind the big fish's tail!
                const auto &ahead = fish[f.buddyIndex];
                const float aDir = ahead.facing >= 0.0f ? 1.0f : -1.0f;
                const float followGap = (speciesGrowth[f.species] < 20u) ? 26.0f : 34.0f;
                const float tx = clampf(ahead.x - aDir * followGap, 22.0f, float(W - 22));
                const float ty = clampf(ahead.y + fastSin(time * 3.4f + i) * 4.5f, 40.0f, 184.0f);
                desired = clampf((tx - f.x) * 2.2f + ahead.vx * 0.45f, -44.0f, 44.0f);
                targetY = ty;
            } else if (f.quirk == FishQuirk::TagRunner && f.buddyIndex >= 0 && f.buddyIndex < activeFishCount &&
                       fish[f.buddyIndex].activity == FishActivity::Swim) {
                // Playful Tag Runner: zips away weaving S-curves!
                const auto &chaser = fish[f.buddyIndex];
                const float fleeDir = (f.x >= chaser.x) ? 1.0f : -1.0f;
                const float edgeTurn = (f.x < 46.0f) ? 1.0f : (f.x > float(W - 46) ? -1.0f : fleeDir);
                desired = edgeTurn * 46.0f;
                targetY = clampf(108.0f + fastSin(time * 4.6f + i) * 44.0f, 42.0f, 178.0f);
            } else if (f.quirk == FishQuirk::TagChaser && f.buddyIndex >= 0 && f.buddyIndex < activeFishCount &&
                       fish[f.buddyIndex].activity == FishActivity::Swim) {
                // Playful Tag Chaser: darts after runner; on touch -> sparkle pop & swap roles!
                auto &runner = fish[f.buddyIndex];
                const float dx = runner.x - f.x, dy = runner.y - f.y;
                desired = clampf(dx * 2.6f, -58.0f, 58.0f);
                targetY = clampf(runner.y, 40.0f, 184.0f);
                if (!f.quirkMidFired && dx * dx + dy * dy < 23.0f * 23.0f) {
                    f.quirkMidFired = runner.quirkMidFired = true;
                    f.quirk = FishQuirk::TagRunner;
                    runner.quirk = FishQuirk::TagChaser;
                    spawnPopBurst((f.x + runner.x) * 0.5f, (f.y + runner.y) * 0.5f, 0);
                    setFishMood(f, FishMood::Note, 1.5f);
                    setFishMood(runner, FishMood::Surprised, 0.7f);
                    emitSoundAt(SoundEvent::SurfaceKiss, (f.x + runner.x) * 0.5f);
                }
            } else if (f.quirk == FishQuirk::Squabble && f.buddyIndex >= 0 && f.buddyIndex < activeFishCount &&
                       fish[f.buddyIndex].activity == FishActivity::Swim) {
                // Nose-to-nose territorial stand-off with comic clash spark!
                const auto &rival = fish[f.buddyIndex];
                desired = clampf((f.quirkAnchorX - f.x) * 2.2f, -24.0f, 24.0f);
                targetY = f.quirkAnchorY;
                const float lookDir = rival.x >= f.x ? 1.0f : -1.0f;
                f.facing += (lookDir - f.facing) * clampf(dt * 10.0f, 0.0f, 1.0f);
                if (!f.quirkMidFired && fabsf(f.x - f.quirkAnchorX) < 10.0f && fabsf(rival.x - rival.quirkAnchorX) < 10.0f) {
                    f.quirkMidFired = true;
                    if (i < f.buddyIndex) {
                        spawnPopBurst((f.x + rival.x) * 0.5f, (f.y + rival.y) * 0.5f - 4.0f, 2);
                        emitSoundAt(SoundEvent::HuffPout, (f.x + rival.x) * 0.5f);
                    }
                }
            } else if (f.quirk == FishQuirk::CrabTease) {
                // Curious fish swoops down to inspect Sand Crab -> Crab snaps both claws -> startled upward hop!
                const float dx = crabX - f.x, dy = (crabY - 34.0f) - f.y;
                if (!f.quirkMidFired) {
                    desired = clampf(dx * 1.8f, -34.0f, 34.0f);
                    targetY = clampf(crabY - 34.0f, 120.0f, 186.0f);
                    if (dx * dx + dy * dy < 24.0f * 24.0f) {
                        f.quirkMidFired = true;
                        crabWaveUntil = std::max(crabWaveUntil, time + 1.9f);
                        crabHop = 0.95f;
                        f.scareUntil = time + 0.85f;
                        f.cStartTimer = 0.14f;
                        f.cStartDir = dx >= 0.0f ? -1.0f : 1.0f;
                        f.vx = f.cStartDir * 40.0f;
                        f.vy = -44.0f;
                        setFishMood(f, FishMood::Surprised, 1.2f);
                        spawnTrailDot(crabX, crabY - 18.0f, 0.0f, -18.0f, 3);
                        emitSoundAt(SoundEvent::CrabShy, crabX);
                        f.quirkUntil = std::min(f.quirkUntil, time + 0.85f);
                    }
                } else {
                    desired = f.vx * 0.85f;
                    targetY = 90.0f;
                }
            } else if (f.quirk == FishQuirk::PlantWeave) {
                // Playful figure-S weave right through tall ribbon kelp making leaves dance!
                const float pW = clampf((2.4f - (f.quirkUntil - time)) / 2.4f, 0.0f, 1.0f);
                const float wx = clampf(f.quirkAnchorX + fastSin(pW * 9.4248f) * 26.0f, 22.0f, float(W - 22));
                const float wy = clampf(f.quirkAnchorY - fastSin(pW * 6.2832f) * 18.0f, 52.0f, 180.0f);
                desired = clampf((wx - f.x) * 2.5f, -44.0f, 44.0f);
                targetY = wy;
            } else if (f.quirk == FishQuirk::Sunbathe) {
                // Peaceful midday basking right inside a sunlit God Ray!
                desired = clampf((f.quirkAnchorX - f.x) * 0.85f, -12.0f, 12.0f);
                targetY = clampf(f.quirkAnchorY + fastSin(time * 1.4f + float(i)) * 4.0f, 52.0f, 126.0f);
            } else if (f.quirk == FishQuirk::BestieSwim && f.buddyIndex >= 0 && f.buddyIndex < activeFishCount) {
                const auto &pal = fish[f.buddyIndex];
                if (pal.activity == FishActivity::Swim) {
                    const float sideOff = (i < f.buddyIndex) ? -14.0f : 14.0f;
                    desired = clampf((pal.x + sideOff - f.x) * 1.3f + pal.vx * 0.5f, -34.0f, 34.0f);
                    targetY = clampf(pal.y + (i < f.buddyIndex ? -6.0f : 6.0f), 46.0f, 176.0f);
                }
            } else if (f.quirk == FishQuirk::BubbleElevator) {
                // Joyful buoyant updraft ride inside the shimmering Air Stone oxygen curtain!
                const float wobX = f.quirkAnchorX + fastSin(time * 5.2f + float(i)) * 6.5f;
                desired = clampf((wobX - f.x) * 2.2f, -26.0f, 26.0f);
                targetY = 64.0f;
                f.vy = clampf(f.vy - 42.0f * dt, -36.0f, 12.0f);
                if (f.y <= 82.0f && !f.quirkMidFired) {
                    f.quirkMidFired = true;
                    setFishMood(f, FishMood::Heart, 1.8f);
                    spawnTrailDot(f.x - 4.0f, f.y - 6.0f, -8.0f, -16.0f, 2);
                    spawnTrailDot(f.x + 4.0f, f.y - 8.0f, 8.0f, -18.0f, 3);
                }
            } else if (f.quirk == FishQuirk::ParadeSwim) {
                // Graceful synchronized single-file elliptical Hourly Chime Parade (even spacing, zero bunching!).
                const float rank = float(std::max<int8_t>(0, f.buddyIndex));
                const float pPhase = (7.2f - paradeTimer) * 0.88f - rank * 0.72f;
                const float px = 160.0f + fastSin(pPhase) * 110.0f;
                const float py = 108.0f + fastCos(pPhase) * 34.0f;
                desired = clampf((px - f.x) * 2.5f, -48.0f, 48.0f);
                targetY = clampf(py, 50.0f, 168.0f);
            }
            }();
            // Curious fish occasionally swim up under the floating Origami Paper Boat hull!
            if (boat.active && f.quirk == FishQuirk::None && i == 0 && fabsf(f.x - boat.x) < 95.0f && !quiet) {
                desired = clampf((boat.x - f.x) * 1.4f, -30.0f, 30.0f);
                targetY = 54.0f;
            }
            // Playful Keepy-Uppy Ball Chase: Beluga, Turtle, Goldfish, Clownfish, Tang, Guppy, Koi race to nose-boop!
            if (f.quirk == FishQuirk::None &&
                (f.species == 0 || f.species == 1 || f.species == 3 || f.species == 5 ||
                 f.species == 17 || f.species == 19 || f.species == 20)) {
                for (const auto &kb : bigBubbles) {
                    if (!kb.active || !kb.keepyBall) continue;
                    const float bdx = kb.x - f.x, bdy = kb.y - f.y;
                    if (bdx * bdx + bdy * bdy < 135.0f * 135.0f) {
                        desired = clampf(bdx * 2.3f, -54.0f, 54.0f);
                        targetY = clampf(kb.y + 4.0f, 38.0f, 186.0f);
                        break;
                    }
                }
            }
            // Protective 3-star parent zooms over to herd a mischievous wandering Baby Fish back home!
            for (const auto &bf : babies) {
                if (!bf.active || !bf.wandering || bf.parentIdx != i) continue;
                desired = clampf((bf.x - f.x) * 2.2f, -48.0f, 48.0f);
                targetY = clampf(bf.y - 6.0f, 42.0f, 184.0f);
                break;
            }
            if (f.quirk != FishQuirk::LoopRoll && f.quirk != FishQuirk::TailChase &&
                f.quirk != FishQuirk::BellyFloat && f.quirk != FishQuirk::HorizontalTwirl &&
                f.quirk != FishQuirk::FigureEight && f.quirk != FishQuirk::DolphinArc &&
                f.quirk != FishQuirk::SpyHop && f.quirk != FishQuirk::SpiralClimb &&
                f.quirk != FishQuirk::SideWaveDance && f.quirk != FishQuirk::TailSplash &&
                f.quirk != FishQuirk::AnemoneSnuggle &&
                fabsf(f.rollAngle) > 0.005f) {
                const float rDecay = dt * 6.5f;
                if (fabsf(f.rollAngle) <= rDecay) f.rollAngle = 0.0f;
                else f.rollAngle -= copysignf(rDecay, f.rollAngle);
            }
            // Starlight Jellyfish (14) dances gently toward rising big bubbles & pulses pastel glow!
            if (f.species == 14 && f.quirk == FishQuirk::None) {
                for (const auto &b : bigBubbles) {
                    if (!b.active) continue;
                    const float bdx = b.x - f.x, bdy = b.y - f.y;
                    if (bdx * bdx + bdy * bdy < 72.0f * 72.0f) {
                        desired = clampf(bdx * 0.8f, -18.0f, 18.0f);
                        targetY = clampf(b.y + 4.0f, 44.0f, 172.0f);
                        if (bdx * bdx + bdy * bdy < 18.0f * 18.0f && activeShockWaves() < 2) {
                            spawnShockWave(f.x, f.y, 34.0f, 0.72f, 2);
                            setFishMood(f, FishMood::Note, 1.3f);
                        }
                        break;
                    }
                }
            }
            // Dumbo Octopus (16) & Pearl Gourami (4) get extra excited when Pearl Clam opens!
            if ((f.species == 16 || f.species == 4) && time < clamOpenUntil && fabsf(f.x - clamX) < 110.0f) {
                desired = clampf((clamX - f.x) * 0.9f, -24.0f, 24.0f);
                targetY = clampf(clamY - 46.0f, 80.0f, 178.0f);
                if (f.species == 4 && fabsf(f.x - clamX) < 28.0f && f.mood != FishMood::Heart) {
                    setFishMood(f, FishMood::Heart, 1.6f);
                }
            }
            // Gentle Peacemaker Discus (9) drifts over to soothe scared or dizzy buddies!
            if (f.species == 9 && f.quirk == FishQuirk::None) {
                for (int j = 0; j < activeFishCount; ++j) {
                    if (j == i || fish[j].activity != FishActivity::Swim) continue;
                    if (fish[j].scareUntil <= time && fish[j].dizzyUntil <= time) continue;
                    const float dx = fish[j].x - f.x, dy = fish[j].y - f.y;
                    if (dx * dx + dy * dy < 66.0f * 66.0f) {
                        desired = clampf(dx * 1.0f, -22.0f, 22.0f);
                        targetY = fish[j].y;
                        if (dx * dx + dy * dy < 24.0f * 24.0f) {
                            fish[j].scareUntil = 0.0f;
                            setFishMood(fish[j], FishMood::Heart, 1.4f);
                            setFishMood(f, FishMood::Heart, 1.4f);
                            spawnShockWave(f.x, f.y, 32.0f, 0.65f, 1);
                        }
                        break;
                    }
                }
            }
            // Coral Puffer (13) grumpy mini-puff if another fish hovers right at the cave doorway!
            if (f.species == 13 && f.puff < 0.1f && fabsf(f.x - float(caveX - 24)) < 38.0f) {
                for (int j = 0; j < activeFishCount; ++j) {
                    if (j == i || fish[j].activity != FishActivity::Swim) continue;
                    const float dx = fish[j].x - float(caveX - 20), dy = fish[j].y - float(caveY - 8);
                    if (dx * dx + dy * dy < 24.0f * 24.0f) {
                        f.puffLevel = 1;
                        f.puff = 0.45f;
                        f.puffHold = 1.0f;
                        setFishMood(f, FishMood::Surprised, 1.0f);
                        break;
                    }
                }
            }
            // Playful Bubble Ring swim-through: any nearby fish darts joyfully through Beluga's ring with ♪ + heart!
            for (const auto &ring : bubbleRings) {
                if (!ring.active) continue;
                const float rdx = ring.x - f.x, rdy = ring.y - f.y;
                const float d2 = rdx * rdx + rdy * rdy;
                if (d2 < 68.0f * 68.0f && f.species != 20 && f.quirk == FishQuirk::None) {
                    desired = clampf(rdx * 1.5f, -42.0f, 42.0f);
                    targetY = ring.y;
                    if (d2 < 24.0f * 24.0f && f.mood != FishMood::Note) {
                        setFishMood(f, FishMood::Note, 1.8f);
                        f.reactionUntil = std::max(f.reactionUntil, time + 1.5f);
                        f.vx += (f.vx >= 0 ? 22.0f : -22.0f);
                        addAffection(f.species, 2);
                        spawnHeart(ring.x, std::max(28.0f, ring.y - 8.0f));
                        spawnPopBurst(ring.x, ring.y, 1);
                        emitSoundAt(SoundEvent::MusicNote3, ring.x);
                        if (f.quirk == FishQuirk::None && !isPuffer(f.species) && f.puffHold <= 0.0f) {
                            triggerFishTrick(FishQuirk::LoopRoll, i);
                        }
                    }
                    break;
                }
            }
            // v43.6 Octopus (#16) Camouflage Bystander Reaction: nearby idle fish pause & look around with '?'!
            if (f.species != 16 && f.quirk == FishQuirk::None && time >= f.scareUntil && f.mood == FishMood::None) {
                for (int oi = 0; oi < activeFishCount; ++oi) {
                    const auto &oct = fish[oi];
                    if (oct.species != 16 || oct.activity != FishActivity::Swim || time >= oct.camoUntil) continue;
                    const float odx = oct.x - f.x, ody = oct.y - f.y;
                    if (odx * odx + ody * ody < 68.0f * 68.0f) {
                        desired *= 0.28f;
                        setFishMood(f, FishMood::Question, 1.6f);
                        f.reactionUntil = std::max(f.reactionUntil, time + 0.9f);
                        break;
                    }
                }
            }
        }
        // Gentle wonder, photo-call, glass-peek, & social behavioral nuances:
        if (!target && disturbance <= .05f && !stirring) {
            bool handledSpecial = false;
            if (anyGlobalSpecial || time < f.glassPeekUntil || time < f.socialUntil) {
                handledSpecial = [&]() __attribute__((noinline)) -> bool {
                    if (time < f.glassPeekUntil) {
                        // v37.0 Curious Glass Peeker: glides near front-center glass (z=0.92), faces user +90 deg, hovers & sends a heart/bubble!
                        desired = clampf((f.quirkAnchorX - f.x) * 0.72f, -18.0f, 18.0f);
                        targetY = f.quirkAnchorY + fastSin(time * 2.2f + i) * 3.5f;
                        f.reactionUntil = std::max(f.reactionUntil, time + 0.35f);
                        const float peekRem = f.glassPeekUntil - time;
                        if (peekRem > 1.55f && peekRem <= 1.55f + dt * 1.5f) {
                            spawnHeart(f.x, f.y - 14.0f);
                            spawnTrailDot(f.x + (f.facing >= 0 ? 6.0f : -6.0f), f.y - 4.0f, 0.0f, -15.0f, 2);
                        }
                        return true;
                    } else if (breathingActive()) {
                        // Meditative 4-7-8 breath harmony: fish glide serenely and rise/fall softly with your breath!
                        const uint8_t ph = breathingPhase();
                        const float bp = breathingPhaseProgress();
                        const float breathLift = ph == 0 ? (-16.0f * bp) : ph == 1 ? -16.0f : (-16.0f * (1.0f - bp));
                        desired *= 0.42f;
                        targetY = clampf(targetY + breathLift, 46.0f, 184.0f);
                        return true;
                    } else if (laserActive()) {
                        // Cat-like laser-pointer frenzy chase!
                        const float ldx = laserX - f.x;
                        const float ldy = laserY - f.y;
                        if (ldx * ldx + ldy * ldy < 180.0f * 180.0f) {
                            desired = clampf(ldx * 2.2f, -52.0f, 52.0f);
                            targetY = clampf(laserY + fastSin(time * 5.0f + i) * 6.0f, 42.0f, 190.0f);
                        }
                        return true;
                    } else if (time < snowglobeUntil) {
                        // Dreamy zero-G snowglobe swirl: fish float in gentle wide arcs across the starry tank!
                        const float ang = time * 1.15f + float(i) * 1.12f;
                        const float goalX = clampf(160.0f + fastCos(ang) * 96.0f, 30.0f, float(W - 30));
                        const float goalY = clampf(118.0f + fastSin(ang * 1.25f) * 48.0f, 46.0f, 180.0f);
                        desired = clampf((goalX - f.x) * 0.95f, -28.0f, 28.0f);
                        targetY = goalY;
                        return true;
                    } else if (time < deskKnockUntil) {
                        // Knock-on-Desk hello: fish gently drift inward toward front-center glass to greet you!
                        const float ang = (float(i) - float(activeFishCount - 1) * 0.5f) * 0.52f;
                        const float goalX = clampf(160.0f + fastSin(ang) * 72.0f, 32.0f, float(W - 32));
                        const float goalY = clampf(118.0f + fastCos(ang) * 24.0f, 48.0f, 178.0f);
                        desired = clampf((goalX - f.x) * 0.92f, -24.0f, 24.0f);
                        targetY = goalY;
                        return true;
                    } else if (time < f.socialUntil && f.buddyIndex >= 0 && f.buddyIndex < activeFishCount &&
                        fish[f.buddyIndex].activity == FishActivity::Swim) {
                        // Buddy side-by-side swim after a friendly nose-boop!
                        const auto &buddy = fish[f.buddyIndex];
                        desired = clampf(buddy.vx * 0.85f + (buddy.x - f.x) * 0.45f, -26.0f, 26.0f);
                        targetY = clampf(buddy.y + (i < f.buddyIndex ? -7.0f : 7.0f), 42.0f, 184.0f);
                        return true;
                    } else if (wonder.type == WonderType::Whale && wonder.x > -135.0f && wonder.x < W + 135.0f) {
                        // Foreground fish pause in gentle awe, clear the middle viewport slightly, and gaze upward at the colossal whale!
                        desired *= 0.56f;
                        if (fabsf(f.x - 160.0f) < 62.0f) desired += (f.x < 160.0f ? -8.5f : 8.5f);
                        targetY = clampf(targetY - 10.0f, 44.0f, 185.0f);
                        if (f.mood == FishMood::None && fabsf(wonder.x - 160.0f) < 120.0f && (random() % 420) == 0) {
                            setFishMood(f, (i & 1) ? FishMood::Note : FishMood::Question, 2.0f);
                        }
                        return true;
                    } else if (wonder.type == WonderType::RainRainbow && wonder.stage == 0) {
                        // Curious fish drift slightly higher to watch the gentle raindrops on the surface!
                        targetY = clampf(targetY - 18.0f, 42.0f, 175.0f);
                        return true;
                    } else if (lantern.active && fabsf(f.x - lantern.x) < 105.0f && fabsf(f.y - lantern.y) < 78.0f) {
                        // Night fish gather gently around the cute glowing lanternfish bulb!
                        const float lDir = lantern.vx >= 0.0f ? 1.0f : -1.0f;
                        const float bx = lantern.x + lDir * 22.0f;
                        desired = clampf((bx - f.x) * 0.55f, -18.0f, 18.0f);
                        targetY = clampf(lantern.y + (i % 2 ? -10.0f : 10.0f), 48.0f, 178.0f);
                        if (f.mood == FishMood::None && (random() % 320) == 0) setFishMood(f, FishMood::Question, 1.8f);
                        return true;
                    } else if (time < clamOpenUntil && fabsf(f.x - clamX) < 82.0f && fabsf(f.y - (clamY - 40.0f)) < 75.0f) {
                        // Nearby curious fish drifts over to peek at the glowing open pearl clam!
                        desired = clampf((clamX - f.x) * 0.65f, -20.0f, 20.0f);
                        targetY = clampf(clamY - 44.0f, 80.0f, 182.0f);
                        return true;
                    } else if (hydratePrompt && i == hydrateFishIdx) {
                        // Beloved companion swims gently to front-center holding a cute mini water-cup reminder!
                        desired = clampf((160.0f - f.x) * 1.15f, -26.0f, 26.0f);
                        targetY = clampf(114.0f + fastSin(time * 2.2f) * 6.0f, 76.0f, 150.0f);
                        return true;
                    } else if (i == begAttentionIdx && time < begAttentionUntil) {
                        // Neglected beloved buddy gently swims to front-center glass seeking a tap or pet!
                        desired = clampf((160.0f - f.x) * 0.9f, -24.0f, 24.0f);
                        targetY = clampf(104.0f + fastSin(time * 2.4f) * 8.0f, 64.0f, 152.0f);
                        const float bt = time - float(int(time * (1.0f / 2.4f))) * 2.4f;
                        if (fabsf(f.x - 160.0f) < 22.0f && bt < dt) {
                            setFishMood(f, FishMood::Heart, 1.8f);
                            spawnTrailDot(f.x, f.y - 8.0f, 0.0f, -15.0f, 2);
                        }
                        return true;
                    } else if (glassMistActive() && (i == 0 || i == 1) && fabsf(f.x - mist[i].x) < 92.0f) {
                        // Curious fish peeks gently at unwiped corner mist!
                        desired = clampf((mist[i].x - f.x) * 0.55f, -18.0f, 18.0f);
                        targetY = clampf(mist[i].y + 4.0f, 52.0f, 168.0f);
                        if (fabsf(f.x - mist[i].x) < 26.0f && f.mood == FishMood::None) {
                            setFishMood(f, FishMood::Question, 1.8f);
                        }
                        return true;
                    }
                    return false;
                }();
            }
            if (!handledSpecial) {
                if (!anticipatingNow && f.hunger > 0.72f) {
                    // Hungry fish gather near the front-center glass peering expectantly at you!
                    const float begX = 126.0f + float(i % 4) * 24.0f;
                    const float begY = 110.0f + float(i % 2) * 22.0f;
                    desired = clampf((begX - f.x) * 0.65f, -18.0f, 18.0f);
                    targetY = begY;
                    const float ht = time + float(i) * 2.1f;
                    if (f.hunger >= 0.76f && f.mood == FishMood::None && (ht - float(int(ht * (1.0f / 9.5f))) * 9.5f) < dt) {
                        setFishMood(f, FishMood::Hungry, 2.3f);
                    }
                } else if (f.species == 20) {
                    // Playful smiling Beluga actively drifts over to boop rising big bubbles like balloons!
                    for (auto &b : bigBubbles) {
                        if (!b.active) continue;
                        const float bdx = b.x - f.x, bdy = b.y - f.y;
                        if (bdx * bdx + bdy * bdy < 92.0f * 92.0f) {
                            desired = clampf(bdx * 1.1f, -30.0f, 30.0f);
                            targetY = clampf(b.y + 6.0f, 44.0f, 182.0f);
                            if (bdx * bdx + bdy * bdy < 22.0f * 22.0f) {
                                b.y = std::max(38.0f, b.y - 12.0f);
                                f.reactionUntil = std::max(f.reactionUntil, time + 1.4f);
                            }
                            break;
                        }
                    }
                }
            }
            if (pomoRemaining > 0.0f) {
                // Calm companion pace during Pomodoro focus sessions.
                desired *= 0.82f;
            }
            // Finger-Circle Water Vortex (outlined noinline so atan2f/orbit code stays out of hot swim I-Cache!)
            if (vortexTimer > 0.25f && vortexStrength > 0.18f && f.puffHold <= 0.0f && time >= f.puffJetUntil) [&]() __attribute__((noinline)) {
                const float vdx = f.x - vortexCx, vdy = f.y - vortexCy;
                const float vDist2 = vdx * vdx + vdy * vdy;
                if (vDist2 < 145.0f * 145.0f) {
                    const float curAng = vDist2 > 4.0f ? atan2f(vdy, vdx) : float(i) * 1.05f;
                    const float leadAng = curAng + vortexDir * 0.58f;
                    const float orbRx = 32.0f + float(i % 3) * 14.0f;
                    const float orbRy = 20.0f + float(i % 3) * 8.0f;
                    const float tx = clampf(vortexCx + fastCos(leadAng) * orbRx, 24.0f, float(W - 24));
                    const float ty = clampf(vortexCy + fastSin(leadAng) * orbRy, 42.0f, 184.0f);
                    desired = clampf((tx - f.x) * 2.1f, -48.0f, 48.0f);
                    targetY = ty;
                    f.napPose = std::max(0.0f, f.napPose - dt * 5.0f);
                    if (f.mood != FishMood::Note && f.mood != FishMood::Heart) {
                        setFishMood(f, (i & 1) ? FishMood::Heart : FishMood::Note, 1.8f);
                    }
                    if (!vortexRewarded) {
                        addAffection(f.species, 2);
                    }
                }
            }();
            if (vortexTimer > 0.25f && i == activeFishCount - 1) vortexRewarded = true;
            // Species-Specific Cozy Nap Poses & True Nighttime Sleeping Ecosystem!
            const bool nightSleep = (quiet || isLateNightAwake()) && !vortexActive() && !stirring;
            const bool wantNap = (time >= f.glassPeekUntil && !vortexActive() &&
                                  (time < f.fullUntil || nightSleep ||
                                   (f.mood == FishMood::Sleep && time < f.moodUntil)));
            const float napGoal = wantNap ? 1.0f : 0.0f;
            f.napPose += (napGoal - f.napPose) * clampf(dt * 1.4f, 0.0f, 1.0f);
            if (f.napPose > 0.25f && f.quirk == FishQuirk::None) [&]() __attribute__((noinline)) {
                if (f.species == 10 && nightSleep) {
                    // Seahorse curls its prehensile tail right onto the nearest seagrass blade stem and drifts asleep!
                    const int gp = fabsf(f.x - grassX[0]) < fabsf(f.x - grassX[1]) ? 0 : 1;
                    const float stemX = clampf(float(grassX[gp]) + (gp ? -5.0f : 7.0f), 26.0f, float(W - 26));
                    desired = clampf((stemX - f.x) * 1.35f, -10.0f, 10.0f);
                    targetY = clampf(grassY[gp] - 28.0f, 128.0f, 168.0f) + fastSin(f.breathePhase * 0.7f) * 1.6f;
                } else if (f.species == 17) {
                    if (nightSleep) {
                        // Baby Green Sea Turtle settles peacefully onto an open foreground sand clearing (clear of grass clumps!), half-tucked & snoozing!
                        float sandX = 116.0f;
                        float bestClear = -1.0f;
                        for (float cand : {114.0f, 128.0f, 168.0f, 98.0f}) {
                            const float clr = std::min(std::min(fabsf(cand - float(grassX[0])), fabsf(cand - float(grassX[1]))),
                                                       std::min(fabsf(cand - anemoneX) + 8.0f, fabsf(cand - clamX) + 6.0f));
                            if (clr > bestClear) { bestClear = clr; sandX = cand; }
                        }
                        const float dxSand = sandX - f.x;
                        const float settle = fabsf(dxSand) < 10.0f ? (1.0f - 0.78f * f.napPose) : 1.0f;
                        desired = clampf(dxSand * 0.75f, -15.0f, 15.0f) * settle;
                        targetY = 191.0f + fastSin(f.breathePhase * 0.65f) * 1.1f;
                    } else {
                        // Daytime full food-coma: hovers dreamily above nearest seagrass clump!
                        const int gp = fabsf(f.x - grassX[0]) < fabsf(f.x - grassX[1]) ? 0 : 1;
                        desired = clampf((float(grassX[gp]) - f.x) * 0.35f, -10.0f, 10.0f);
                        targetY = clampf(grassY[gp] - 32.0f, 134.0f, 174.0f);
                    }
                } else if (isPuffer(f.species) && nightSleep && f.puff < 0.08f) {
                    // Puffers drift down close to the cozy warm sand floor, gently bobbing & breathing asleep!
                    desired *= (1.0f - 0.84f * f.napPose);
                    targetY = 186.0f + float(i % 3) * 2.5f + fastSin(f.breathePhase * 0.68f) * 2.0f;
                } else if (f.species == 3 && nightSleep) {
                    // Clownfish snuggles gently down into its Coral Anemone swaying with the soft tentacles!
                    desired = clampf((anemoneX - f.x) * 0.75f, -12.0f, 12.0f);
                    targetY = clampf(anemoneY - 17.0f, 152.0f, 192.0f) + fastSin(ambientTime * 1.4f) * 1.8f;
                } else if (f.species == 16) {
                    // Coral Baby Octopus settles gently in the open sandy clearing beside the clam, curling into a cozy coral mushroom!
                    const float side = (clamX > 142.0f) ? -22.0f : 24.0f;
                    const float restX = clampf(clamX + side, 94.0f, 168.0f);
                    desired = clampf((restX - f.x) * 0.45f, -11.0f, 11.0f) * (1.0f - 0.65f * f.napPose);
                    targetY = 185.0f;
                } else if (f.species == 21) {
                    // Ice Leafy Seadragon drifts gently nose-up beside a ribbon kelp leaf like camouflage!
                    const int wp = fabsf(f.x - waterPlantX[0]) < fabsf(f.x - waterPlantX[1]) ? 0 : 1;
                    desired = clampf((float(waterPlantX[wp]) - f.x) * 0.32f, -9.0f, 9.0f);
                    targetY = clampf(waterPlantY[wp] - 58.0f, 92.0f, 152.0f);
                } else if (f.species == 0 || f.species == 2 || f.species == 19) {
                    // Goldfish / Betta / Koi hovers calmly near plants gently fluttering its pectoral fins!
                    desired *= (1.0f - 0.55f * f.napPose);
                }
            }();
        } else {
            f.napPose = std::max(0.0f, f.napPose - dt * 3.5f);
        }
        if (f.puffHold > 0 && f.puffLevel < 2) {
            desired = f.vx * .14f;
            targetY = f.y;
        } else if (time < f.puffJetUntil) {
            desired = f.vx;
            targetY = f.y - 6.0f;
        }
        // Rising big play bubbles gently lift and tickle passing fish!
        for (const auto &b : bigBubbles) {
            if (!b.active) continue;
            const float bdx = f.x - b.x, bdy = f.y - b.y;
            if (bdx * bdx + bdy * bdy < 20.0f * 20.0f) {
                f.vy -= 26.0f * dt;
                f.phase += 4.5f * dt;
            }
        }
        const float yield = target ? .36f : 1.0f;
        desired += tiltX * (target ? 22 : 54) + sloshVelocity * .14f
                 + clampf(avoidX[i], -21, 21) * yield;
        if (f.x < 33 && desired < 0) desired = 16 + i;
        if (f.x > 287 && desired > 0) desired = -16 - i;
        // Propulsion-coupled tail effort (burst-and-glide cadence + energetic chase/turn kicks!).
        const float accelDemand = clampf(fabsf(desired - f.vx) / 34.0f, 0.0f, 1.0f);
        const float speedNorm = clampf(fabsf(f.vx) / 40.0f, 0.0f, 1.0f);
        const float goalEffort = clampf(
            0.16f + 0.42f * accelDemand + 0.30f * speedNorm + gaitEffortBoost + (target ? 0.26f : 0.0f) +
            (f.reactionUntil > time ? 0.34f : 0.0f) + fabsf(f.turnWhip) * 0.42f - f.napPose * 0.14f,
            0.06f, 1.0f);
        f.swimEffort += (goalEffort - f.swimEffort) * clampf(dt * 5.2f, 0.0f, 1.0f);
        const float paceBoost = 0.72f + 1.16f * f.swimEffort;
        f.phase += dt * ((2.45f + i * .12f) * paceBoost * (1.0f - .34f * quietBlend) + disturbance * 8.0f);

        // Smooth velocity-lagged trailing inertia for flowing silk veils, leafy fronds & tentacles!
        const float faceSign = f.facing >= 0.0f ? 1.0f : -1.0f;
        const float dragTarget = clampf((f.vx * faceSign) / 34.0f - ((desired - f.vx) * faceSign) * 0.014f, -0.48f, 1.0f);
        f.finDrag += (dragTarget - f.finDrag) * clampf(dt * 3.6f, 0.0f, 1.0f);

        // Occasional calm water-sip mouth flicker (+ tiny micro-bubble) when hovering peacefully!
        if (!target && f.swimEffort < 0.36f && time >= f.chewUntil && time >= f.sipUntil && (random() % 420) == 0) {
            f.sipUntil = time + 0.26f;
            if ((random() % 3) == 0) {
                spawnTrailDot(f.x + faceSign * 11.0f, f.y - 1.0f, faceSign * 2.0f, -13.0f, 1);
            }
        }

        f.vx += (desired - f.vx) * clampf(dt * (1.5f + disturbance * 4), 0, 1);
        f.vy += (clampf((targetY - f.y) * .8f + clampf(avoidY[i], -28, 28) * yield, -36, 36) - f.vy) * clampf(dt * 2, 0, 1);
        // v40.0 Natural 3D Perspective Speed Parallax: near-glass fish glide visibly faster than deep-tank fish!
        const float depthSpeed = fishDepthSpeedMul(f.z);
        f.x = clampf(f.x + f.vx * depthSpeed * dt, 18, 302);
        // v29.5 True 3D depth-aware water surface ceiling: far-back fish swim freely up into high back water
        // while near-glass fish stay cleanly below the lowered front glass waterline when tilted backward!
        const float ceilSurfY = (surfaceOpenAmount() > 0.02f) ? waterSurfaceYAtDepth(f.x, f.z) : waterSurfaceYAt(f.x);
        const float minFishY = std::max(35.0f, ceilSurfY + 12.0f);
        f.y = clampf(f.y + f.vy * depthSpeed * dt, minFishY, 195.0f);
        if (f.y <= minFishY + 0.5f && f.vy < 0.0f) f.vy *= -0.35f;
        // v10.0 High-speed tail wake micro-bubbles & v25.0 low-skim golden sand tail puffs!
        if ((f.vx * f.vx + f.vy * f.vy) > 46.0f * 46.0f) {
            v10Rng = v10Rng * 1664525u + 1013904223u;
            if (((v10Rng >> 16) % 11u) == 0u) {
                spawnTrailDot(f.x - faceSign * 10.0f, f.y + 1.0f, -faceSign * 5.0f, -15.0f, 1);
            }
        }
        if (f.y > 178.0f && fabsf(f.vx) > 26.0f) {
            v13Rng = v13Rng * 1664525u + 1013904223u;
            if (((v13Rng >> 16) % 9u) == 0u) {
                spawnSandPuff(f.x - faceSign * 10.0f, 224.0f, -faceSign * 13.0f, -13.0f);
            }
        }
        if (f.species < TotalSpeciesCount && affection[f.species] >= 100u) {
            v10Rng = v10Rng * 1664525u + 1013904223u;
            if (((v10Rng >> 16) % 72u) == 0u) {
                spawnPetal(f.x - faceSign * 4.0f, f.y - 2.0f, -faceSign * 3.0f, -10.0f, 1);
            }
        }

        // Smooth 3D Z-depth roaming (0.0=far behind kelp/cave, 0.5=mid, 1.0=right up against front glass)!
        const bool holdShowcaseZ = (f.quirk == FishQuirk::GoldfishSpin || f.quirk == FishQuirk::GuppyWaltz ||
                                    f.quirk == FishQuirk::TerritorialFlare || f.quirk == FishQuirk::AngelGlide ||
                                    f.quirk == FishQuirk::SeahorseTwirl || f.quirk == FishQuirk::JellyPulse ||
                                    f.quirk == FishQuirk::AxolotlStroll || f.quirk == FishQuirk::BoxfishHover ||
                                    f.quirk == FishQuirk::KoiZen || f.quirk == FishQuirk::BelugaRingBow ||
                                    f.quirk == FishQuirk::DiscusParade || f.quirk == FishQuirk::GouramiExplore ||
                                    f.quirk == FishQuirk::OctoJetPeek || f.quirk == FishQuirk::TurtleTuck ||
                                    f.quirk == FishQuirk::AngelHeart || f.quirk == FishQuirk::NeonFlash ||
                                    (isPuffer(f.species) && f.puff > 0.22f));
        if (time < f.glassPeekUntil || time < f.petBlissUntil || f.quirk == FishQuirk::HeadPet ||
            f.quirk == FishQuirk::BellyTickle) {
            f.zTarget = (time < f.glassPeekUntil) ? 0.92f : 0.96f;
        } else if (f.quirk == FishQuirk::PlantWeave) {
            // Threads playfully IN FRONT of and BEHIND the tall ribbon kelp in true 3D!
            f.zTarget = 0.36f + 0.30f * fastSin(time * 3.8f + i);
        } else if (f.quirk == FishQuirk::ClownAnemone || f.quirk == FishQuirk::CrabTease) {
            f.zTarget = 0.85f;
        } else if (f.quirk == FishQuirk::TrainFollow && f.buddyIndex >= 0 && f.buddyIndex < activeFishCount) {
            f.zTarget = fish[f.buddyIndex].z;
        } else if (f.quirk == FishQuirk::Squabble) {
            f.zTarget = 0.62f;
        } else if (holdShowcaseZ) {
            // Preserve the active 3D tap-showcase or puffed foreground approach target!
        } else if (target) {
            // v40.0 Converge cleanly onto the pellet's real 3D Z-depth plane!
            f.zTarget = clampf(target->depthZ(), 0.24f, 0.90f);
        } else {
            f.nextZChange -= dt;
            if (f.nextZChange <= 0.0f) {
                f.nextZChange = 4.5f + float(random() % 6);
                const float rawZ = 0.14f + float(random() % 79) * 0.01f; // [0.14..0.92]
                // 3-star besties slightly favor visiting closer to the front glass; shy species explore deeper!
                const float starBias = (stars >= 3 ? 0.10f : 0.0f) - (profile.startle >= 0.78f ? 0.08f : 0.0f);
                f.zTarget = clampf(rawZ + starBias, 0.10f, 0.94f);
            }
        }
        const float zRate = (time < f.glassPeekUntil || holdShowcaseZ || f.quirk == FishQuirk::PlantWeave || f.quirk == FishQuirk::HeadPet) ? 2.6f : 1.45f;
        const float prevZ = f.z;
        f.z = clampf(f.z + (f.zTarget - f.z) * std::min(1.0f, dt * zRate), 0.0f, 1.0f);
        const float rawZVel = (dt > 0.001f) ? clampf((f.z - prevZ) / dt, -1.2f, 1.2f) : 0.0f;
        f.zVel += (rawZVel - f.zVel) * std::min(1.0f, dt * 6.5f);

        // v25.0 Spring-Damped Foliage Physics + Brushed-Leaf Oxygen Micro-Bubbles!
        if (fabsf(f.vx) > 4.0f) {
            for (int gp = 0; gp < GrassCount; ++gp) {
                if (fabsf(f.x - float(grassX[gp])) < 28.0f && f.y > grassY[gp] - 46.0f) {
                    grassFishBrushVel[gp] = clampf(grassFishBrushVel[gp] + f.vx * dt * 11.5f, -52.0f, 52.0f);
                    grassFishBrush[gp] = clampf(grassFishBrush[gp] + f.vx * dt * 0.95f, -13.0f, 13.0f);
                    if (fabsf(f.vx) > 22.0f) {
                        v13Rng = v13Rng * 1664525u + 1013904223u;
                        if (((v13Rng >> 16) % 18u) == 0u) {
                            spawnTrailDot(float(grassX[gp]) + f.vx * 0.12f, grassY[gp] - 24.0f, f.vx * 0.14f, -15.0f, 1);
                        }
                    }
                }
                if (fabsf(f.x - float(waterPlantX[gp])) < 22.0f && f.y > waterPlantY[gp] - 96.0f) {
                    waterPlantFishBrushVel[gp] = clampf(waterPlantFishBrushVel[gp] + f.vx * dt * 12.5f, -56.0f, 56.0f);
                    waterPlantFishBrush[gp] = clampf(waterPlantFishBrush[gp] + f.vx * dt * 1.05f, -15.0f, 15.0f);
                    if (fabsf(f.vx) > 22.0f) {
                        v13Rng = v13Rng * 1664525u + 1013904223u;
                        if (((v13Rng >> 16) % 20u) == 0u) {
                            spawnTrailDot(float(waterPlantX[gp]) + f.vx * 0.10f, f.y - 6.0f, f.vx * 0.12f, -16.0f, 1);
                        }
                    }
                }
            }
            if (fabsf(f.x - anemoneX) < 24.0f && f.y > anemoneY - 38.0f) {
                anemoneFishBrushVel = clampf(anemoneFishBrushVel + f.vx * dt * 9.5f, -36.0f, 36.0f);
                anemoneFishBrush = clampf(anemoneFishBrush + f.vx * dt * 0.85f, -7.5f, 7.5f);
            }
        }

        if (time < f.fullUntil && foodAvailable) {
            // Cute full-fish refusal: gently nudges passing pellet aside with a happy burp bubble & '♪'!
            for (auto &pel : food) {
                if (!pel.active || time < pel.nudgeCooldown) continue;
                const float ndx = pel.x - f.x, ndy = pel.y - f.y;
                if (ndx * ndx + ndy * ndy < 20.0f * 20.0f) {
                    const float pushDir = ndx >= 0.0f ? 1.0f : -1.0f;
                    pel.drift += pushDir * 16.0f;
                    pel.x = clampf(pel.x + pushDir * 3.0f, 18.0f, float(W - 18));
                    pel.nudgeCooldown = time + 1.8f;
                    const float bd = f.facing >= 0.0f ? 1.0f : -1.0f;
                    spawnTrailDot(f.x + bd * 9.0f, f.y - 2.0f, bd * 4.0f, -16.0f, 2);
                    if (f.mood == FishMood::None) setFishMood(f, FishMood::Note, 1.4f);
                    break;
                }
            }
        }
        // Smooth velocity-coupled pitch tilt (points nose eagerly toward pellet on feeding approach!).
        const bool isGlide = (f.species == 17 || f.species == 20 || f.species == 21);
        const bool isHover = (f.species == 18);
        const bool isUpright = (f.species == 10 || f.species == 16);
        float goalPitch = 0.0f;
        if (!isUpright) {
            if (f.species == 14) {
                goalPitch = clampf(f.vy * 0.0045f, -0.10f, 0.10f);
            } else if (isHover) {
                goalPitch = fastSin(f.phase * 0.9f) * 0.05f + eatPitchBias * 0.5f;
            } else {
                // Species 20 (Beluga) uses phase-locked gaitPitchBias from computeBelugaSwimKinematics -> ZERO beat-frequency fighting!
                const float glidePitchWave = (f.species == 17)
                    ? (computeTurtleFlightKinematics(f.phase, f.quirk == FishQuirk::TurtleTuck, f.napPose).bodyLift * 0.055f)
                    : ((f.species == 21) ? fastSin(f.phase * 0.52f) * 0.048f : 0.0f);
                const float vyPitchGain = (f.species == 20) ? 0.0080f : (isGlide ? 0.0095f : 0.0076f);
                goalPitch = clampf(f.vy * vyPitchGain + eatPitchBias + gaitPitchBias, -0.24f, 0.24f)
                          + glidePitchWave;
            }
            // Ice Leafy Seadragon tilts gracefully nose-up like drifting camouflage kelp when resting!
            if (f.species == 21 && f.napPose > 0.05f) {
                goalPitch += -0.18f * f.napPose + fastSin(f.breathePhase * 0.65f) * 0.04f * f.napPose;
            } else if (f.species == 10 && f.napPose > 0.05f) {
                // Seahorse nods its tiny head gently downward while curled asleep on seagrass!
                goalPitch += 0.13f * f.napPose + fastSin(f.breathePhase * 0.7f) * 0.03f * f.napPose;
            }
        }
        f.smoothPitch += (goalPitch - f.smoothPitch) * clampf(dt * 7.5f, 0.0f, 1.0f);

        // v29.0 5 Plush 3-Star Hat Living Personalities (Santa, Pirate, Sprout, Pink Bow, Royal Crown)!
        if (!quiet && f.activity == FishActivity::Swim && affectionStars(f.species) >= 3) {
            const uint8_t hStyle = speciesHat(f.species);
            const bool isSanta = (hStyle == 5u) || (hStyle == 0u && currentHoliday() == HolidayKind::Christmas);
            if (isSanta) {
                if ((random() % 210u) == 0u) {
                    const float bd = f.facing >= 0.0f ? 1.0f : -1.0f;
                    spawnTrailDot(f.x - bd * 5.0f, std::max(30.0f, f.y - 12.0f), -bd * 3.0f, -11.0f, 1);
                }
            } else if (hStyle == 2u) {
                // Pirate Hat: slows curiously over Sunken Treasure Chest with golden hat glint & '?'/'♪'!
                if (propEnabled(PropChest) && fabsf(f.x - chestX) < 34.0f && f.y > 128.0f) {
                    f.vx *= (1.0f - clampf(dt * 1.6f, 0.0f, 0.35f));
                    f.crownGlintUntil = std::max(f.crownGlintUntil, time + 0.85f);
                    if (f.mood == FishMood::None && (random() % 90u) == 0u) {
                        setFishMood(f, (random() & 1u) ? FishMood::Question : FishMood::Note, 1.5f);
                        spawnTrailDot(chestX, chestY - 12.0f, 0.0f, -16.0f, 2);
                    }
                }
            } else if (hStyle == 3u) {
                // Sprout: blesses nearby swaying foreground seagrass beds with gentle vitality & leaf bubble!
                for (unsigned gp = 0; gp < GrassPatchCount; ++gp) {
                    if (fabsf(f.x - float(grassX[gp])) < 28.0f && f.y > 120.0f) {
                        if (plantEco[gp].growth < 0.86f) {
                            plantEco[gp].growth = std::min(0.86f, plantEco[gp].growth + 0.012f * dt);
                        }
                        if ((random() % 175u) == 0u) {
                            spawnTrailDot(f.x, std::max(34.0f, f.y - 11.0f), 0.0f, -14.0f, 1);
                        }
                        break;
                    }
                }
            } else if (hStyle == 1u) {
                // Pink Bow: extra delicate sparkle bubbles during tricks or affectionate petting!
                if ((f.quirk != FishQuirk::None || time < f.petBlissUntil) && (random() % 95u) == 0u) {
                    spawnTrailDot(f.x, std::max(32.0f, f.y - 10.0f), (f.facing >= 0.0f ? -3.0f : 3.0f), -16.0f, 1);
                }
            } else if (hStyle == 0u) {
                // Royal Crown: subtle regal golden glint shimmer!
                if ((random() % 420u) == 0u) {
                    f.crownGlintUntil = std::max(f.crownGlintUntil, time + 1.0f);
                }
            }
        }

        // Graceful 2.5D S-curve turnaround (~0.28s) with anti-jitter hysteresis + caudal tail-whip lag!
        // v40.0 Factor showcaseYaw so 3D tap showcase turns & glass peeks sync f.facing = fastCos(f.yaw3D) cleanly
        // (preventing drawFish()'s legacy facing-vs-yaw mismatch fallback from snapping +90 deg/3/4 turns back to 0 deg!).
        const bool showcaseYaw = (isPuffer(f.species) && f.puff > 0.22f) ||
                                 f.quirk == FishQuirk::BoxfishHover ||
                                 (f.quirk == FishQuirk::AxolotlStroll && f.z > 0.72f) ||
                                 f.quirk == FishQuirk::TerritorialFlare ||
                                 f.quirk == FishQuirk::OctoJetPeek ||
                                 f.quirk == FishQuirk::BelugaRingBow ||
                                 f.quirk == FishQuirk::GouramiExplore ||
                                 f.quirk == FishQuirk::DiscusParade ||
                                 f.quirk == FishQuirk::TurtleTuck ||
                                 time < f.glassPeekUntil ||
                                 time < f.petBlissUntil ||
                                 f.quirk == FishQuirk::HeadPet ||
                                 f.quirk == FishQuirk::BellyTickle ||
                                 f.quirk == FishQuirk::SeahorseCling;
        const bool lockFacing = showcaseYaw ||
                                f.quirk == FishQuirk::LoopRoll || f.quirk == FishQuirk::TailChase ||
                                f.quirk == FishQuirk::BellyFloat || f.quirk == FishQuirk::HorizontalTwirl ||
                                f.quirk == FishQuirk::FigureEight || f.quirk == FishQuirk::DolphinArc ||
                                f.quirk == FishQuirk::SpyHop || f.quirk == FishQuirk::SpiralClimb ||
                                f.quirk == FishQuirk::SideWaveDance || f.quirk == FishQuirk::TailSplash ||
                                f.quirk == FishQuirk::AnemoneSnuggle || f.quirk == FishQuirk::GoldfishSpin ||
                                f.quirk == FishQuirk::GuppyWaltz || f.quirk == FishQuirk::AngelGlide ||
                                f.quirk == FishQuirk::SeahorseTwirl || f.quirk == FishQuirk::KoiZen ||
                                f.quirk == FishQuirk::AngelHeart;
        const bool wantTurn = !lockFacing && (fabsf(f.vx) > 3.2f || (target && fabsf(target->x - f.x) > 6.0f && fabsf(f.vx) > 1.2f));
        if (wantTurn) {
            const float prevFacing = f.facing;
            const float targetFace = f.vx >= 0.0f ? 1.0f : -1.0f;
            if (fabsf(prevFacing) > 0.88f && (prevFacing * targetFace < 0.0f)) {
                // v30.0 Pick coherent 3D turn arc direction (+1 = toward front glass showing 3/4 face, -1 = toward back)
                v13Rng = v13Rng * 1664525u + 1013904223u;
                f.turnSide = (f.z < 0.35f) ? 1 : (f.z > 0.82f ? -1 : ((((v13Rng >> 16) % 5u) < 3u) ? 1 : -1));
            }
            const float stepFace = dt * (f.species == 20 ? 3.8f : 7.2f);
            if (f.facing < targetFace) f.facing = std::min(targetFace, f.facing + stepFace);
            else if (f.facing > targetFace) f.facing = std::max(targetFace, f.facing - stepFace);
            // Mid-turn crossover: inject elastic tail-whip follow-through + 3D diagonal depth arc + exit tail-kick bubble!
            if ((prevFacing < 0.0f && f.facing >= 0.0f) || (prevFacing > 0.0f && f.facing <= 0.0f)) {
                f.turnWhip = targetFace * (f.species == 20 ? 0.58f : 1.0f);
                f.phase += (f.species == 20 ? 0.30f : 0.85f);
                f.swimEffort = std::max(f.swimEffort, f.species == 20 ? 0.52f : 0.72f);
                if (f.quirk == FishQuirk::None && !target && time >= f.glassPeekUntil) {
                    // v29.9/v30.0 Graceful 3D diagonal depth sweep matched to turnSide (isolated v13Rng!)
                    v13Rng = v13Rng * 1664525u + 1013904223u;
                    const float zDelta = 0.24f + float((v13Rng >> 16) % 24u) * 0.01f;
                    const bool goCloser = (f.z < 0.35f) ? true : (f.z > 0.80f ? false : (f.turnSide > 0));
                    f.zTarget = clampf(f.z + (goCloser ? zDelta : -zDelta), 0.10f, 0.94f);
                }
                if (fabsf(desired) > 18.0f && (random() % 2 == 0)) {
                    spawnTrailDot(f.x - targetFace * 11.0f, f.y + 1.0f, -targetFace * 8.0f, -10.0f, 1);
                }
            }
        } else if (!lockFacing && fabsf(f.facing) < 0.99f) {
            // Finish any half-completed turn or post-+90 deg showcase exit cleanly instead of freezing sideways.
            const float finishDir = (fabsf(f.facing) > 0.02f) ? (f.facing >= 0.0f ? 1.0f : -1.0f)
                                                              : (f.vx >= 0.0f ? 1.0f : -1.0f);
            const float finishRate = dt * (f.species == 20 ? 4.2f : 7.2f);
            f.facing = finishDir > 0.0f ? std::min(1.0f, f.facing + finishRate) : std::max(-1.0f, f.facing - finishRate);
        }
        // v36.0/v40.0 Continuous 360-deg 3D heading yaw3D + subtle turn-banking roll + species tap showcase turns!
        {
            const bool directOrbitYaw = (f.quirk == FishQuirk::HorizontalTwirl ||
                                         f.quirk == FishQuirk::SpiralClimb ||
                                         f.quirk == FishQuirk::FigureEight ||
                                         f.quirk == FishQuirk::GoldfishSpin ||
                                         f.quirk == FishQuirk::GuppyWaltz ||
                                         f.quirk == FishQuirk::AngelGlide ||
                                         f.quirk == FishQuirk::SeahorseTwirl ||
                                         f.quirk == FishQuirk::KoiZen ||
                                         f.quirk == FishQuirk::AngelHeart);
            if (!directOrbitYaw) {
                constexpr float Pi = 3.1415926f;
                float goalYaw = f.yaw3D;
                const float absF = fabsf(f.facing);
                if (isPuffer(f.species) && f.puff > 0.22f) {
                    // Puffed Puffers swing their goofy round cheeks right toward the front glass (+90 deg)!
                    goalYaw = 1.5708f + fastSin(time * 6.0f + float(i)) * 0.18f;
                } else if (f.quirk == FishQuirk::BoxfishHover) {
                    // Boxfish hovers nose-on at the front glass puckering kiss bubbles!
                    goalYaw = 1.5708f + fastSin(time * 4.5f) * 0.16f;
                } else if (f.quirk == FishQuirk::AxolotlStroll && f.z > 0.72f) {
                    // Sakura Axolotl smiles straight toward the viewer fluttering pink gills!
                    goalYaw = 1.5708f + fastSin(time * 3.2f) * 0.20f;
                } else if (f.quirk == FishQuirk::TerritorialFlare) {
                    // #2 Betta & #11 Lionfish flare proudly 3/4-front toward viewer!
                    const float flareA = (f.species == 2) ? 1.05f : 0.96f;
                    goalYaw = (f.trickStartDir >= 0.0f) ? flareA : (Pi - flareA);
                } else if (f.quirk == FishQuirk::OctoJetPeek) {
                    // #16 Octopus holds cute 3/4-front eye contact while jet-hopping backward!
                    goalYaw = (f.trickStartDir >= 0.0f) ? 1.15f : (Pi - 1.15f);
                } else if (f.quirk == FishQuirk::BelugaRingBow || f.quirk == FishQuirk::GouramiExplore ||
                           f.quirk == FishQuirk::DiscusParade || f.quirk == FishQuirk::TurtleTuck) {
                    // Affectionate 3/4-front showcase presentation toward the user!
                    goalYaw = (f.trickStartDir >= 0.0f) ? 0.92f : (Pi - 0.92f);
                } else if (time < f.glassPeekUntil) {
                    // v37.0 Smoothly turn straight toward the user (+90 deg) when hovered at front glass, with gentle curious sway!
                    const bool arrivedPeek = (fabsf(f.x - f.quirkAnchorX) < 18.0f && f.z > 0.76f);
                    goalYaw = arrivedPeek
                        ? (1.5708f + fastSin(time * 2.0f + float(i)) * 0.14f)
                        : ((f.vx >= 0.0f) ? 1.18f : 1.96f);
                } else if (time < f.petBlissUntil || f.quirk == FishQuirk::HeadPet || f.quirk == FishQuirk::BellyTickle) {
                    goalYaw = (f.facing >= 0.0f) ? 1.05f : 2.09f; // Affectionate 3/4 front cheek-lean toward user's finger!
                } else if (f.quirk == FishQuirk::SeahorseCling) {
                    goalYaw = (f.facing >= 0.0f) ? 0.45f : 2.69f; // Gentle front-3/4 view of curly tail beside foliage!
                } else if (absF < 0.96f) {
                    const float arcYaw = acosf(clampf(f.facing, -1.0f, 1.0f)); // 0 (right) -> pi/2 (front) -> pi (left)
                    goalYaw = (f.turnSide >= 0) ? arcYaw : -arcYaw;
                } else {
                    const float vz3D = clampf(f.zVel * 26.0f, -20.0f, 20.0f);
                    if (fabsf(vz3D) < 0.05f) {
                        goalYaw = (f.facing >= 0.0f) ? 0.0f : Pi;
                    } else {
                        const float vxRef = (f.facing >= 0.0f) ? std::max(12.0f, fabsf(f.vx)) : -std::max(12.0f, fabsf(f.vx));
                        goalYaw = atan2f(vz3D, vxRef);
                    }
                }
                float dYaw = goalYaw - f.yaw3D;
                while (dYaw > Pi) dYaw -= 2.0f * Pi;
                while (dYaw < -Pi) dYaw += 2.0f * Pi;
                const float yawRate = (f.species == 20)
                    ? (showcaseYaw ? 6.5f : (absF < 0.96f ? 5.0f : 3.8f))
                    : (showcaseYaw ? 8.5f : (absF < 0.96f ? 9.5f : 5.2f));
                const float yawStep = std::min(1.0f, dt * yawRate);
                f.yaw3D += dYaw * yawStep;
                while (f.yaw3D > Pi) f.yaw3D -= 2.0f * Pi;
                while (f.yaw3D < -Pi) f.yaw3D += 2.0f * Pi;
                if (showcaseYaw) {
                    f.facing = fastCos(f.yaw3D);
                    f.turnSide = (fastSin(f.yaw3D) >= 0.0f) ? 1 : -1;
                }
                float goalBank = clampf(dYaw * 0.22f, -0.20f, 0.20f);
                if (f.species == 14 && f.activity == FishActivity::Swim && !showcaseYaw) {
                    // Real jellyfish dome leans gracefully INTO its swim/pulse axis, then rights softly on recovery!
                    const JellyPulseKinematics jkB = computeJellyPulseKinematics(
                        f.phase, (time < f.reactionUntil ? 1.0f : 0.0f), f.napPose);
                    goalBank = clampf(f.vx * (0.0110f + 0.0095f * jkB.powerSurge) * (1.0f - f.napPose * 0.78f), -0.42f, 0.42f);
                } else if (f.species == 16 && f.activity == FishActivity::Swim && !showcaseYaw) {
                    // Real baby octopus leans pear-mantle gently into its siphon-jet surge while 8 sinuous arms stream behind!
                    const OctoSwimKinematics okB = computeOctoSwimKinematics(
                        f.phase, (time < f.reactionUntil ? 1.0f : 0.0f), f.napPose);
                    goalBank = clampf(f.vx * (0.0092f + 0.0105f * okB.powerSurge) * (1.0f - f.napPose * 0.85f), -0.36f, 0.36f);
                }
                f.bankRoll += (goalBank - f.bankRoll) * std::min(1.0f, dt * 6.0f);
            }
        }
        // Subtle lively micro-wake bubble when sprinting eagerly (+ glowing Blue Tears starlight trail at night!).
        if (f.swimEffort > 0.80f && !quiet && (random() % 45) == 0) {
            const float tailDir = f.facing >= 0.0f ? -1.0f : 1.0f;
            spawnTrailDot(f.x + tailDir * 13.0f, f.y + float(int(random() % 5) - 2), tailDir * 5.0f, -9.0f, 1);
        }
        if (blueTearsActive() && (f.swimEffort > 0.38f || fabsf(f.turnWhip) > 0.22f || disturbance > 0.18f) && (random() % 7) == 0) {
            const float tailDir = f.facing >= 0.0f ? -1.0f : 1.0f;
            spawnBioGlow(f.x + tailDir * 12.0f, f.y + float(int(random() % 7) - 3), tailDir * 6.0f, -3.0f);
        }
    }
    // Tank-wide gentle bedtime nudge (past 23:00 with bright curtain pulled open!) + idle beg-for-pets!
    if (isLateNightAwake()) {
        lateNightYawnTimer -= dt;
        if (lateNightYawnTimer <= 0.0f) {
            lateNightYawnTimer = 8.5f + float(random() % 5);
            for (int k = 0; k < activeFishCount; ++k) {
                const int idx = (int(random()) + k) % activeFishCount;
                if (fish[idx].activity == FishActivity::Swim && fish[idx].mood == FishMood::None) {
                    setFishMood(fish[idx], FishMood::Sleep, 2.8f);
                    spawnTrailDot(fish[idx].x, fish[idx].y - 6.0f, 0.0f, -12.0f, 2);
                    break;
                }
            }
        }
    }
    if (!quiet && !foodAvailable) {
        idleAttentionTimer += dt;
        if (idleAttentionTimer >= 420.0f && begAttentionIdx < 0) {
            int bestIdx = -1;
            int bestScore = -1;
            for (int i = 0; i < activeFishCount; ++i) {
                if (fish[i].activity != FishActivity::Swim) continue;
                int sc = int(affection[fish[i].species]);
                if (fish[i].species == 0 || fish[i].species == 3 || fish[i].species == 20) sc += 25;
                if (sc > bestScore) { bestScore = sc; bestIdx = i; }
            }
            if (bestIdx >= 0) {
                begAttentionIdx = int8_t(bestIdx);
                begAttentionUntil = time + 12.0f;
                setFishMood(fish[bestIdx], FishMood::Heart, 2.2f);
            }
            idleAttentionTimer = 240.0f;
        }
        if (begAttentionIdx >= 0 && time >= begAttentionUntil) begAttentionIdx = -1;
    }
    stepHydrateTimer(dt);
}
void Scene::stepAlarmAndSunrise(float dt) {
    // 2.6. Gentle Bedside Sunrise Wake-Up Alarm scheduler & escalating dawn glow!
    if (alarmEnabled && clockMin >= 0) {
        const uint32_t todayCode = calDate.valid() ? calDate.code() : 1u;
        const int targetMin = alarmMinutesOfDay();
        const bool dismissedToday = (alarmDismissDay == todayCode && alarmDismissMin == targetMin);
        const int minsUntil = (targetMin - clockMin + 1440) % 1440;
        if (dismissedToday) {
            sunriseGlow = std::max(0.0f, sunriseGlow - dt * 0.6f);
        } else if (minsUntil == 0) {
            if (!alarmRinging) triggerAlarmNow();
        } else if (minsUntil >= 1 && minsUntil <= 3) {
            // Smooth 3-minute pre-sunrise golden dawn glow before alarm rings!
            const float targetGlow = clampf(float(4 - minsUntil) * 0.28f, 0.22f, 0.86f);
            sunriseGlow += (targetGlow - sunriseGlow) * std::min(1.0f, dt * 1.2f);
            for (int i = 0; i < activeFishCount; ++i) {
                if (fish[i].activity == FishActivity::Hidden) {
                    fish[i].wakeTime = std::min(fish[i].wakeTime, time + 1.5f + float(i) * 0.6f);
                }
            }
        } else if (!alarmRinging) {
            sunriseGlow = std::max(0.0f, sunriseGlow - dt * 0.5f);
        }
    }
    if (alarmRinging) {
        alarmRingElapsed += dt;
        sunriseGlow = 1.0f;
        if (alarmRingElapsed >= 120.0f) {
            dismissAlarm(); // Auto-silence safely after 2 min if nobody is home
        } else if (alarmRingElapsed >= alarmChimeNext) {
            emitSound(SoundEvent::SunriseAlarm);
            alarmChimeNext = alarmRingElapsed + 3.4f;
        }
    }
}
void Scene::stepFocusAndBreakTimers(float dt) {
    // Aquarium Pomodoro focus timer countdown & festive pearl/bubble celebration on completion!
    if (pomoRemaining > 0.0f) [&]() __attribute__((noinline)) {
        pomoRemaining -= dt;
        if (pomoRemaining <= 0.0f) {
            pomoRemaining = 0.0f;
            pomoTotal = 0.0f;
            if (pomoIsShort) {
                pomoIsShort = false;
                activePomoMinutes = 0;
                shortDoneUntil = time + 4.8f;
                emitSound(SoundEvent::ChimeBell);
                for (int i = 0; i < 5; ++i) {
                    spawnBigBubble(52.0f + i * 54.0f, 186.0f - (i % 2) * 14.0f, 6.0f, uint8_t(i % 3));
                }
            } else {
                const uint8_t doneMins = activePomoMinutes > 0 ? activePomoMinutes : 25u;
                pomoDoneUntil = time + 5.5f;
                ++focusSessions;
                totalFocusMinutes += doneMins;
                recordFocusDayMinutes(doneMins);
                activePomoMinutes = 0;
                restoreFocusImmersion();
                if (calDate.valid()) {
                    const uint32_t dc = calDate.code();
                    if (todayFocusDate != dc) { todayFocusDate = dc; todayFocusCount = 0; }
                }
                if (todayFocusCount < 99) ++todayFocusCount;
                statsDirty = true;
                completeDailyGoal(DailyFocusOrClam);
                checkMilestoneBadges();
                clamOpenUntil = std::max(clamOpenUntil, time + 12.0f);
                clamBounce = 1.0f;
                emitSound(SoundEvent::PomodoroDone);
                for (int i = 0; i < 6; ++i) {
                    spawnBigBubble(46.0f + i * 44.0f, 190.0f - (i % 2) * 18.0f, 6.4f, uint8_t(i % 3));
                }
                for (int i = 0; i < activeFishCount; ++i) {
                    auto &f = fish[i];
                    if (f.activity == FishActivity::Swim) {
                        f.reactionUntil = std::max(f.reactionUntil, time + 2.4f);
                        addAffection(f.species, 5);
                        spawnHeart(f.x, f.y - 14.0f);
                    }
                }
                if (doneMins >= 15u) {
                    dropFairyTreat(160.0f, 44.0f);
                    for (int k = 0; k < 10; ++k) {
                        const float ang = float(k) * 0.6283f;
                        spawnPetal(160.0f + fastCos(ang) * 28.0f, 102.0f + fastSin(ang) * 16.0f,
                                   fastCos(ang) * 18.0f, fastSin(ang) * 12.0f - 10.0f, uint8_t(k & 1));
                    }
                    spawnShockWave(92.0f, 102.0f, 46.0f, 0.90f, 1);
                    spawnShockWave(160.0f, 84.0f, 56.0f, 1.00f, 1);
                    spawnShockWave(228.0f, 102.0f, 46.0f, 0.90f, 1);
                    focusRewardBannerUntil = time + 5.2f;
                    if (wonder.type != WonderType::Bottle) spawnWonder(WonderType::Bottle);
                    pomoBreakTotal = 300.0f;
                    pomoBreakRemaining = 300.0f;
                }
            }
        }
    }();
    else if (pomoBreakRemaining > 0.0f) {
        pomoBreakRemaining -= dt;
        if (pomoBreakRemaining <= 0.0f) {
            pomoBreakRemaining = 0.0f;
            pomoBreakTotal = 0.0f;
            breakDoneUntil = time + 4.8f;
            emitSound(SoundEvent::ChimeBell);
            for (int i = 0; i < 5; ++i) {
                spawnBigBubble(52.0f + float(i) * 54.0f, 186.0f - float(i % 2) * 14.0f, 5.8f, uint8_t(i % 3));
            }
        }
    }
}
void Scene::stepHydrateTimer(float dt) {
    // Gentle desk-companion hydrate / stretch reminder timer (configurable 45m / 60m in Settings).
    if (hydrateIntervalMin > 0 && !quiet) {
        if (!hydratePrompt) {
            hydrateElapsed += dt;
            if (hydrateElapsed >= float(hydrateIntervalMin) * 60.0f) {
                triggerHydrateReminder();
            }
        } else {
            hydratePromptAge += dt;
            if (hydratePromptAge >= 90.0f || hydrateFishIdx < 0 || hydrateFishIdx >= activeFishCount) {
                hydratePrompt = false;
                hydrateFishIdx = -1;
                hydrateElapsed = 0.0f;
            }
        }
    }
}
void Scene::stepBackgroundOnly(float dt) {
    // Lightweight timer-only tick used while fullscreen Underwater Park obscures the tank.
    if (!isfinite(dt) || dt <= 0.0f) return;
    dt = clampf(dt, 0.0f, 0.1f);
    if (time >= 86400.0f) rebaseTimeClock(86400.0f);
    time += dt;
    stepAlarmAndSunrise(dt);
    stepFocusAndBreakTimers(dt);
    stepHydrateTimer(dt);
}
void Scene::stepWonder(float dt) {
    // Hidden night summon cue: gentle sustained water stirring invites the little mermaid!
    if ((quiet || daylight < 0.35f) && wonder.type == WonderType::None && time >= mermaidCooldown) {
        if (stirring) {
            nightStirAccum += dt;
            if (nightStirAccum >= 2.2f) {
                nightStirAccum = 0.0f;
                spawnWonder(WonderType::Mermaid);
                return;
            }
        } else {
            nightStirAccum = std::max(0.0f, nightStirAccum - dt * 0.6f);
        }
    } else {
        nightStirAccum = 0.0f;
    }

    if (wonder.type == WonderType::None) {
        const float rainPace = liveWeather == WeatherKind::Rain ? 4.0f : 1.0f;
        if (nextRainIn > 0.0f) nextRainIn = std::max(0.0f, nextRainIn - dt * rainPace);
        nextWonderIn -= dt;
        const bool isNight = quiet || daylight < 0.35f;
        if (!isNight && nextRainIn <= 0.0f) {
            spawnWonder(WonderType::RainRainbow);
            return;
        }
        if (nextWonderIn > 0.0f) return;
        WonderType picked = WonderType::None;
        for (int tries = 0; tries < 5; ++tries) {
            const uint32_t r = random() % 100;
            if (isNight) {
                if (r < 34 && time >= mermaidCooldown) picked = WonderType::Mermaid;
                else if (r < 62) picked = WonderType::MoonJellies;
                else if (r < 86) picked = WonderType::BlueTears; // Nighttime bioluminescent ocean wave!
                else picked = WonderType::Whale;
            } else {
                if (r < 30) picked = WonderType::Whale;
                else if (r < 58) picked = WonderType::Manta;
                else if (r < 86) picked = WonderType::Bottle;
                else picked = WonderType::Submarine; // extra rare cozy easter egg!
            }
            if (picked != lastWonder) break;
        }
        if (picked != WonderType::None) spawnWonder(picked);
        else nextWonderIn = 45.0f;
        return;
    }

    wonder.elapsed += dt;
    wonder.stageTime += dt;
    const auto finishWonder = [&]() {
        wonder.type = WonderType::None;
        nextWonderIn = 120.0f + float(random() % 120); // 2-4 min natural pacing
    };

    switch (wonder.type) {
        case WonderType::Whale:
            wonder.x += wonder.vx * dt;
            wonder.y = wonder.baseY + fastSin(wonder.elapsed * 0.36f) * 8.5f;
            if (!wonder.cuePlayed && wonder.elapsed >= 2.2f) {
                wonder.cuePlayed = true;
                emitSound(SoundEvent::WhaleSong);
            }
            if ((wonder.dir > 0 && wonder.x > W + 210.0f) ||
                (wonder.dir < 0 && wonder.x < -210.0f) ||
                wonder.elapsed >= wonder.duration) {
                finishWonder();
            }
            break;
        case WonderType::Manta:
            wonder.x += wonder.vx * dt;
            wonder.y = wonder.baseY + fastSin(wonder.elapsed * 0.82f) * 14.0f;
            if (!wonder.cuePlayed && wonder.elapsed >= 1.4f) {
                wonder.cuePlayed = true;
                emitSound(SoundEvent::WonderManta);
            }
            if ((wonder.dir > 0 && wonder.x > W + 150.0f) ||
                (wonder.dir < 0 && wonder.x < -150.0f) ||
                wonder.elapsed >= wonder.duration) {
                finishWonder();
            }
            break;
        case WonderType::Submarine:
            wonder.x += wonder.vx * dt;
            wonder.y = wonder.baseY + fastSin(wonder.elapsed * (wonder.stage ? 2.2f : 1.4f)) * 4.0f;
            if (!wonder.cuePlayed && wonder.elapsed >= 1.6f) {
                wonder.cuePlayed = true;
                emitSound(SoundEvent::WonderSub);
            }
            wonder.auxTimer -= dt;
            if (wonder.auxTimer <= 0.0f) {
                wonder.auxTimer = wonder.stage ? 0.12f : 0.24f;
                const float tailX = wonder.x - wonder.dir * 23.0f;
                spawnTrailDot(tailX, wonder.y + 3.0f, -wonder.dir * (wonder.stage ? 15.0f : 9.0f), -12.0f, 3);
            }
            if ((wonder.dir > 0 && wonder.x > W + 52.0f) ||
                (wonder.dir < 0 && wonder.x < -52.0f) ||
                wonder.elapsed >= wonder.duration) {
                finishWonder();
            }
            break;
        case WonderType::Mermaid: {
            const float targetX = wonder.dir > 0 ? 78.0f : float(W - 78);
            if (wonder.stage == 0) { // Approach gracefully
                const float diff = targetX - wonder.x;
                wonder.x += clampf(diff * 1.5f, -38.0f, 38.0f) * dt;
                wonder.y = wonder.baseY + fastSin(wonder.elapsed * 2.0f) * 5.0f;
                if (fabsf(diff) < 4.0f || wonder.stageTime >= 2.8f) {
                    wonder.stage = 1;
                    wonder.stageTime = 0.0f;
                }
            } else if (wonder.stage == 1) { // Curiously peeking near glass!
                wonder.y = wonder.baseY + fastSin(wonder.elapsed * 1.8f) * 4.5f;
                wonder.auxTimer -= dt;
                if (wonder.auxTimer <= 0.0f) {
                    wonder.auxTimer = 0.75f;
                    spawnTrailDot(wonder.x + wonder.dir * 12.0f, wonder.y - 12.0f, 0.0f, -10.0f, 2);
                }
                if (wonder.stageTime >= 7.5f) {
                    wonder.stage = 2; // gentle farewell swim
                    wonder.stageTime = 0.0f;
                }
            } else if (wonder.stage == 2) { // Happy kiss & graceful exit
                // Briefly linger 0.75s to enjoy the blown hearts, then swim away!
                if (wonder.stageTime > 0.75f) {
                    wonder.x -= wonder.dir * 42.0f * dt;
                    wonder.y = wonder.baseY - (wonder.stageTime - 0.75f) * 7.0f + fastSin(wonder.elapsed * 3.0f) * 3.5f;
                    wonder.auxTimer -= dt;
                    if (wonder.auxTimer <= 0.0f) {
                        wonder.auxTimer = 0.16f;
                        spawnTrailDot(wonder.x + wonder.dir * 16.0f, wonder.y + 4.0f, 0.0f, -9.0f, 2);
                    }
                } else {
                    wonder.y = wonder.baseY - fastSin(wonder.stageTime * 4.2f) * 4.0f;
                }
                if (wonder.x < -46.0f || wonder.x > W + 46.0f || wonder.stageTime >= 4.2f) {
                    finishWonder();
                }
            } else { // stage == 3: startled by shake -> swift dive back!
                wonder.x -= wonder.dir * 96.0f * dt;
                wonder.y += 16.0f * dt;
                if (wonder.x < -46.0f || wonder.x > W + 46.0f || wonder.stageTime >= 2.0f) {
                    finishWonder();
                }
            }
            break;
        }
        case WonderType::MoonJellies:
            if (wonder.elapsed >= wonder.duration) finishWonder();
            break;
        case WonderType::BlueTears:
            wonder.auxTimer -= dt;
            if (wonder.auxTimer <= 0.0f) {
                wonder.auxTimer = 0.24f;
                const float bx = 18.0f + float(random() % (W - 36));
                spawnBioGlow(bx, 31.0f + float(random() % 8), float(int(random() % 11) - 5), 5.0f + float(random() % 7));
            }
            if (disturbance > 0.22f && (random() % 2) == 0) {
                spawnBioGlow(24.0f + float(random() % (W - 48)), 42.0f + float(random() % 120),
                             float(int(random() % 25) - 12), -6.0f);
            }
            if (wonder.elapsed >= wonder.duration) finishWonder();
            break;
        case WonderType::Bottle:
            // Drift gently down from surface, sway lazily, then float softly away if untouched.
            if (wonder.elapsed < 19.0f) {
                if (wonder.y < 152.0f) wonder.y += 14.0f * dt;
                wonder.x = clampf(wonder.baseY + fastSin(wonder.elapsed * 1.45f) * 14.0f + tiltX * 22.0f, 34.0f, float(W - 34));
            } else {
                wonder.y -= 18.0f * dt;
                wonder.x += fastSin(wonder.elapsed * 2.0f) * 8.0f * dt;
            }
            if (wonder.elapsed >= wonder.duration || (wonder.elapsed >= 19.0f && wonder.y < 14.0f)) {
                finishWonder();
            }
            break;
        case WonderType::RainRainbow:
            if (wonder.stage == 0 && wonder.elapsed >= 24.0f) {
                wonder.stage = 1; // Rain clears -> warm golden sunbeam & pastel underwater rainbow!
                wonder.stageTime = 0.0f;
            }
            if (wonder.elapsed >= wonder.duration) finishWonder();
            break;
        default:
            finishWonder();
            break;
    }
}

void Scene::stepSocialTheater(float dt) {
    if (socialCooldown > 0.0f) socialCooldown = std::max(0.0f, socialCooldown - dt);
    if (dramaCooldown > 0.0f) dramaCooldown = std::max(0.0f, dramaCooldown - dt);
    if (juvenileFollowCooldown > 0.0f) juvenileFollowCooldown = std::max(0.0f, juvenileFollowCooldown - dt);
    if (pufferBumpCooldown > 0.0f) pufferBumpCooldown = std::max(0.0f, pufferBumpCooldown - dt);
    if (disturbance > 0.1f) return;

    // 1. Two puffers accidentally bumping -> adorable mutual double-puff bounce!
    if (pufferBumpCooldown <= 0.0f) {
        for (int i = 0; i < activeFishCount && pufferBumpCooldown <= 0.0f; ++i) {
            auto &a = fish[i];
            if (a.activity != FishActivity::Swim || !isPuffer(a.species) || a.puff > 0.15f || a.puffHold > 0.0f) continue;
            for (int j = i + 1; j < activeFishCount; ++j) {
                auto &b = fish[j];
                if (b.activity != FishActivity::Swim || !isPuffer(b.species) || b.puff > 0.15f || b.puffHold > 0.0f) continue;
                const float dx = b.x - a.x, dy = b.y - a.y;
                if (dx * dx + dy * dy < 26.0f * 26.0f) {
                    const float push = dx >= 0.0f ? 1.0f : -1.0f;
                    a.puffLevel = b.puffLevel = 1;
                    a.puff = b.puff = 0.28f;
                    a.puffHold = b.puffHold = 2.4f;
                    a.scareUntil = b.scareUntil = time + 1.5f;
                    a.reactionUntil = b.reactionUntil = time + 2.2f;
                    setFishMood(a, FishMood::Surprised, 1.5f);
                    setFishMood(b, FishMood::Surprised, 1.5f);
                    a.vx = -push * 34.0f;
                    b.vx = push * 34.0f;
                    a.vy = b.vy = -9.0f;
                    spawnTrailDot((a.x + b.x) * 0.5f, (a.y + b.y) * 0.5f, 0.0f, -16.0f, 3);
                    emitSoundAt(SoundEvent::PufferPuff, (a.x + b.x) * 0.5f);
                    ++socialMoments;
                    pufferBumpCooldown = 14.0f;
                    break;
                }
            }
        }
    }

    // 2. Friendly fish nose-boop -> shared mini-heart + buddy side-by-side swim!
    if (socialCooldown <= 0.0f) {
        for (int i = 0; i < activeFishCount && socialCooldown <= 0.0f; ++i) {
            auto &a = fish[i];
            if (a.activity != FishActivity::Swim || isPuffer(a.species) || time < a.socialUntil || time < a.camoUntil) continue;
            for (int j = i + 1; j < activeFishCount; ++j) {
                auto &b = fish[j];
                if (b.activity != FishActivity::Swim || isPuffer(b.species) || time < b.socialUntil || time < b.camoUntil) continue;
                const bool bonded = affectionStars(a.species) >= 1 || affectionStars(b.species) >= 1 || time > 25.0f;
                if (!bonded) continue;
                const float dx = b.x - a.x, dy = b.y - a.y;
                if (dx * dx + dy * dy < 30.0f * 30.0f && fabsf(dy) < 16.0f) {
                    a.buddyIndex = static_cast<int8_t>(j);
                    b.buddyIndex = static_cast<int8_t>(i);
                    a.socialUntil = b.socialUntil = time + 3.4f;
                    a.reactionUntil = std::max(a.reactionUntil, time + 1.6f);
                    b.reactionUntil = std::max(b.reactionUntil, time + 1.6f);
                    spawnHeart((a.x + b.x) * 0.5f, std::min(a.y, b.y) - 10.0f);
                    addAffection(a.species, 2);
                    addAffection(b.species, 2);
                    ++socialMoments;
                    socialCooldown = 16.0f + float(random() % 10);
                    break;
                }
            }
        }
    }

    // 3. Proud Betta / Lionfish territorial flare startles timid Golden Puffer or nudges Neon Tetra!
    if (pufferBumpCooldown <= 0.0f) {
        for (int i = 0; i < activeFishCount && pufferBumpCooldown <= 0.0f; ++i) {
            auto &proud = fish[i];
            if (proud.activity != FishActivity::Swim || (proud.species != 2 && proud.species != 11)) continue;
            for (int j = 0; j < activeFishCount; ++j) {
                if (j == i) continue;
                auto &timid = fish[j];
                if (timid.activity != FishActivity::Swim) continue;
                if (timid.species != 12 && timid.species != 7) continue;
                const float dx = timid.x - proud.x, dy = timid.y - proud.y;
                if (dx * dx + dy * dy < 38.0f * 38.0f) {
                    proud.quirk = FishQuirk::TerritorialFlare;
                    proud.quirkUntil = time + 1.6f;
                    proud.reactionUntil = std::max(proud.reactionUntil, time + 1.6f);
                    const float push = dx >= 0.0f ? 1.0f : -1.0f;
                    if (timid.species == 12 && timid.puff < 0.2f) {
                        timid.puffLevel = 1;
                        timid.puff = 0.28f;
                        timid.puffHold = 2.0f;
                        timid.vx = push * 30.0f;
                        setFishMood(timid, FishMood::Surprised, 1.5f);
                        emitSoundAt(SoundEvent::PufferPuff, timid.x);
                    } else if (timid.species == 7) {
                        timid.vx = push * 52.0f;
                        setFishMood(timid, FishMood::Surprised, 1.1f);
                    }
                    ++socialMoments;
                    pufferBumpCooldown = 12.0f;
                    break;
                }
            }
        }
    }

    // 4. Periodic Multi-Fish Comedy Theater (Conga Train / Tag Chase / Squabble / Crab Tease / Plant Weave)!
    if (dramaCooldown <= 0.0f && !quiet && !stirring && !vortexActive()) {
        bool busy = false;
        for (int i = 0; i < activeFishCount; ++i) {
            const auto q = fish[i].quirk;
            if (q == FishQuirk::TrainFollow || q == FishQuirk::TagRunner || q == FishQuirk::TagChaser ||
                q == FishQuirk::Squabble || q == FishQuirk::CrabTease) {
                busy = true;
                break;
            }
        }
        if (!busy) {
            if (juvenileFollowCooldown <= 0.0f && triggerJuvenileSchooling()) {
                juvenileFollowCooldown = 28.0f + float(random() % 16);
                dramaCooldown = std::max(dramaCooldown, 14.0f);
            } else {
            const uint32_t roll = random() % 5;
            if (roll == 0) {
                triggerSocialDrama(0); // Conga-line train
            } else if (roll == 1) {
                triggerSocialDrama(1); // Tag chase
            } else if (roll == 2) {
                // Territorial face-off squabble when 2 proud/puffer species are in the tank
                int proudA = -1, proudB = -1;
                for (int i = 0; i < activeFishCount; ++i) {
                    if (fish[i].activity != FishActivity::Swim || fish[i].puffHold > 0.0f) continue;
                    const uint8_t sp = fish[i].species;
                    if (sp == 2 || sp == 11 || isPuffer(sp)) {
                        if (proudA < 0) proudA = i;
                        else { proudB = i; break; }
                    }
                }
                if (proudA >= 0 && proudB >= 0) {
                    auto &a = fish[proudA], &b = fish[proudB];
                    a.quirk = b.quirk = FishQuirk::Squabble;
                    a.quirkUntil = b.quirkUntil = time + 1.55f;
                    a.buddyIndex = static_cast<int8_t>(proudB);
                    b.buddyIndex = static_cast<int8_t>(proudA);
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
                } else {
                    triggerSocialDrama(3); // Fallback: Crab Tease!
                }
            } else if (roll == 3) {
                triggerSocialDrama(3); // Crab showdown
            } else {
                triggerSocialDrama(5); // Water-plant weave
            }
            dramaCooldown = 22.0f + float(random() % 14);
            }
        }
    }
}

void Scene::stepLivingEcosystem(float dt) {
    // 1. Self-Balancing Seagrass Growth, Cyclic Blooming & Herbivore Grazing Food-Chain!
    const bool sunlit = !quiet && daylight >= 0.40f;
    const float sunMult = liveWeather == WeatherKind::Clear ? 1.35f
                        : (liveWeather == WeatherKind::Cloudy || liveWeather == WeatherKind::Rain) ? 0.65f : 1.0f;
    for (unsigned p = 0; p < GrassPatchCount; ++p) {
        auto &pe = plantEco[p];
        if (pe.grazeCd > 0.0f) pe.grazeCd = std::max(0.0f, pe.grazeCd - dt);
        if (pe.trimCd > 0.0f) pe.trimCd = std::max(0.0f, pe.trimCd - dt);
        if (pe.bloomCd > 0.0f) pe.bloomCd = std::max(0.0f, pe.bloomCd - dt);

        if (sunlit) {
            // Logistic-damped daytime photosynthesis: grows ~0.34 in ~12 min sunlit desk time, tapering cleanly near 1.0!
            const float photo = 0.00075f * sunMult * (1.0f - pe.growth * 0.65f);
            const float circ = (airStoneMode > 0 ? 0.00018f : 0.0f) * (1.0f - pe.growth * 0.70f);
            pe.growth = clampf(pe.growth + (photo + circ) * dt, 0.0f, 1.0f);
        } else if (pe.growth > 0.34f) {
            // Gentle nighttime respiration keeps overnight equilibrium calm around ~0.34..0.55
            pe.growth = std::max(0.34f, pe.growth - 0.00012f * (pe.growth - 0.34f) * dt);
        }

        // Cyclic Bloom State Machine: Lush (>=0.82) -> Bud (14s) -> Blossom (65s) -> Auto Pollen Dispersal (-0.34 growth)!
        if (pe.bloomState == 0) {
            if (pe.growth >= 0.82f && pe.bloomCd <= 0.0f) {
                pe.bloomState = 1;
                pe.bloomAge = 0.0f;
                ecoDirty = true;
            }
        } else if (pe.bloomState == 1) {
            pe.bloomAge += dt * (sunlit ? 1.0f : 0.45f);
            if (pe.bloomAge >= 14.0f) {
                pe.bloomState = 2;
                pe.bloomAge = 0.0f;
                float tx = 0, ty = 0;
                plantTipPos(p, tx, ty);
                spawnTrailDot(tx, ty - 3.0f, 0.0f, -13.0f, 2);
                if (!quiet) emitSoundAt(SoundEvent::SurfaceKiss, tx);
                ecoBannerKind = 1;
                ecoBannerUntil = time + 2.8f;
                ecoDirty = true;
            }
        } else {
            pe.bloomAge += dt;
            if (pe.bloomAge >= 65.0f) {
                dispersePlantBloom(p, false);
            }
        }

        // Natural Herbivore Grazing Food-Chain (balanced 95s cooldown so plants still reach full bloom naturally!)
        if (pe.growth >= 0.64f && pe.bloomState == 0 && pe.grazeCd <= 0.0f && !quiet) {
            float tx = 0, ty = 0;
            plantTipPos(p, tx, ty);
            bool grazed = false;
            // Priority 1: Green Sea Turtle (species 17) swimming near seagrass canopy
            for (int i = 0; i < activeFishCount; ++i) {
                auto &f = fish[i];
                if (f.species != 17 || f.activity != FishActivity::Swim) continue;
                const float dx = f.x - tx, dy = f.y - (ty + 12.0f);
                if (dx * dx + dy * dy <= 34.0f * 34.0f) {
                    f.hunger = std::max(0.0f, f.hunger - 0.08f);
                    addSpeciesGrowthAndPlump(f.species, 1u, 3.0f, i);
                    f.chewUntil = time + 0.8f;
                    addAffection(f.species, 2);
                    setFishMood(f, FishMood::Note, 1.5f);
                    grazed = true;
                    break;
                }
            }
            // Priority 2: Shy Crab patrolling next to lush grass base
            if (!grazed && !crabDragged && fabsf(crabX - float(grassX[p])) <= 28.0f && time >= crabShyUntil) {
                crabHop = 0.85f;
                crabWaveUntil = time + 1.2f;
                grazed = true;
            }
            // Priority 3: Golden Snail crawling along sand floor near grass base
            if (!grazed && snail.surface == 1 && !snail.falling && fabsf(snail.x - float(grassX[p])) <= 24.0f) {
                grazed = true;
            }
            if (grazed) {
                pe.growth = std::max(0.28f, pe.growth - 0.055f);
                pe.grazeCd = 95.0f;
                grassFishBrushVel[p] = clampf(grassFishBrushVel[p] + (p ? -24.0f : 24.0f), -42.0f, 42.0f);
                grassFishBrush[p] = clampf(grassFishBrush[p] + (p ? -3.2f : 3.2f), -10.0f, 10.0f);
                spawnPollenMote(tx, ty + 6.0f, p ? -8.0f : 8.0f, -6.0f, true, 0);
                ecoDirty = true;
            }
        }
    }

    // 2. Drifting Luminous Pollen Motes & Trimmed Tender Leaves (edible by Fish & Hatchling Fry!)
    for (auto &pm : pollen) {
        if (!pm.active) continue;
        pm.age += dt;
        if (pm.age >= pm.ttl) { pm.active = false; continue; }
        if (pm.isLeaf) {
            pm.vx += (tiltX * 14.0f + slosh * 0.16f - pm.vx * 1.4f) * dt;
            pm.vy += (9.5f - pm.vy * 1.8f) * dt; // Tender leaf drifts gently downward/sideways
            pm.x = clampf(pm.x + (pm.vx + fastSin(pm.age * 3.8f) * 5.0f) * dt, 10.0f, float(W - 10));
            pm.y = clampf(pm.y + pm.vy * dt, 30.0f, 226.0f);
        } else {
            pm.vx += (tiltX * 12.0f + slosh * 0.14f - pm.vx * 1.2f) * dt;
            pm.vy += (-9.0f - pm.vy * 1.6f) * dt; // Luminous pollen floats softly upward
            pm.x = clampf(pm.x + (pm.vx + fastSin(pm.age * 4.2f) * 6.0f) * dt, 10.0f, float(W - 10));
            pm.y = clampf(pm.y + pm.vy * dt, 28.0f, 224.0f);
        }
        bool eaten = false;
        // Hatchling fry LOVE eating pollen/leaves -> boosts maturation!
        for (auto &h : fry) {
            if (!h.active || h.graduating) continue;
            const float dx = h.x - pm.x, dy = h.y - pm.y;
            if (dx * dx + dy * dy <= 18.0f * 18.0f) {
                h.growth = std::min(1.0f, h.growth + 0.10f);
                spawnHeart(h.x, h.y - 8.0f);
                emitSoundAt(SoundEvent::FeedEat, h.x);
                pm.active = false;
                eaten = true;
                break;
            }
        }
        if (eaten) continue;
        for (int i = 0; i < activeFishCount; ++i) {
            auto &f = fish[i];
            if (f.activity != FishActivity::Swim) continue;
            const float dx = f.x - pm.x, dy = f.y - pm.y;
            if (dx * dx + dy * dy <= 18.0f * 18.0f) {
                f.hunger = std::max(0.0f, f.hunger - 0.07f);
                addSpeciesGrowthAndPlump(f.species, 1u, 3.0f, i);
                f.chewUntil = time + 0.65f;
                f.chompPulse = 0.22f;
                addAffection(f.species, 3);
                spawnHeart(f.x, f.y - 10.0f);
                emitSoundAt(SoundEvent::FeedEat, f.x);
                pm.active = false;
                break;
            }
        }
    }

    // 3. Egg Clutch Natural Laying, Guardian Behavior, Incubation & Hatching!
    if (!eggs.active) {
        if (activeHatchlings() < MaxHatchlings && !hideSeek.active && !quiet) {
            nextEggCheckIn -= dt;
            if (nextEggCheckIn <= 0.0f) {
                if (!spawnEggClutch()) {
                    nextEggCheckIn = 45.0f; // Gently re-check once a fish reaches >=2 stars & grass is healthy
                }
            }
        }
    } else {
        if (eggs.careCd > 0.0f) eggs.careCd = std::max(0.0f, eggs.careCd - dt);
        // Keep parent index synced if roster changed
        if (eggs.parentFishIdx < 0 || eggs.parentFishIdx >= activeFishCount ||
            fish[eggs.parentFishIdx].species != eggs.species) {
            eggs.parentFishIdx = -1;
            for (int i = 0; i < activeFishCount; ++i) {
                if (fish[i].species == eggs.species) { eggs.parentFishIdx = int8_t(i); break; }
            }
        }
        float ex = 0, ey = 0;
        eggClusterPos(ex, ey);
        const EggNestKind nestKind = eggClutchNestKind();
        const bool devotedGuard = (nestKind != EggNestKind::Grass) || eggs.species == 8u || eggs.species == 9u;
        bool guardianNear = false;
        if (eggs.parentFishIdx >= 0 && eggs.parentFishIdx < activeFishCount) {
            auto &pf = fish[eggs.parentFishIdx];
            if (pf.activity == FishActivity::Swim) {
                const float guardTy = (nestKind == EggNestKind::BubbleNest)
                    ? clampf(ey + 16.0f, 44.0f, 128.0f)
                    : clampf(ey - 14.0f, 44.0f, 188.0f);
                const float gdx = pf.x - ex, gdy = pf.y - guardTy;
                if (gdx * gdx + gdy * gdy < 52.0f * 52.0f) {
                    guardianNear = true;
                    // Dedicated guardian (Clownfish fanning orange eggs / Betta tending bubble nest / Cichlid & Octopus)
                    // gently fans oxygen-rich water across the clutch!
                    if (devotedGuard && !quiet) {
                        pf.phase += dt * 4.2f;
                        pf.swimEffort = std::max(pf.swimEffort, 0.58f);
                    }
                } else if (!quiet && eggs.progress >= (devotedGuard ? 0.12f : 0.45f) && pf.quirk == FishQuirk::None) {
                    bool anyFoodNow = false;
                    for (const auto &pel : food) if (pel.active) { anyFoodNow = true; break; }
                    if (!anyFoodNow) {
                        // Affectionate parent gently steers back near its nest to guard & fan the eggs!
                        const float pull = devotedGuard ? 0.62f : 0.45f;
                        pf.vx += clampf((ex - pf.x) * pull, -16.0f, 16.0f) * dt;
                        pf.vy += clampf((guardTy - pf.y) * pull, -12.0f, 12.0f) * dt;
                    }
                }
            }
        }
        // ~3.75 min natural incubation (slightly faster in sunlight & when guardian parent watches over!)
        const float rate = 0.0044f * (sunlit ? 1.15f : 0.72f) * (guardianNear ? 1.18f : 1.0f);
        const float prevProg = eggs.progress;
        eggs.progress = std::min(1.0f, eggs.progress + rate * dt);
        if (int(eggs.progress * 10.0f) != int(prevProg * 10.0f)) ecoDirty = true;

        // Oxygen micro-bubbles when embryo eyes appear OR when a Betta/Gourami/Clownfish actively tends its nest!
        if (eggs.progress >= 0.76f || (guardianNear && (nestKind == EggNestKind::BubbleNest || nestKind == EggNestKind::Anemone))) {
            eggs.nextBubbleIn -= dt;
            if (eggs.nextBubbleIn <= 0.0f) {
                eggs.nextBubbleIn = (eggs.progress >= 0.76f) ? 1.9f : 3.2f;
                spawnTrailDot(ex, std::max(30.0f, ey - 3.0f), 0.0f, -14.0f, 1);
            }
        }
        if (eggs.progress >= 1.0f) {
            hatchEggClutch();
        }
    }

    // 4. Independent Hatchling Fry Growth & Graduation-to-Sea Closed Loop!
    for (auto &h : fry) {
        if (!h.active) continue;
        h.phase += dt * (8.2f + fabsf(h.vx) * 0.16f);
        if (h.phase >= 628.31853f) h.phase -= 628.31853f;

        if (!h.graduating) {
            // Natural growth over ~6 minutes (faster when fed pollen/leaves or tapped!)
            h.growth = std::min(1.0f, h.growth + dt * (1.0f / 360.0f));
            if (h.growth >= 1.0f) {
                h.graduating = true;
                h.gradTimer = 0.0f;
                spawnHeart(h.x, h.y - 10.0f);
            }
            // Choose gentle playful target: nearest pollen mote -> parent/grass when young -> joyful tank cruise!
            float tx = clampf(float(grassX[eggs.patch < GrassPatchCount ? eggs.patch : 0]) + fastSin(time * 0.45f + h.phase * 0.04f) * 42.0f, 28.0f, float(W - 28));
            float ty = clampf(142.0f + fastSin(time * 0.72f + h.phase * 0.03f) * 34.0f, 48.0f, 184.0f);
            float bestPollenD2 = 90.0f * 90.0f;
            int bestFoodIdx = -1;
            for (const auto &pm : pollen) {
                if (!pm.active) continue;
                const float d2 = (pm.x - h.x) * (pm.x - h.x) + (pm.y - h.y) * (pm.y - h.y);
                if (d2 < bestPollenD2) { bestPollenD2 = d2; tx = pm.x; ty = pm.y; }
            }
            // v17.0 Hatchling Fry also joyfully nibbles nearby fish food pellets yielded by its proud 3★ parent!
            if (bestPollenD2 >= 89.9f * 89.9f) {
                float bestFoodD2 = 86.0f * 86.0f;
                for (int fi = 0; fi < MAX_FOOD; ++fi) {
                    if (!food[fi].active) continue;
                    const float d2 = (food[fi].x - h.x) * (food[fi].x - h.x) + (food[fi].y - h.y) * (food[fi].y - h.y);
                    if (d2 < bestFoodD2) { bestFoodD2 = d2; bestFoodIdx = fi; tx = food[fi].x; ty = food[fi].y; }
                }
                if (bestFoodIdx >= 0 && bestFoodD2 <= 14.0f * 14.0f) {
                    food[bestFoodIdx].active = false;
                    food[bestFoodIdx].owner = -1;
                    h.growth = std::min(1.0f, h.growth + 0.08f);
                    h.spinUntil = time + 0.72f;
                    spawnHeart(h.x, h.y - 8.0f);
                    emitSoundAt(SoundEvent::FeedEat, h.x);
                    bestFoodIdx = -1;
                }
            }
            if (bestPollenD2 >= 89.9f * 89.9f && bestFoodIdx < 0) {
                // v43.0 Finger-Play Orbit: Hatchling Fry playfully circles a nearby stirring fingertip!
                const float fdx = stirX - h.x, fdy = stirY - h.y;
                if (stirring && (fdx * fdx + fdy * fdy) < 95.0f * 95.0f) {
                    tx = clampf(stirX + fastCos(time * 4.8f + h.phase * 0.12f) * 16.0f, 22.0f, float(W - 22));
                    ty = clampf(stirY + fastSin(time * 4.8f + h.phase * 0.12f) * 12.0f, 40.0f, 188.0f);
                    if (time >= h.curiousUntil) {
                        h.curiousUntil = time + 1.4f;
                        spawnTrailDot(h.x, h.y - 4.0f, 0.0f, -13.0f, 1);
                    }
                } else if (lantern.active && lantern.x > 16.0f && lantern.x < float(W - 16)) {
                    tx = clampf(lantern.x + (h.x >= lantern.x ? 26.0f : -26.0f), 26.0f, float(W - 26));
                    ty = clampf(lantern.y + 4.0f, 44.0f, 182.0f);
                    if (time >= h.curiousUntil) h.curiousUntil = time + 2.8f;
                } else if (wonder.type == WonderType::Whale && wonder.x > -80.0f && wonder.x < float(W + 80)) {
                    tx = clampf(wonder.x * 0.45f + 88.0f, 34.0f, float(W - 34));
                    ty = clampf(wonder.y + 28.0f, 52.0f, 178.0f);
                    if (time >= h.curiousUntil) h.curiousUntil = time + 3.0f;
                } else if (blueTearsActive()) {
                    tx = clampf(160.0f + fastSin(time * 0.7f) * 90.0f, 28.0f, float(W - 28));
                    ty = clampf(96.0f + fastCos(time * 0.9f) * 32.0f, 46.0f, 176.0f);
                    if (time >= h.curiousUntil) h.curiousUntil = time + 2.4f;
                } else if (h.growth < 0.40f && h.parentIdx >= 0 && h.parentIdx < activeFishCount &&
                    fish[h.parentIdx].activity == FishActivity::Swim) {
                    const auto &hp = fish[h.parentIdx];
                    if (h.species == 9u) {
                        // Newborn Discus fry hugs parent's flank closely!
                        const float pDir = hp.vx >= 0.0f ? 1.0f : -1.0f;
                        tx = clampf(hp.x - pDir * 6.0f, 24.0f, float(W - 24));
                        ty = clampf(hp.y + 4.0f, 44.0f, 186.0f);
                    } else if (h.species == 3u && propEnabled(PropAnemone) &&
                               ((hp.x - anemoneX) * (hp.x - anemoneX) + (hp.y - (anemoneY - 22.0f)) * (hp.y - (anemoneY - 22.0f))) < 75.0f * 75.0f) {
                        // Newborn Clownfish fry peeks cozily around the pink Anemone!
                        tx = clampf(anemoneX + fastSin(time * 2.2f + h.phase * 0.05f) * 14.0f, 24.0f, float(W - 24));
                        ty = clampf(anemoneY - 24.0f, 148.0f, 188.0f);
                    } else {
                        tx = clampf(hp.x + (h.x >= hp.x ? 22.0f : -22.0f), 26.0f, float(W - 26));
                        ty = clampf(hp.y + 8.0f, 44.0f, 186.0f);
                    }
                } else {
                    tx = clampf(160.0f + fastSin(time * 0.34f + float(h.species) * 0.9f) * 112.0f, 26.0f, float(W - 26));
                    ty = clampf(114.0f + fastCos(time * 0.52f + float(h.species) * 1.1f) * 52.0f, 46.0f, 184.0f);
                }
            }
            // v43.0 Parent-Snuggle Kiss: newborn fry crossing close to Mom/Dad exchanges a tender floating heart!
            if (h.parentIdx >= 0 && h.parentIdx < activeFishCount &&
                fish[h.parentIdx].activity == FishActivity::Swim && time >= h.curiousUntil) {
                auto &hp = fish[h.parentIdx];
                const float pdx = hp.x - h.x, pdy = hp.y - h.y;
                if (pdx * pdx + pdy * pdy < 22.0f * 22.0f) {
                    h.curiousUntil = time + 6.5f;
                    spawnHeart((hp.x + h.x) * 0.5f, std::min(hp.y, h.y) - 10.0f);
                    setFishMood(hp, FishMood::Heart, 1.8f);
                    ++socialMoments;
                }
            }
            // Playful tiny sparkle when Hatchling Fry crosses paths with a 3-star companion Baby Fish!
            for (const auto &b : babies) {
                if (!b.active) continue;
                const float bdx = b.x - h.x, bdy = b.y - h.y;
                if (bdx * bdx + bdy * bdy < 24.0f * 24.0f && time >= h.curiousUntil) {
                    h.curiousUntil = time + 1.8f;
                    spawnTrailDot((b.x + h.x) * 0.5f, (b.y + h.y) * 0.5f - 6.0f, 0.0f, -13.0f, 1);
                    break;
                }
            }
            const float desiredVx = clampf((tx - h.x) * 1.8f, -34.0f, 34.0f);
            const float desiredVy = clampf((ty - h.y) * 1.8f, -22.0f, 22.0f);
            h.vx += (desiredVx - h.vx) * std::min(1.0f, dt * 3.8f);
            h.vy += (desiredVy - h.vy) * std::min(1.0f, dt * 3.4f);
            h.x = clampf(h.x + h.vx * dt, 18.0f, float(W - 18));
            h.y = clampf(h.y + h.vy * dt, 38.0f, 190.0f);
            h.z += (0.72f - h.z) * std::min(1.0f, dt * 1.5f);
            const float td = h.vx >= 0.0f ? 1.0f : -1.0f;
            if (h.facing < td) h.facing = std::min(td, h.facing + dt * 11.0f);
            else if (h.facing > td) h.facing = std::max(td, h.facing - dt * 11.0f);
        } else {
            // Graduation Ceremony: glides joyfully to center front glass waving heart, then swims off to the open sea!
            h.gradTimer += dt;
            h.x += (160.0f - h.x) * std::min(1.0f, dt * 3.0f);
            h.y += (110.0f - h.y) * std::min(1.0f, dt * 3.0f);
            h.z += (0.96f - h.z) * std::min(1.0f, dt * 3.0f);
            h.vx = (160.0f - h.x) * 1.4f;
            if (h.gradTimer >= 2.4f) {
                Fish farewell{};
                farewell.species = h.species;
                farewell.x = h.x;
                farewell.y = h.y;
                farewell.vx = 28.0f;
                farewell.phase = h.phase;
                spawnLeavingFish(farewell, FishMood::Heart);
                dropFairyTreat(clampf(h.x, 44.0f, float(W - 44)), 54.0f);
                emitSoundAt(SoundEvent::Discovery, h.x);
                queueFfatSfx(2); // Lush FFat Coral Celebration Fanfare!
                ecoBannerKind = 5;
                ecoBannerUntil = time + 3.8f;
                h.active = false;
                h.graduating = false;
                nextEggCheckIn = std::max(nextEggCheckIn, 360.0f);
            }
        }
    }
    // 5. v17.0 Whole-Tank Curious Reactions to Drift Bottle, Seagrass Blossom & Glowing Lanternfish!
    wonderCuriousCd = std::max(0.0f, wonderCuriousCd - dt);
    if (wonderCuriousCd <= 0.0f && disturbance < 0.08f) {
        float poiX = -1.0f, poiY = -1.0f;
        FishMood poiMood = FishMood::Question;
        if (lantern.active && lantern.x > 24.0f && lantern.x < float(W - 24)) {
            poiX = lantern.x; poiY = lantern.y; poiMood = FishMood::Question;
        } else if (wonder.type == WonderType::Bottle && wonder.elapsed >= 1.2f) {
            poiX = wonder.x; poiY = wonder.y; poiMood = FishMood::Question;
        } else {
            for (unsigned p = 0; p < GrassPatchCount; ++p) {
                if (plantEco[p].bloomState == 2) {
                    plantTipPos(p, poiX, poiY);
                    poiMood = FishMood::Note;
                    break;
                }
            }
        }
        if (poiX > 0.0f) {
            wonderCuriousCd = 5.5f;
            int reacted = 0;
            for (int i = 0; i < activeFishCount && reacted < 2; ++i) {
                auto &f = fish[i];
                if (f.activity != FishActivity::Swim || f.quirk != FishQuirk::None || f.puffHold > 0.0f) continue;
                const float dx = poiX - f.x, dy = poiY - f.y;
                if (dx * dx + dy * dy > 105.0f * 105.0f) continue;
                v17Rng = v17Rng * 1664525u + 1013904223u;
                // Gently turn toward the wonder/blossom & express quiet wonder ('?' or '♪')!
                f.vx = clampf(dx * 0.42f, -24.0f, 24.0f);
                f.vy = clampf(dy * 0.28f, -14.0f, 14.0f);
                if (f.mood == FishMood::None) setFishMood(f, poiMood, 2.0f);
                ++reacted;
            }
        }
    }

    // 6. v18.0 Four Seasons Ambience + Bubble-Ring Diving + Snail-Crab Polite Greet + Fish Nose-Kiss & Bubble Pass!
    auto nextV18 = [&]() -> uint32_t {
        v18Rng = v18Rng * 1664525u + 1013904223u;
        return v18Rng >> 16;
    };
    const SeasonKind season = seasonKind();
    // 6a. Spring extra vitality & gentle top blossoms; Summer cheerful oxygen sparkle; Autumn floating maple/ginkgo leaves!
    if (season == SeasonKind::Spring && sunlit) {
        for (unsigned p = 0; p < GrassPatchCount; ++p) {
            plantEco[p].growth = std::min(1.0f, plantEco[p].growth + 0.00009f * dt);
        }
        if ((nextV18() % 420u) == 0u) {
            spawnPetal(float(24 + (nextV18() % (W - 48))), 28.0f, float(int(nextV18() % 11u) - 5) * 1.1f, 7.5f, 0);
        }
    } else if (season == SeasonKind::Summer && sunlit) {
        if ((nextV18() % 240u) == 0u) {
            spawnTrailDot(float(28 + (nextV18() % (W - 56))), 188.0f, 0.0f, -18.0f, 1);
        }
    } else if (season == SeasonKind::Autumn) {
        autumnLeafTimer -= dt;
        if (autumnLeafTimer <= 0.0f) {
            autumnLeafTimer = 14.0f + float(nextV18() % 10u);
            spawnAutumnLeaf();
        }
    }
    for (auto &lf : autumnLeaves) {
        if (!lf.active) continue;
        lf.age += dt;
        lf.phase += dt * 2.6f;
        lf.vx = clampf(lf.vx + (tiltX * 16.0f + slosh * 0.14f) * dt, -22.0f, 22.0f);
        lf.x += lf.vx * dt;
        const float lfZ = clampf(floaterZ + (lf.hue ? 0.08f : -0.07f), 0.05f, 0.96f);
        lf.y = waterSurfaceYAtDepth(lf.x, lfZ) + 1.0f + fastSin(lf.phase) * 0.9f;
        if (lf.age > 34.0f || lf.x < -20.0f || lf.x > float(W + 20)) {
            lf.active = false;
            continue;
        }
        // Curious upper-swimming fish gently nose-boops a floating autumn leaf!
        for (int i = 0; i < activeFishCount; ++i) {
            auto &f = fish[i];
            if (f.activity != FishActivity::Swim || f.y > 68.0f) continue;
            if (fabsf(f.x - lf.x) <= 18.0f && fabsf(f.y - lf.y) <= 20.0f) {
                lf.vx += (f.vx >= 0.0f ? 8.0f : -8.0f);
                lf.phase += 1.4f;
                if (f.mood == FishMood::None) setFishMood(f, FishMood::Note, 1.4f);
                spawnMiniRipple(lf.x, lf.y);
                break;
            }
        }
    }

    // 6b. Bubble-Ring Diving: invite 1-2 nearby idle swimming fish to joyfully dart through any active Bubble Ring!
    ringDiveCooldown = std::max(0.0f, ringDiveCooldown - dt);
    if (ringDiveCooldown <= 0.0f && !quiet && disturbance < 0.08f) {
        for (const auto &br : bubbleRings) {
            if (!br.active || br.age < 0.25f || br.y < 46.0f || br.y > 180.0f) continue;
            int assigned = 0;
            for (int i = 0; i < activeFishCount && assigned < 2; ++i) {
                auto &f = fish[i];
                if (f.activity != FishActivity::Swim || f.quirk != FishQuirk::None || f.puffHold > 0.0f) continue;
                const float dx = br.x - f.x, dy = br.y - f.y;
                if (dx * dx + dy * dy > 115.0f * 115.0f || dx * dx + dy * dy < 18.0f * 18.0f) continue;
                f.quirk = FishQuirk::RingDive;
                f.quirkUntil = time + 2.5f;
                f.quirkAnchorX = br.x;
                f.quirkAnchorY = br.y;
                f.quirkMidFired = false;
                ringDiveCooldown = 2.4f;
                ++assigned;
            }
            if (assigned > 0) break;
        }
    }

    // 6c. Golden Snail x Shy Crab / Hermit Crab Polite Sand Greeting!
    snailCrabGreetCd = std::max(0.0f, snailCrabGreetCd - dt);
    if (propEnabled(PropSnail) && snailCrabGreetCd <= 0.0f && snail.surface == 1 && !snail.falling && time >= snail.tuckedUntil) {
        if (propEnabled(PropCrab) && !crabDragged && !crabSettling && !crabSleeping && time >= crabShyUntil && fabsf(snail.x - crabX) <= 24.0f) {
            snailCrabGreetCd = 10.0f;
            crabWaveUntil = std::max(crabWaveUntil, time + 1.8f);
            crabPause = std::max(crabPause, 1.4f);
            crabDir = (crabX >= snail.x) ? 1.0f : -1.0f;
            spawnHeart((snail.x + crabX) * 0.5f, 214.0f);
        } else if (propEnabled(PropHermit) && !hermitSleeping && time >= hermit.hideUntil && fabsf(snail.x - hermit.x) <= 22.0f) {
            snailCrabGreetCd = 10.0f;
            hermit.danceUntil = std::max(hermit.danceUntil, time + 1.6f);
            hermit.vx = (hermit.x >= snail.x) ? fabsf(hermit.vx) : -fabsf(hermit.vx);
            spawnHeart((snail.x + hermit.x) * 0.5f, 214.0f);
        }
    }

    // 6d. High-Affection Fish-to-Fish Nose-Kiss & Playful Bubble Pass!
    noseKissCooldown = std::max(0.0f, noseKissCooldown - dt);
    if (noseKissCooldown <= 0.0f && !quiet && disturbance < 0.06f && !bubblePass.active) {
        bool triggered = false;
        for (int a = 0; a < activeFishCount && !triggered; ++a) {
            auto &fa = fish[a];
            if (fa.activity != FishActivity::Swim || fa.quirk != FishQuirk::None || affectionStars(fa.species) < 2) continue;
            for (int b = a + 1; b < activeFishCount; ++b) {
                auto &fb = fish[b];
                if (fb.activity != FishActivity::Swim || fb.quirk != FishQuirk::None || affectionStars(fb.species) < 2) continue;
                const float dx = fb.x - fa.x, dy = fb.y - fa.y;
                if (fabsf(dx) > 46.0f || fabsf(dx) < 14.0f || fabsf(dy) > 18.0f) continue;
                noseKissCooldown = 16.0f;
                const float mx = (fa.x + fb.x) * 0.5f, my = (fa.y + fb.y) * 0.5f;
                const uint32_t duoPick = nextV18() % 3u;
                if (duoPick == 0u) {
                    // Adorable face-to-face Nose-Kiss with shared double heart!
                    fa.quirk = fb.quirk = FishQuirk::NoseKiss;
                    fa.quirkUntil = fb.quirkUntil = time + 1.55f;
                    const float side = dx >= 0.0f ? 1.0f : -1.0f;
                    fa.quirkAnchorX = clampf(mx - side * 12.0f, 24.0f, float(W - 24));
                    fb.quirkAnchorX = clampf(mx + side * 12.0f, 24.0f, float(W - 24));
                    fa.quirkAnchorY = fb.quirkAnchorY = clampf(my, 46.0f, 176.0f);
                    fa.facing = side; fb.facing = -side;
                    fa.vx = side * 6.0f; fb.vx = -side * 6.0f;
                    setFishMood(fa, FishMood::Heart, 2.0f);
                    setFishMood(fb, FishMood::Heart, 2.0f);
                    spawnHeart(mx, my - 12.0f);
                    spawnHeart(mx + 4.0f, my - 20.0f);
                    addAffection(fa.species, 2);
                    addAffection(fb.species, 2);
                    ++noseKisses;
                    noseKissBannerUntil = time + 3.0f;
                    emitSoundAt(SoundEvent::SurfaceKiss, mx);
                } else if (duoPick == 1u) {
                    // Playful Bubble Pass: fish A blows a shimmering play-bubble toward fish B to nose-boop!
                    const float dir = dx >= 0.0f ? 1.0f : -1.0f;
                    bubblePass = {true, fa.x + dir * 10.0f, fa.y - 2.0f, dir * 34.0f, -6.0f, 0.0f, int8_t(a), int8_t(b), false};
                    setFishMood(fa, FishMood::Note, 1.4f);
                    emitSoundAt(SoundEvent::BubblePop, fa.x);
                } else {
                    // v29.0 Synchronized 2-Fish Mirror Duet (mirrored SideWaveDance or FigureEight + shared heart)!
                    const float side = dx >= 0.0f ? 1.0f : -1.0f;
                    const FishQuirk duetMove = (nextV18() & 1u) ? FishQuirk::SideWaveDance : FishQuirk::FigureEight;
                    const float dur = (duetMove == FishQuirk::SideWaveDance) ? 1.85f : 2.25f;
                    const float anchorY = clampf(my, 64.0f, 158.0f);
                    fa.quirk = fb.quirk = duetMove;
                    fa.quirkUntil = fb.quirkUntil = time + dur;
                    fa.quirkMidFired = fb.quirkMidFired = false;
                    fa.trickVariant = fb.trickVariant = 0;
                    fa.trickStartDir = side;
                    fb.trickStartDir = -side;
                    fa.quirkAnchorX = clampf(mx - side * 20.0f, 44.0f, float(W - 44));
                    fb.quirkAnchorX = clampf(mx + side * 20.0f, 44.0f, float(W - 44));
                    fa.quirkAnchorY = fb.quirkAnchorY = anchorY;
                    fa.facing = side; fb.facing = -side;
                    fa.rollAngle = fb.rollAngle = 0.0f;
                    fa.petBlissUntil = fb.petBlissUntil = std::max(fa.petBlissUntil, time + dur);
                    setFishMood(fa, FishMood::Note, 2.0f);
                    setFishMood(fb, FishMood::Heart, 2.0f);
                    spawnHeart(mx, std::max(30.0f, anchorY - 16.0f));
                    addAffection(fa.species, 2);
                    addAffection(fb.species, 2);
                    emitSoundAt(SoundEvent::FishHappy, mx);
                }
                triggered = true;
                break;
            }
        }
    }
    if (bubblePass.active) {
        bubblePass.age += dt;
        bubblePass.x += bubblePass.vx * dt;
        bubblePass.y += bubblePass.vy * dt;
        bubblePass.vy -= 5.0f * dt;
        if (bubblePass.age >= 2.2f || bubblePass.y < 32.0f || bubblePass.x < 10.0f || bubblePass.x > float(W - 10)) {
            bubblePass.active = false;
        } else if (!bubblePass.bounced && bubblePass.targetIdx >= 0 && bubblePass.targetIdx < activeFishCount) {
            auto &ft = fish[bubblePass.targetIdx];
            const float dx = ft.x - bubblePass.x, dy = ft.y - bubblePass.y;
            if (dx * dx + dy * dy <= 16.0f * 16.0f) {
                bubblePass.bounced = true;
                bubblePass.vx = -bubblePass.vx * 0.9f;
                bubblePass.vy = -16.0f;
                setFishMood(ft, FishMood::Heart, 1.6f);
                spawnPopBurst(bubblePass.x, bubblePass.y, 1);
                emitSoundAt(SoundEvent::KeepyBoop, bubblePass.x);
            }
        }
    }
    // 9. v19.0/v20.0 Blooming Water-Surface Pink-White Lotus (opens wide in sunlit day, folds into sleeping bud at dusk/night!)
    if (lotusWobble > 0.0f) lotusWobble = std::max(0.0f, lotusWobble - dt * 1.4f);
    const float targetLotusOpen = (!quiet && daylight >= 0.45f) ? 1.0f : 0.0f;
    lotusOpenBlend += (targetLotusOpen - lotusOpenBlend) * std::min(1.0f, dt * 0.65f);
    if (lotusBlooming) {
        lotusBloomAge += dt;
        // v29.3 Daytime Resting Pastel Dragonfly perched softly on the blooming lotus petal rim!
        if (!quiet && lotusOpenBlend >= 0.65f && time >= lotusDflyUntil) {
            lotusDflyNextIn -= dt;
            if (lotusDflyNextIn <= 0.0f) {
                v19Rng = v19Rng * 1664525u + 1013904223u;
                lotusDflyUntil = time + 7.5f;
                lotusDflyNextIn = 38.0f + float((v19Rng >> 16) % 24u);
            }
        }
        if (lotusBloomAge >= 180.0f) {
            lotusBlooming = false;
            lotusBloomAge = 0.0f;
            lotusDflyUntil = -1.0f;
            lotusNextCheck = 140.0f;
        }
    } else if (sunlit && liveWeather != WeatherKind::Rain && liveWeather != WeatherKind::Snow) {
        const float seasonBoost = (seasonKind() == SeasonKind::Summer) ? 1.8f : 1.0f;
        lotusNextCheck -= dt * seasonBoost;
        if (lotusNextCheck <= 0.0f) {
            v19Rng = v19Rng * 1664525u + 1013904223u;
            if (((v19Rng >> 16) % 100u) < (seasonKind() == SeasonKind::Summer ? 65u : 35u)) {
                lotusBlooming = true;
                lotusBloomAge = 0.0f;
                lotusOpenBlend = 1.0f;
                lotusWobble = 0.65f;
            }
            lotusNextCheck = 120.0f + float((v19Rng >> 8) % 90u);
        }
    }
    // 10. v20.0 Full-Belly Content Bubble Burp: recently fed swimming fish occasionally pause happily and puff a tiny burp bubble!
    if (fullBurpCd > 0.0f) fullBurpCd = std::max(0.0f, fullBurpCd - dt);
    if (fullBurpCd <= 0.0f && !quiet && activeFishCount > 0) {
        int fullCandidates[N]{};
        int fullCount = 0;
        for (int i = 0; i < activeFishCount; ++i) {
            const auto &f = fish[i];
            if (f.activity == FishActivity::Swim && f.quirk == FishQuirk::None && time < f.fullUntil) {
                fullCandidates[fullCount++] = i;
            }
        }
        if (fullCount > 0) {
            v20Rng = v20Rng * 1664525u + 1013904223u;
            auto &f = fish[fullCandidates[(v20Rng >> 16) % unsigned(fullCount)]];
            const float dir = f.vx >= 0.0f ? 1.0f : -1.0f;
            const float bx = clampf(f.x + dir * 11.0f, 14.0f, float(W - 14));
            const float by = clampf(f.y - 2.0f, 34.0f, 198.0f);
            spawnTrailDot(bx, by, dir * 3.5f, -21.0f, 3);
            spawnTrailDot(bx + dir * 2.0f, by - 5.0f, dir * 1.5f, -26.0f, 2);
            setFishMood(f, FishMood::Note, 1.4f);
            f.petBlissUntil = std::max(f.petBlissUntil, time + 1.1f);
            if (happyBurps < 65000u) ++happyBurps;
            fullBurpCd = 11.0f + float((v20Rng >> 8) % 9u);
        } else {
            fullBurpCd = 4.0f;
        }
    }
}

void Scene::stepBubbleCat(float dt) {
    auto &c = bubbleCat;
    if (!c.active) {
        if (pureViewMode == PureViewMode::Nightlight) return;
        c.nextIn -= dt;
        if (c.nextIn > 0.0f) return;
        // Avoid cluttering the center when Mermaid or Bottle wonder is currently active
        if (wonder.type == WonderType::Mermaid || wonder.type == WonderType::Bottle) {
            c.nextIn = 18.0f;
            return;
        }
        spawnBubbleCat(0);
        return;
    }

    auto damp = [](float cur, float tgt, float rate, float stepDt) -> float {
        return cur + (tgt - cur) * (1.0f - expf(-rate * stepDt));
    };
    auto smstep = [](float e0, float e1, float x) -> float {
        const float u = clampf((x - e0) / (e1 - e0), 0.0f, 1.0f);
        return u * u * (3.0f - 2.0f * u);
    };

    c.t += dt;
    if (c.t >= 628.31853f) c.t -= 628.31853f;
    c.panicTimer = std::max(0.0f, c.panicTimer - dt);
    c.poke1Timer = std::max(0.0f, c.poke1Timer - dt);
    if (c.popRingAge >= 0.0f) {
        c.popRingAge += dt;
        if (c.popRingAge > 0.46f) c.popRingAge = -1.0f;
    }

    if (c.shakePanicTimer > 0.0f && !c.popped && !c.prePop) {
        c.shakePanicTimer -= dt;
        if (c.shakePanicTimer <= 0.0f) {
            c.shakePanicTimer = 0.0f;
            beginBubbleCatPrePop();
        }
    }
    if (c.prePop) {
        c.prePopTimer -= dt;
        if (c.prePopTimer <= 0.0f) {
            triggerBubbleCatPop();
        }
    }

    const bool isNightNow = quiet || daylight < 0.35f;
    const bool shaking = (c.shakePanicTimer > 0.0f);

    if (!c.popped) {
        // Expire either partial sequence independently of the shorter reaction animation.
        if (c.pokeCount > 0u && c.pokeCount < 3u && !c.prePop && !shaking) {
            c.nervousLeft -= dt;
            if (c.nervousLeft <= 0.0f) {
                c.pokeCount = 0u;
                c.nervousLeft = 0.0f;
            }
        }
        // Natural graceful departure after ~34-44s if user never popped the bubble
        if (!c.exiting && !c.prePop && !shaking && c.pokeCount == 0u && c.poke1Timer <= 0.0f) {
            c.stayLeft -= dt;
            if (c.stayLeft <= 0.0f) c.exiting = true;
        }

        const bool peaceful = !c.exiting && !shaking && !c.prePop && c.pokeCount == 0;
        const bool peek = peaceful && c.visit == CatVisit::Peek && c.t < 3.8f;
        float targetX = c.exiting
            ? (c.enterDir > 0 ? float(W + 64) : -64.0f)
            : (c.cruiseX + fastSin(c.t * 0.56f) * 38.0f + clampf(slosh * 0.9f, -14.0f, 14.0f));
        if (peek) {
            // Peek around the bezel, duck back, then drift into the tank.
            const float inset = 16.f - 26.f * smstep(1.4f, 2.3f, c.t);
            const float edge = c.enterDir > 0 ? inset : float(W) - inset;
            targetX = edge + (targetX - edge) * smstep(2.6f, 3.8f, c.t);
        }
        const float minY = std::max(64.0f, waterSurfaceYAt(clampf(c.x, 20.0f, float(W - 20))) + 40.0f);
        const float targetY = clampf(c.cruiseY + fastSin(c.t * 1.02f) * 11.0f, minY, 150.0f);

        const float followRate = c.exiting ? 0.95f : (c.t < 2.0f ? 2.1f : 1.85f);
        c.x += (targetX - c.x) * std::min(1.0f, dt * followRate);
        c.y += (targetY - c.y) * std::min(1.0f, dt * 2.0f);

        // Spring-damped tap recoil
        const float rAccX = -34.0f * c.recoilX - 6.8f * c.recoilVx;
        const float rAccY = -34.0f * c.recoilY - 6.8f * c.recoilVy;
        c.recoilVx += rAccX * dt;
        c.recoilVy += rAccY * dt;
        c.recoilX = clampf(c.recoilX + c.recoilVx * dt, -22.0f, 22.0f);
        c.recoilY = clampf(c.recoilY + c.recoilVy * dt, -14.0f, 14.0f);

        if (shaking) {
            c.wobbleVel += fastSin(c.t * 34.0f) * 28.0f * dt;
        } else if (c.pokeCount == 2u && !c.prePop) {
            c.wobbleVel += fastSin(c.t * 24.0f) * 6.5f * dt;
        }

        float tgtTension = 0.0f, tgtScale = 1.0f;
        if (c.prePop) {
            const float u = 1.0f - clampf(c.prePopTimer / BubbleCatState::PrePopDur, 0.0f, 1.0f);
            c.wobble = -0.08f + (0.19f + 0.08f) * smstep(0.0f, 1.0f, u);
            c.wobbleVel = 0.0f;
            tgtTension = 1.0f;
            tgtScale = 1.03f + 0.065f * u;
        } else {
            const float acc = -64.0f * c.wobble - 4.6f * c.wobbleVel;
            c.wobbleVel += acc * dt;
            c.wobble = clampf(c.wobble + c.wobbleVel * dt, -0.22f, 0.22f);
            if (shaking)            { tgtTension = 0.78f; tgtScale = 1.055f; }
            else if (c.pokeCount==2){ tgtTension = 0.62f; tgtScale = 1.045f; }
            else if (c.pokeCount==1){ tgtTension = 0.22f; tgtScale = 1.015f; }
        }
        c.bubbleTension = damp(c.bubbleTension, tgtTension, 10.0f, dt);
        c.bubbleScale   = damp(c.bubbleScale,   tgtScale,   10.0f, dt);

        // Find nearest visible swimming fish so Bubble-Cat genuinely watches real fish in the tank!
        float fishLookX = 0.0f, fishLookY = 0.0f;
        bool hasLookFish = false;
        int curiousFishIdx = -1;
        float bestD2 = 135.0f * 135.0f;
        float bestCuriousD2 = 82.0f * 82.0f;
        for (int i = 0; i < activeFishCount; ++i) {
            const auto &f = fish[i];
            if (f.activity != FishActivity::Swim) continue;
            const float dx = f.x - c.x, dy = f.y - c.y;
            const float d2 = dx * dx + dy * dy;
            if (d2 < bestD2) {
                bestD2 = d2;
                fishLookX = clampf(dx * (1.0f / 75.0f), -1.0f, 1.0f);
                fishLookY = clampf(-dy * (1.0f / 65.0f), -0.6f, 0.6f);
                hasLookFish = true;
            }
            if (d2 < bestCuriousD2 &&
                f.quirk == FishQuirk::None && f.mood == FishMood::None && f.scareUntil <= time) {
                bestCuriousD2 = d2;
                curiousFishIdx = i;
            }
        }
        // Subtle living-tank cohesion: during peaceful daytime floating (after any edge peek),
        // a nearby curious fish briefly notices the floating Bubble-Cat with a '?' cue and tiny bubble!
        if (c.fishCuriosityCd > 0.0f) c.fishCuriosityCd = std::max(0.0f, c.fishCuriosityCd - dt);
        if (!isNightNow && !peek && !c.prePop && !shaking && !c.exiting &&
            curiousFishIdx >= 0 && c.fishCuriosityCd <= 0.0f) {
            auto &nf = fish[curiousFishIdx];
            setFishMood(nf, FishMood::Question, 1.35f);
            const float dx = c.x - nf.x, dy = c.y - nf.y;
            const float dist = std::max(12.0f, hypotf(dx, dy));
            nf.vx = clampf(nf.vx + (dx / dist) * 14.0f, -48.0f, 48.0f);
            nf.vy = clampf(nf.vy + (dy / dist) * 7.0f, -24.0f, 24.0f);
            spawnTrailDot(nf.x + (dx >= 0.0f ? 7.0f : -7.0f), nf.y - 5.0f, 0.0f, -15.0f, 2);
            c.fishCuriosityCd = 5.5f;
        }

        // Compute clean target pose for V2 natural pre-pop choreography
        float tBodyYaw = 0.0f, tBodyPitch = 0.0f, tBodyRoll = 0.0f;
        float tHeadYaw = 0.0f, tHeadPitch = 0.0f, tHeadRoll = 0.0f;
        float tEyeOpen = 0.0f, tGazeX = 0.0f, tGazeY = 0.0f, tMouthOpen = 0.0f;
        float tEarTwL = 0.0f, tEarTwR = 0.0f, tEarPin = 0.0f;
        float tPawLiftL = 0.0f, tPawLiftR = 0.0f, tPawReachL = 0.0f, tPawReachR = 0.0f;
        float tPawSpread = 0.0f, tScrunch = 0.0f, tTailCurl = 0.90f;
        float wantSweat = 0.0f;
        c.breath = fastSin(c.t * 2.4f);
        c.tailWag = c.t * 2.2f;

        if (c.prePop) {
            tBodyPitch = -0.07f; tBodyRoll = -0.06f * c.pokeDirX;
            tHeadPitch = 0.04f;
            tEyeOpen = 1.0f; tMouthOpen = 1.0f;
            tEarPin = 1.0f; tScrunch = 0.92f;
            tPawLiftL = 0.95f; tPawReachL = 0.75f;
            tPawLiftR = 0.95f; tPawReachR = 0.75f;
            tPawSpread = 1.0f; tTailCurl = 0.50f;
            wantSweat = 1.0f;
        } else if (shaking) {
            const float shakeAxis = clampf(slosh * 0.045f + fastSin(c.t * 24.0f) * 0.55f, -1.0f, 1.0f);
            tBodyRoll = clampf(-shakeAxis * 0.26f + fastSin(c.t * 15.0f) * 0.10f, -0.28f, 0.28f);
            tBodyYaw  = fastSin(c.t * 10.0f) * 0.16f;
            tBodyPitch = 0.06f;
            tHeadRoll = -tBodyRoll * 0.55f;
            tHeadYaw  = -tBodyYaw * 0.45f;
            tEyeOpen = 1.0f; tGazeX = clampf(shakeAxis * 0.5f, -0.55f, 0.55f); tGazeY = 0.16f;
            tMouthOpen = 0.42f; tEarPin = 0.78f; tScrunch = 0.25f;
            tPawLiftL = 0.88f; tPawReachL = 0.86f;
            tPawLiftR = 0.88f; tPawReachR = 0.86f;
            tPawSpread = 0.92f; tTailCurl = 0.62f;
            c.tailWag = c.t * 8.5f;
            wantSweat = 1.0f;
        } else if (c.pokeCount == 2u) {
            const float sway = fastSin(c.t * 6.2f);
            tBodyRoll = sway * 0.14f - c.recoilVx * 0.0022f;
            tBodyYaw  = fastSin(c.t * 3.4f) * 0.12f;
            tBodyPitch = 0.06f;
            tHeadRoll = -sway * 0.09f;
            tHeadYaw  = -c.pokeDirX * 0.12f + fastSin(c.t * 4.5f) * 0.08f;
            tEyeOpen  = 0.98f;
            tGazeX    = clampf(fastSin(c.t * 3.8f) * 0.45f, -0.5f, 0.5f);
            tGazeY    = 0.16f;
            tEarPin   = 0.72f;
            tScrunch  = 0.12f;
            tPawLiftL = 0.86f; tPawReachL = 0.82f;
            tPawLiftR = 0.86f; tPawReachR = 0.82f;
            tPawSpread = 0.88f; tTailCurl = 0.66f;
            c.tailWag = c.t * 7.2f;
            wantSweat = 1.0f;
        } else if (c.poke1Timer > 0.0f) {
            const float p1 = 1.0f - c.poke1Timer * (1.0f / 2.05f);
            const float rock = fastSin(p1 * 11.5f) * expf(-p1 * 2.6f);
            const float patEnv = smstep(0.10f, 0.28f, p1) * smstep(1.0f, 0.82f, p1);
            const float patTap = 0.76f + 0.20f * fastSin(p1 * 14.0f);
            const bool useRightPaw = (c.pokeDirX >= 0.0f);
            tBodyRoll  = -c.pokeDirX * 0.24f * rock + (-c.pokeDirX * 0.08f * patEnv);
            tBodyYaw   = c.pokeDirX * 0.16f * patEnv;
            tBodyPitch = 0.04f * patEnv;
            tHeadRoll  = c.pokeDirX * 0.20f * patEnv - tBodyRoll * 0.35f;
            tHeadYaw   = c.pokeDirX * 0.22f * patEnv;
            tHeadPitch = 0.05f * patEnv;
            tEyeOpen   = (p1 < 0.18f) ? 0.0f : 0.88f;
            tGazeX     = c.pokeDirX * 0.45f * patEnv;
            tGazeY     = 0.14f;
            tEarTwR    = (p1 > 0.12f && p1 < 0.55f) ? fastSin((p1 - 0.12f) * 14.0f) * 0.45f : 0.0f;
            tPawLiftR  = useRightPaw ? (patEnv * patTap) : (0.12f * patEnv);
            tPawReachR = tPawLiftR * 0.90f;
            tPawLiftL  = !useRightPaw ? (patEnv * patTap) : (0.12f * patEnv);
            tPawReachL = tPawLiftL * 0.90f;
            tTailCurl  = 0.88f;
            c.tailWag  = c.t * 3.8f;
        } else if (isNightNow) {
            tBodyYaw   = fastSin(c.t * 0.62f - 0.4f) * 0.34f;
            tBodyRoll  = fastSin(c.t * 0.55f) * 0.06f;
            tBodyPitch = fastCos(c.t * 0.70f) * 0.05f;
            tHeadYaw   = -tBodyYaw * 0.28f;
            tHeadPitch = -0.05f + fastSin(c.t * 1.4f) * 0.025f;
            tHeadRoll  = 0.07f;
            tEyeOpen   = 0.0f;
            tTailCurl  = 0.94f;
            c.tailWag  = c.t * 1.3f;
            tEarTwL    = std::max(0.0f, fastSin(c.t * 2.1f) - 0.90f) * 3.5f;

            c.sleepZAccum += dt;
            if (c.sleepZAccum >= 1.25f && c.x > 24.0f && c.x < float(W - 24)) {
                c.sleepZAccum = 0.0f;
                spawnBubbleCatFx(4, c.x + 18.0f, c.y - 28.0f, 4.0f, -13.0f, 1.65f, 1.0f);
            }
        } else if (c.t < 1.65f) {
            const float u = smstep(0.0f, 1.65f, c.t);
            tBodyYaw  = (c.enterDir > 0 ? 0.24f : -0.24f) * (1.0f - u) + 0.04f * u;
            tBodyRoll = fastSin(c.t * 1.2f) * 0.05f;
            tHeadYaw  = 0.08f * float(c.enterDir);
            tHeadRoll = 0.05f;
            tEyeOpen  = 0.0f;
        } else {
            // Repeating 7.2s organic living-cat cycle (watch real fish -> plush paw-pat -> slow-blink rest -> look around)
            const float cyc = fmodf(c.t - 1.65f, 7.2f);
            if (cyc < 2.2f) {
                const float u = cyc * (1.0f / 2.2f);
                const float look = hasLookFish
                    ? (fishLookX * 0.34f)
                    : ((u < 0.48f) ? (-0.32f * smstep(0.0f, 0.38f, u)) : (-0.32f + 0.60f * smstep(0.48f, 0.86f, u)));
                tBodyYaw   = look * 0.45f;
                tBodyRoll  = -look * 0.14f;
                tHeadYaw   = look;
                tHeadRoll  = -look * 0.28f;
                tHeadPitch = hasLookFish ? (fishLookY * 0.18f) : 0.05f;
                tEyeOpen   = 0.84f;
                tGazeX     = clampf(look * 1.7f, -0.65f, 0.65f);
                tGazeY     = hasLookFish ? (fishLookY * 0.45f) : 0.08f;
                tEarTwR    = (u > 0.45f && u < 0.70f) ? fastSin((u - 0.45f) * 12.5f) * 0.45f : 0.0f;
            } else if (cyc < 3.65f) {
                const float u = (cyc - 2.2f) * (1.0f / 1.45f);
                const float pat1 = fastSin(clampf(u * 2.1f, 0.0f, 1.0f) * 3.1415926f);
                const float pat2 = fastSin(clampf((u - 0.45f) * 2.0f, 0.0f, 1.0f) * 3.1415926f);
                const float dirLook = hasLookFish ? clampf(fishLookX * 0.20f, -0.22f, 0.22f) : 0.16f;
                tBodyYaw   = dirLook * 0.75f;
                tBodyPitch = 0.06f;
                tBodyRoll  = -0.05f * pat1 + 0.05f * pat2;
                tHeadYaw   = dirLook;
                tHeadRoll  = -0.10f * (dirLook >= 0.0f ? 1.0f : -1.0f);
                tEyeOpen   = 0.86f;
                tGazeX     = clampf(dirLook * 2.0f, -0.55f, 0.55f);
                tGazeY     = 0.05f;
                tPawLiftR  = pat1 * 0.84f; tPawReachR = pat1 * 0.82f;
                tPawLiftL  = pat2 * 0.74f; tPawReachL = pat2 * 0.74f;
            } else if (cyc < 5.45f) {
                // Cozy slow-blink happy squint resting snugly
                tBodyYaw  = fastSin(c.t * 0.6f) * 0.10f;
                tBodyRoll = fastSin(c.t * 0.8f) * 0.04f;
                tHeadYaw  = 0.04f;
                tHeadRoll = 0.06f;
                tEyeOpen  = 0.0f;
            } else {
                const float u = (cyc - 5.45f) * (1.0f / 1.75f);
                const float look = fastSin(u * 3.1415926f) * (hasLookFish ? (fishLookX * 0.26f) : -0.22f);
                tBodyYaw  = look * 0.4f;
                tHeadYaw  = look;
                tHeadRoll = -look * 0.22f;
                tEyeOpen  = (u > 0.78f && u < 0.90f) ? 0.0f : 0.82f;
                tGazeX    = clampf(look * 1.6f, -0.55f, 0.55f);
                tEarTwL   = (u > 0.30f && u < 0.52f) ? fastSin((u - 0.30f) * 14.0f) * 0.40f : 0.0f;
            }
        }

        if (peek) {
            tEyeOpen = .96f;
            tGazeX = .52f * c.enterDir;
            tHeadRoll = -.24f * c.enterDir;
            tHeadYaw = .18f * c.enterDir;
        } else if (peaceful && c.visit == CatVisit::Wave && c.t >= 2.f && c.t < 5.f) {
            const float wave = fastSin((c.t - 2.f) * 6.283185f);
            tHeadRoll = .16f;
            tEyeOpen = .04f;
            tMouthOpen = .36f;
            tPawLiftR = .68f + .31f * wave;
            tPawReachR = .85f;
            tPawSpread = .6f;
            tPawLiftL = tPawReachL = .12f;
            for (int i = 0; i < 3; ++i) {
                const float beat = 2.25f + i;
                if (c.t - dt < beat && c.t >= beat)
                    spawnBubbleCatFx(2, c.x + 23.f, c.y - 7.f, 7.f, -22.f, 1.45f, 1.f);
            }
        }
        c.sweatAlpha = damp(c.sweatAlpha, wantSweat, 11.0f, dt);

        const float rFast = c.prePop ? 26.0f : 14.0f;
        const float rBody = c.prePop ? 22.0f : (shaking ? 14.0f : 8.5f);
        c.bodyYaw     = damp(c.bodyYaw,     tBodyYaw,   rBody, dt);
        c.bodyPitch   = damp(c.bodyPitch,   tBodyPitch, rBody, dt);
        c.bodyRoll    = damp(c.bodyRoll,    tBodyRoll,  rBody, dt);
        c.headYaw     = damp(c.headYaw,     tHeadYaw,   rFast, dt);
        c.headPitch   = damp(c.headPitch,   tHeadPitch, rFast, dt);
        c.headRoll    = damp(c.headRoll,    tHeadRoll,  rFast, dt);
        c.eyeOpen     = damp(c.eyeOpen,     tEyeOpen,   18.0f, dt);
        c.gazeX       = damp(c.gazeX,       tGazeX,     14.0f, dt);
        c.gazeY       = damp(c.gazeY,       tGazeY,     14.0f, dt);
        c.mouthOpen   = damp(c.mouthOpen,   tMouthOpen, 22.0f, dt);
        c.earTwitchL  = damp(c.earTwitchL,  tEarTwL,    18.0f, dt);
        c.earTwitchR  = damp(c.earTwitchR,  tEarTwR,    18.0f, dt);
        c.earPin      = damp(c.earPin,      tEarPin,    14.0f, dt);
        c.pawLiftL    = damp(c.pawLiftL,    tPawLiftL,  13.0f, dt);
        c.pawLiftR    = damp(c.pawLiftR,    tPawLiftR,  13.0f, dt);
        c.pawReachL   = damp(c.pawReachL,   tPawReachL, 13.0f, dt);
        c.pawReachR   = damp(c.pawReachR,   tPawReachR, 13.0f, dt);
        c.pawSpread   = damp(c.pawSpread,   tPawSpread, 12.0f, dt);
        c.scrunch     = damp(c.scrunch,     tScrunch,   18.0f, dt);
        c.swimStretch = damp(c.swimStretch, 0.0f,       10.0f, dt);
        c.tailCurl    = damp(c.tailCurl,    tTailCurl,   8.0f, dt);

        c.trailAccum += dt;
        if (c.trailAccum >= 0.34f && c.x > 12.0f && c.x < float(W - 12)) {
            c.trailAccum = 0.0f;
            spawnBubbleCatFx(0, c.x + c.recoilX + (catRandf() - 0.5f) * 38.0f,
                             c.y + c.recoilY + 26.0f + catRandf() * 8.0f,
                             (catRandf() - 0.5f) * 7.0f, -15.0f - catRandf() * 14.0f,
                             1.0f + catRandf() * 0.55f, 1.3f + catRandf() * 1.4f);
        }
        if (c.pokeCount == 2u || shaking) {
            c.leakAccum += dt;
            const float interval = shaking ? 0.15f : 0.25f;
            if (c.leakAccum >= interval) {
                c.leakAccum = 0.0f;
                const float ang = -2.5f + catRandf() * 2.0f;
                spawnBubbleCatFx(0, c.x + c.recoilX + fastCos(ang) * 38.0f,
                                 c.y + c.recoilY + fastSin(ang) * 36.0f,
                                 fastCos(ang) * 14.0f, -22.0f - catRandf() * 14.0f,
                                 0.75f + catRandf() * 0.45f, 1.4f + catRandf() * 1.2f);
            }
        }
        // Finish graceful exit once fully off-screen
        if (c.exiting && ((c.enterDir > 0 && c.x > float(W + 56)) || (c.enterDir < 0 && c.x < -56.0f))) {
            c.active = false;
            c.nextIn = 210.0f + float(catRand() % 150u);
            return;
        }
    } else {
        // Post-pop: brief startled recoil -> smooth continuous true-3D turn -> energetic 4-paw doggy-paddle escape!
        c.popAge += dt;
        const float turnP = smstep(0.06f, 0.36f, c.popAge);
        const float targetYaw = c.fleeLeft ? -1.04f : 1.04f;
        c.bodyYaw     = damp(c.bodyYaw,   targetYaw, 10.5f, dt);
        c.bodyPitch   = damp(c.bodyPitch, -0.05f + fastSin(c.t * 16.0f) * 0.06f, 12.0f, dt);
        c.bodyRoll    = damp(c.bodyRoll,  fastSin(c.t * 20.0f) * 0.07f, 14.0f, dt);
        c.headYaw     = damp(c.headYaw,   c.fleeLeft ? 0.14f : -0.14f, 12.0f, dt);
        c.headPitch   = damp(c.headPitch, 0.06f, 12.0f, dt);
        c.headRoll    = damp(c.headRoll,  0.0f,  12.0f, dt);
        c.swimStretch = turnP;
        c.swimPhase  += dt * 19.5f;
        if (c.swimPhase >= 628.31853f) c.swimPhase -= 628.31853f;
        c.eyeOpen     = 1.0f;
        c.mouthOpen   = 1.0f;
        c.earPin      = damp(c.earPin,    0.58f, 12.0f, dt);
        c.scrunch     = damp(c.scrunch,   0.0f,  16.0f, dt);
        c.pawLiftL    = damp(c.pawLiftL,  0.0f,  14.0f, dt);
        c.pawLiftR    = damp(c.pawLiftR,  0.0f,  14.0f, dt);
        c.pawReachL   = damp(c.pawReachL, 0.0f,  14.0f, dt);
        c.pawReachR   = damp(c.pawReachR, 0.0f,  14.0f, dt);
        c.pawSpread   = damp(c.pawSpread, 0.0f,  14.0f, dt);
        c.tailCurl    = damp(c.tailCurl,  0.05f, 10.0f, dt);
        c.tailWag     = c.t * 14.0f;

        const float accelMag = smstep(0.08f, 0.30f, c.popAge) * 145.0f;
        c.vx = clampf(c.vx + (c.fleeLeft ? -accelMag : accelMag) * dt, -155.0f, 155.0f);
        c.x += c.vx * dt;
        c.y += fastSin(c.t * 15.0f) * 22.0f * dt + c.vy * dt;
        c.vy *= std::max(0.0f, 1.0f - dt * 3.8f);
        c.y = clampf(c.y, 64.0f, 158.0f);

        c.trailAccum += dt;
        if (c.trailAccum >= 0.050f && c.x > -60.0f && c.x < float(W + 60)) {
            c.trailAccum = 0.0f;
            const float tailDir = c.fleeLeft ? 1.0f : -1.0f;
            spawnBubbleCatFx(0, c.x + tailDir * (24.0f + catRandf() * 18.0f),
                             c.y + (catRandf() - 0.5f) * 20.0f,
                             tailDir * (14.0f + catRandf() * 20.0f), -14.0f - catRandf() * 24.0f,
                             0.70f + catRandf() * 0.65f, 1.5f + catRandf() * 2.1f);
        }
    }

    // Update Bubble-Cat VFX particles
    bool anyFxAlive = false;
    for (int i = 0; i < BubbleCatState::FxCap; ++i) {
        auto &pt = c.fx[i];
        if (!pt.active) continue;
        pt.life += dt;
        if (pt.life >= pt.maxLife) { pt.active = false; continue; }
        anyFxAlive = true;
        if (pt.kind == 0u) {
            pt.vx *= std::max(0.0f, 1.0f - dt * 2.2f);
            pt.vy = pt.vy * std::max(0.0f, 1.0f - dt * 1.4f) - 18.0f * dt;
            pt.x += pt.vx * dt + fastSin(pt.life * 6.0f + pt.r) * 6.0f * dt;
            pt.y += pt.vy * dt;
        } else if (pt.kind == 1u) {
            pt.vx *= std::max(0.0f, 1.0f - dt * 3.0f);
            pt.vy *= std::max(0.0f, 1.0f - dt * 3.0f);
            pt.x += pt.vx * dt; pt.y += pt.vy * dt;
        } else if (pt.kind == 2u) {
            pt.x += fastSin(pt.life * 5.0f) * 8.0f * dt + pt.vx * dt;
            pt.y += pt.vy * dt;
        } else if (pt.kind == 3u) {
            pt.r += 42.0f * dt;
        } else if (pt.kind == 4u) {
            pt.x += fastSin(pt.life * 3.5f) * 6.0f * dt + pt.vx * dt;
            pt.y += pt.vy * dt;
        }
    }

    // Despawn cleanly once escaped fully off-screen and trailing pop FX finished
    if (c.popped && !anyFxAlive && c.popRingAge < 0.0f &&
        ((c.fleeLeft && c.x < -76.0f) || (!c.fleeLeft && c.x > float(W + 76)))) {
        c.active = false;
        c.nextIn = 210.0f + float(catRand() % 150u);
    }
}


