#include "../src/fish_guide.h"
#include <cstdio>
#include <vector>

static bool writePpm(const char *path, const uint16_t *pixels) {
    FILE *file = fopen(path, "wb");
    if (!file) return false;
    fprintf(file, "P6\n%d %d\n255\n", aquarium::W, aquarium::H);
    for (int i = 0; i < aquarium::W * aquarium::H; ++i) {
        const uint16_t color = pixels[i];
        const unsigned char rgb[] = {static_cast<unsigned char>(((color >> 11) & 31) * 255 / 31),
                                     static_cast<unsigned char>(((color >> 5) & 63) * 255 / 63),
                                     static_cast<unsigned char>((color & 31) * 255 / 31)};
        fwrite(rgb, 1, 3, file);
    }
    return fclose(file) == 0;
}

int main() {
    aquarium::Scene scene;
    std::vector<uint16_t> pixels(aquarium::W * aquarium::H);
    for (int i = 0; i < 100; ++i) scene.step(.033f);
    aquarium::PowerStatus demoPower{3.94f, 75, true, false, false, false, 0.0f};
    aquarium::PowerStatus usbChargePower{4.06f, 75, true, true, false, false, 0.0f};
    aquarium::drawAquarium(pixels.data(), scene, &demoPower);
    if (!writePpm("preview/prototype.ppm", pixels.data())) return 1;

    // Settings menu (Tab 0 with USB charging + Tab 1 Clock & Power) & shutdown animation!
    aquarium::drawSettingsMenu(pixels.data(), scene, usbChargePower, 0, 17 * 60 + 45);
    if (!writePpm("preview/settings-menu.ppm", pixels.data())) return 1;
    scene.applyClockMinutes(17 * 60 + 45, true);
    scene.cycleAutoSleep(); // 5 minutes
    aquarium::drawSettingsMenu(pixels.data(), scene, usbChargePower, 1, 17 * 60 + 45);
    if (!writePpm("preview/settings-tab2.ppm", pixels.data())) return 1;
    aquarium::drawShutdownAnimation(pixels.data(), 0.35f, 1.5f);
    if (!writePpm("preview/shutdown-anim.ppm", pixels.data())) return 1;

    // Coral-peach sunset sky (17:45) + Top-Center Bubble Clock + Seabed Caustics + Starfish Charm + Cave Knock Peek!
    aquarium::Scene sunsetScene(19);
    sunsetScene.applyClockMinutes(17 * 60 + 45, true);
    sunsetScene.unlockCharm(0);
    sunsetScene.equipCharm(1);
    sunsetScene.fish[0].activity = aquarium::FishActivity::Hidden;
    sunsetScene.fish[0].wakeTime = 30.0f;
    for (int i = 0; i < 65; ++i) sunsetScene.step(.1f);
    sunsetScene.tapCave(252.0f, 189.0f);
    for (int i = 0; i < 8; ++i) sunsetScene.step(.05f);
    aquarium::drawAquarium(pixels.data(), sunsetScene, &usbChargePower);
    if (!writePpm("preview/sunset-clock.ppm", pixels.data())) return 1;

    // Pomodoro popup + Horizontal Hourglass Receding Bar coexisting with Clock (14:20) & Temp (14°)!
    aquarium::Scene pomoScene(11);
    pomoScene.applyClockMinutes(14 * 60 + 20, true);
    pomoScene.setLiveWeather(14, aquarium::WeatherKind::Clear);
    pomoScene.startPomodoro(25);
    for (int i = 0; i < 570; ++i) pomoScene.step(1.0f); // ~9.5 min elapsed -> ~62% hourglass sand remaining!
    aquarium::drawAquarium(pixels.data(), pomoScene, &demoPower, aquarium::FishGuide::Popup::Pomodoro);
    if (!writePpm("preview/pomodoro-popup.ppm", pixels.data())) return 1;

    // Sakura Spring Coral Sea theme + 3-star parent with mini baby fish + double-tap glass photo pose!
    aquarium::Scene sakuraScene(7);
    sakuraScene.setTheme(aquarium::TankTheme::Sakura);
    sakuraScene.applyClockMinutes(11 * 60 + 30, true);
    sakuraScene.addAffection(sakuraScene.fish[0].species, 80);
    sakuraScene.addAffection(sakuraScene.fish[2].species, 80);
    for (int i = 0; i < 40; ++i) sakuraScene.step(.1f);
    sakuraScene.triggerInstantSnap();
    sakuraScene.consumeInstantSnap();
    for (int i = 0; i < 12; ++i) sakuraScene.step(.1f);
    aquarium::drawAquarium(pixels.data(), sakuraScene, &demoPower);
    if (!writePpm("preview/theme-sakura.ppm", pixels.data())) return 1;

    // Aurora Deep Sea theme with shimmering emerald-cyan & lavender ribbons!
    aquarium::Scene auroraScene(13);
    auroraScene.setTheme(aquarium::TankTheme::Aurora);
    auroraScene.applyClockMinutes(14 * 60, true);
    for (int i = 0; i < 50; ++i) auroraScene.step(.1f);
    aquarium::drawAquarium(pixels.data(), auroraScene, &demoPower);
    if (!writePpm("preview/theme-aurora.ppm", pixels.data())) return 1;

    // Showcase of ALL 6 brand-new crayon creatures + peeking seabed Garden Eels + Octopus ink puff + Musical Note Bubbles!
    aquarium::Scene palsScene(23);
    palsScene.applyClockMinutes(11 * 60, true);
    palsScene.unlockHidden(2);
    palsScene.unlockHidden(3);
    const uint8_t newSix[6] = {16, 17, 18, 19, 20, 21};
    const float sx[6] = {74, 152, 248, 114, 214, 272};
    const float sy[6] = {88, 134, 108, 72, 74, 146};
    for (int i = 0; i < 6; ++i) {
        palsScene.fish[i].species = newSix[i];
        palsScene.fish[i].activity = aquarium::FishActivity::Swim;
        palsScene.fish[i].x = sx[i];
        palsScene.fish[i].y = sy[i];
        palsScene.fish[i].vx = (i % 2) ? -14.0f : 14.0f;
    }
    palsScene.activeFishCount = 6;
    palsScene.triggerMusicBubbles();
    palsScene.interactFish(74.0f, 88.0f); // Dumbo Octopus pastel galaxy ink puff!
    for (int i = 0; i < 6; ++i) palsScene.step(.08f);
    aquarium::drawAquarium(pixels.data(), palsScene, &demoPower);
    if (!writePpm("preview/new-creatures.ppm", pixels.data())) return 1;

    // Living-Ocean Showcase: Drop-In Wild Guest (aqua sparkle halo + '?'), Gracefully Departing Fish ('♪'),
    // Peacemaker Discus soothing a buddy, and Sakura Axolotl greeting the Sand Crab!
    aquarium::Scene ecoScene(77);
    ecoScene.applyClockMinutes(10 * 60 + 30, true);
    ecoScene.unlockHidden(1);
    ecoScene.fish[0].species = 15; // Sakura Axolotl strolling beside Sand Crab!
    ecoScene.fish[1].species = 9;  // Gentle Peacemaker Discus
    ecoScene.fish[2].species = 3;  // Clownfish near coral anemone
    ecoScene.fish[3].species = 0;  // Goldfish
    for (int i = 0; i < 4; ++i) ecoScene.fish[i].activity = aquarium::FishActivity::Swim;
    ecoScene.fish[0].x = 152; ecoScene.fish[0].y = 178; ecoScene.fish[0].vx = 8;
    ecoScene.fish[0].quirk = aquarium::FishQuirk::AxolotlStroll; ecoScene.fish[0].quirkUntil = ecoScene.time + 3.0f;
    ecoScene.fish[1].x = 198; ecoScene.fish[1].y = 114; ecoScene.fish[1].vx = -12;
    ecoScene.fish[2].x = 84;  ecoScene.fish[2].y = 172; ecoScene.fish[2].vx = -12;
    ecoScene.fish[3].x = 248; ecoScene.fish[3].y = 86;  ecoScene.fish[3].vx = 14;
    ecoScene.activeFishCount = 4;
    ecoScene.removeSpecies(0);          // Goldfish waves goodbye swimming gracefully right with '♪'!
    ecoScene.spawnDropInGuest(17);      // Wild Baby Green Sea Turtle drops in to visit!
    for (int i = 0; i < 24; ++i) ecoScene.step(.08f);
    aquarium::drawAquarium(pixels.data(), ecoScene, &demoPower);
    if (!writePpm("preview/living-ocean-guest.ppm", pixels.data())) return 1;

    // Mega-Puffer 3-Stage Showcase: Giant 2.3x Golden Puffer balloon + Freshly Blasted Congo Puffer Shockwave Ring & Dizzy Stars!
    aquarium::Scene blastScene(55);
    blastScene.applyClockMinutes(11 * 60 + 15, true);
    blastScene.fish[0].species = 6;  // Congo Puffer (detonates with huge shockwave & dizzy stars!)
    blastScene.fish[1].species = 12; // Golden Puffer (giant 2.3x trembling mega-balloon!)
    blastScene.fish[2].species = 1;  // Bystander Blue Tang blown back with '!'
    blastScene.fish[3].species = 3;  // Bystander Clownfish
    for (int i = 0; i < 4; ++i) blastScene.fish[i].activity = aquarium::FishActivity::Swim;
    blastScene.fish[0].x = 108; blastScene.fish[0].y = 124; blastScene.fish[0].vx = 14;
    blastScene.fish[1].x = 224; blastScene.fish[1].y = 112; blastScene.fish[1].vx = -14;
    blastScene.fish[2].x = 158; blastScene.fish[2].y = 136; blastScene.fish[2].vx = -12;
    blastScene.fish[3].x = 68;  blastScene.fish[3].y = 82;  blastScene.fish[3].vx = 12;
    blastScene.activeFishCount = 4;
    blastScene.interactFish(108, 124);
    blastScene.interactFish(224, 112);
    for (int i = 0; i < 8; ++i) blastScene.step(.05f);
    blastScene.interactFish(blastScene.fish[0].x, blastScene.fish[0].y); // charges Congo Puffer
    for (int i = 0; i < 10; ++i) blastScene.step(.05f);                  // BOOM! shockwave + knockback!
    blastScene.interactFish(blastScene.fish[1].x, blastScene.fish[1].y); // Golden Puffer swells to 2.3x mega-balloon!
    for (int i = 0; i < 4; ++i) blastScene.step(.05f);
    aquarium::drawAquarium(pixels.data(), blastScene, &demoPower);
    if (!writePpm("preview/puffer-megablast.ppm", pixels.data())) return 1;

    // 22-Species Personality Theater: Beluga Bubble Ring + Blue Tang '?' + Starlight Jelly Lantern Wave + Koi Zen Ripple + Axolotl Petals + Clinging Seahorse 'zZ'!
    aquarium::Scene castScene(61);
    castScene.applyClockMinutes(15 * 60 + 10, true);
    castScene.unlockHidden(0); castScene.unlockHidden(1); castScene.unlockHidden(2); castScene.unlockHidden(3);
    const uint8_t castSp[6] = {20, 14, 19, 15, 1, 10};
    const float cx[6] = {92, 246, 174, 142, 66, 286};
    const float cy[6] = {92, 86, 142, 176, 146, 154};
    for (int i = 0; i < 6; ++i) {
        castScene.fish[i].species = castSp[i];
        castScene.fish[i].activity = aquarium::FishActivity::Swim;
        castScene.fish[i].x = cx[i]; castScene.fish[i].y = cy[i];
        castScene.fish[i].vx = (i % 2) ? -14.0f : 14.0f;
    }
    castScene.activeFishCount = 6;
    castScene.interactFish(92, 92);   // Beluga Bubble Ring!
    castScene.interactFish(246, 86);  // Starlight Jellyfish lavender lantern wave!
    castScene.interactFish(174, 142); // Tancho Koi double Zen golden ripples!
    castScene.interactFish(142, 176); // Sakura Axolotl pink petals + heart!
    castScene.fish[4].quirk = aquarium::FishQuirk::DoryPause;
    castScene.fish[4].quirkUntil = castScene.time + 2.0f;
    castScene.fish[4].mood = aquarium::FishMood::Question;
    castScene.fish[4].moodUntil = castScene.time + 2.0f;
    castScene.fish[5].quirk = aquarium::FishQuirk::SeahorseCling;
    castScene.fish[5].quirkUntil = castScene.time + 4.0f;
    castScene.fish[5].quirkAnchorX = 286; castScene.fish[5].quirkAnchorY = 154;
    castScene.fish[5].mood = aquarium::FishMood::Sleep;
    castScene.fish[5].moodUntil = castScene.time + 4.0f;
    for (int i = 0; i < 5; ++i) castScene.step(.06f);
    aquarium::drawAquarium(pixels.data(), castScene, &demoPower);
    if (!writePpm("preview/species-theater.ppm", pixels.data())) return 1;

    // Morning sunlit God Rays + swaying Sea Anemone + December Snowflakes + Bubble Clock with real 14°C temp + Starlight Wand!
    aquarium::Scene winterScene(47);
    winterScene.applyCalendarDate({2026, 12, 19});
    winterScene.applyClockMinutes(9 * 60 + 25, true);
    winterScene.setLiveWeather(14, aquarium::WeatherKind::Clear);
    winterScene.triggerDailyGreeting();
    winterScene.tapAnemone(76.0f, 212.0f);
    for (int i = 0; i < 16; ++i) {
        winterScene.stirWater(164.0f, 118.0f);
        winterScene.step(.1f);
    }
    aquarium::drawAquarium(pixels.data(), winterScene, &demoPower);
    if (!writePpm("preview/godrays-anemone-snow.ppm", pixels.data())) return 1;

    // On-demand Wi-Fi Syncing Overlay preview!
    aquarium::drawSyncingOverlay(pixels.data(), 1.4f);
    if (!writePpm("preview/sync-overlay.ppm", pixels.data())) return 1;

    // Pure Viewing Mode (ClockOnly) + subtle corner Glass Mist condensation ready to wipe!
    aquarium::Scene pureScene(31);
    pureScene.applyClockMinutes(15 * 60 + 20, true);
    pureScene.setPureView(aquarium::PureViewMode::ClockOnly);
    pureScene.spawnGlassMist();
    for (int i = 0; i < 30; ++i) pureScene.step(.1f);
    aquarium::drawAquarium(pixels.data(), pureScene, &demoPower);
    if (!writePpm("preview/pure-view-mist.ppm", pixels.data())) return 1;

    // Night / quiet mode preview with bioluminescent fireflies and sleeping zZz.
    aquarium::Scene nightScene(17);
    nightScene.setQuiet(true, true);
    nightScene.setDaylight(0.0f);
    for (int i = 0; i < 240; ++i) nightScene.step(.1f);
    aquarium::drawAquarium(pixels.data(), nightScene);
    if (!writePpm("preview/night-mode.ppm", pixels.data())) return 1;

    // Interaction showcase: open pearl clam, rising big bubbles, pop burst, crab, puffed puffer, peeking fish!
    aquarium::Scene actionScene(7);
    actionScene.tapClam(148, 212);
    for (int i = 0; i < 16; ++i) actionScene.step(.1f);
    actionScene.popBubble(148, 175, 35.0f);
    actionScene.fish[0].species = 6; // congo puffer
    actionScene.fish[0].x = 108;
    actionScene.fish[0].y = 110;
    actionScene.fish[0].vx = 12;
    actionScene.interactFish(108, 110);
    actionScene.fish[1].species = 3; // clownfish peeking from left grass
    actionScene.fish[1].activity = aquarium::FishActivity::PeekGrass;
    actionScene.fish[1].grassPatch = 0;
    actionScene.fish[1].x = 44 + 14;
    actionScene.fish[1].y = 184;
    actionScene.fish[1].wakeTime = 20;
    actionScene.fish[2].species = 0; // goldfish happy tapped
    actionScene.fish[2].x = 205;
    actionScene.fish[2].y = 82;
    actionScene.fish[2].vx = -14;
    actionScene.interactFish(205, 82);
    actionScene.stirWater(70, 75);
    actionScene.stirWater(82, 72);
    actionScene.stirWater(96, 68);
    actionScene.endStir();
    actionScene.scatterFood(195, 68);
    actionScene.feed(actionScene.fish[3].x, actionScene.fish[3].y);
    actionScene.addAffection(actionScene.fish[2].species, 80); // 3-star mini-crown!
    actionScene.unlockHidden(0); // Starlight Jellyfish unlocked + celebration banner
    actionScene.spawnVisitor(1); // Sakura Axolotl swimming across!
    actionScene.setTilt(0.45f, -0.10f);
    actionScene.setBrightnessNormalized(0.55f);
    for (int i = 0; i < 6; ++i) actionScene.step(.05f);
    aquarium::drawAquarium(pixels.data(), actionScene, &demoPower, aquarium::FishGuide::Popup::Brightness);
    if (!writePpm("preview/puffer-interaction.ppm", pixels.data())) return 1;
    actionScene.setVolume(70);
    aquarium::drawAquarium(pixels.data(), actionScene, &demoPower, aquarium::FishGuide::Popup::Volume);
    if (!writePpm("preview/volume-popup.ppm", pixels.data())) return 1;

    // Magical Wonders visual showcases!
    // 1) Deep-ocean gentle blue whale + companion minnows!
    aquarium::Scene whaleScene(9);
    whaleScene.spawnWonder(aquarium::WonderType::Whale);
    for (int i = 0; i < 115; ++i) whaleScene.step(.1f);
    aquarium::drawAquarium(pixels.data(), whaleScene, &demoPower);
    if (!writePpm("preview/wonder-whale.ppm", pixels.data())) return 1;

    // 2) Rare retro yellow mini-submarine with warm headlamp beam + bubble trail!
    aquarium::Scene subScene(15);
    subScene.spawnWonder(aquarium::WonderType::Submarine);
    for (int i = 0; i < 85; ++i) subScene.step(.1f);
    aquarium::drawAquarium(pixels.data(), subScene, &demoPower);
    if (!writePpm("preview/wonder-submarine.ppm", pixels.data())) return 1;

    // 3) Nighttime Q-version crayon Mermaid peeking & blowing kiss hearts!
    aquarium::Scene mermaidScene(21);
    mermaidScene.setQuiet(true, true);
    mermaidScene.setDaylight(0.0f);
    mermaidScene.spawnWonder(aquarium::WonderType::Mermaid);
    for (int i = 0; i < 36; ++i) mermaidScene.step(.1f);
    mermaidScene.tapMermaid(78, 122);
    mermaidScene.tapMermaid(aquarium::W - 78, 122);
    for (int i = 0; i < 3; ++i) mermaidScene.step(.08f);
    aquarium::drawAquarium(pixels.data(), mermaidScene, &demoPower);
    if (!writePpm("preview/wonder-mermaid.ppm", pixels.data())) return 1;

    // 4) Nighttime Moonlight Shafts & Glowing Moon-Jellyfish School!
    aquarium::Scene moonScene(25);
    moonScene.setQuiet(true, true);
    moonScene.setDaylight(0.0f);
    moonScene.spawnWonder(aquarium::WonderType::MoonJellies);
    for (int i = 0; i < 70; ++i) moonScene.step(.1f);
    aquarium::drawAquarium(pixels.data(), moonScene, &demoPower);
    if (!writePpm("preview/wonder-moon-jellies.ppm", pixels.data())) return 1;

    // 5) Post-Rain Sunbeams & Pastel Underwater Rainbow + Drift Bottle & Starlight Pellets!
    aquarium::Scene rainbowScene(29);
    rainbowScene.spawnWonder(aquarium::WonderType::Bottle);
    for (int i = 0; i < 55; ++i) rainbowScene.step(.1f);
    for (int x = 40; x <= aquarium::W - 40; x += 12) {
        if (rainbowScene.tapBottle(float(x), 103.0f)) break;
    }
    rainbowScene.spawnWonder(aquarium::WonderType::RainRainbow);
    for (int i = 0; i < 275; ++i) rainbowScene.step(.1f);
    aquarium::drawAquarium(pixels.data(), rainbowScene, &demoPower);
    if (!writePpm("preview/wonder-rainbow.ppm", pixels.data())) return 1;

    // 6) Graceful Manta Ray + Drift Bottle floating untouched!
    aquarium::Scene mantaScene(33);
    mantaScene.spawnWonder(aquarium::WonderType::Manta);
    for (int i = 0; i < 95; ++i) mantaScene.step(.1f);
    aquarium::drawAquarium(pixels.data(), mantaScene, &demoPower);
    if (!writePpm("preview/wonder-manta.ppm", pixels.data())) return 1;

    // 7) Gentle Rain Ripples + Drift Bottle preview!
    aquarium::Scene rainScene(37);
    rainScene.spawnWonder(aquarium::WonderType::RainRainbow);
    for (int i = 0; i < 70; ++i) rainScene.step(.1f);
    aquarium::drawAquarium(pixels.data(), rainScene, &demoPower);
    if (!writePpm("preview/wonder-rain.ppm", pixels.data())) return 1;

    // 8) Floating Drift Bottle preview!
    aquarium::Scene bottleScene(41);
    bottleScene.spawnWonder(aquarium::WonderType::Bottle);
    for (int i = 0; i < 65; ++i) bottleScene.step(.1f);
    aquarium::drawAquarium(pixels.data(), bottleScene, &demoPower);
    if (!writePpm("preview/wonder-bottle.ppm", pixels.data())) return 1;

    // Guide showcase scene: Starlight Jellyfish unlocked (3 stars, in tank), Sakura Axolotl locked mystery clue,
    // plus rich Wonder Scrapbook (Page 16) and Seabed Charm Shelf (Page 17).
    aquarium::Scene guideScene(7);
    guideScene.addAffection(0, 80);
    guideScene.addAffection(3, 50);
    guideScene.addAffection(6, 20);
    guideScene.unlockHidden(0);
    guideScene.unlockHidden(2);
    guideScene.unlockHidden(3);
    guideScene.addAffection(14, 80);
    guideScene.inviteSpecies(14);
    guideScene.wonderCounts[0] = 3; // Whale
    guideScene.wonderCounts[1] = 2; // Manta
    guideScene.wonderCounts[3] = 1; // Mermaid
    guideScene.wonderCounts[5] = 4; // Bottle
    guideScene.wonderCounts[6] = 2; // RainRainbow
    guideScene.unlockCharm(0); // Starfish
    guideScene.unlockCharm(1); // Shell
    guideScene.unlockCharm(3); // MiniBottle
    guideScene.equipCharm(1);  // Starfish placed on seabed
    guideScene.applyCalendarDate({2026, 12, 19});
    guideScene.companionDays = 18;
    guideScene.meals = 126;
    guideScene.focusSessions = 9;
    guideScene.mistCleans = 5;
    guideScene.setLiveWeather(14, aquarium::WeatherKind::Clear);
    for (unsigned i = 0; i < aquarium::GuidePageCount; ++i) {
        char path[40];
        snprintf(path, sizeof(path), "preview/guide-%u.ppm", i);
        aquarium::drawFishGuide(pixels.data(), i, .7f, -999, &guideScene, i == 6 ? 1.2f : 0.0f);
        if (!writePpm(path, pixels.data())) return 1;
    }
    // Interactive Wonder Scrapbook states: unseen clue & seen replay button!
    aquarium::drawFishGuide(pixels.data(), aquarium::WonderScrapbookPage, .7f, -999, &guideScene, 0.0f, 2);
    if (!writePpm("preview/guide-16-clue.ppm", pixels.data())) return 1;
    aquarium::drawFishGuide(pixels.data(), aquarium::WonderScrapbookPage, .7f, -999, &guideScene, 0.0f, 0);
    if (!writePpm("preview/guide-16-replay.ppm", pixels.data())) return 1;
}
