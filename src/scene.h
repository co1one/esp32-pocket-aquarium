#pragma once
#include <stddef.h>
#include <stdint.h>
#include "daylight.h"

namespace aquarium {
constexpr int W = 320, H = 240, N = 8, MinFishCount = 2, MAX_FOOD = 18;
constexpr int LegacySpeciesCount = 16;
constexpr int SpeciesCount = 18, HiddenSpeciesCount = 4;
constexpr int TotalSpeciesCount = SpeciesCount + HiddenSpeciesCount; // 22 species!
constexpr int LegacyWonderKindCount = 7;
constexpr int LegacyWonderKindCountV2 = 8;
constexpr int WonderKindCount = 9; // Whale, Manta, Sub, Mermaid, MoonJellies, Bottle, RainRainbow, BlueTears, Lanternfish
constexpr int SeabedCharmCount = 4;
constexpr int TankThemeCount = 4;
constexpr int MaxBabyFish = 2;
constexpr int GardenEelCount = 3;
constexpr int GlassMistPatches = 2;
constexpr int InkPuffCapacity = 4;
constexpr int CaveCapacity = 2;
constexpr int WonderScrapbookPage = TotalSpeciesCount;     // page 22
constexpr int CharmShelfPage = TotalSpeciesCount + 1;      // page 23
constexpr int ArchivePage = TotalSpeciesCount + 2;         // page 24 (Companion Archive!)
constexpr int GuidePageCount = TotalSpeciesCount + 3;      // 25 pages total

// Preserve original species IDs 0..15 for seamless NVS migration!
// Hidden species occupy IDs: 14 (Starlight Jelly), 15 (Sakura Axolotl), 20 (Beluga), 21 (Sea Angel).
constexpr int hiddenSlotForSpecies(unsigned id) {
    return id == 14 ? 0 : id == 15 ? 1 : id == 20 ? 2 : id == 21 ? 3 : -1;
}
constexpr uint8_t speciesForHiddenSlot(unsigned slot) {
    return slot == 0 ? 14 : slot == 1 ? 15 : slot == 2 ? 20 : slot == 3 ? 21 : 0;
}
constexpr uint8_t DayMinBrightness = 30, DayMaxBrightness = 100;
constexpr uint8_t NightMinBrightness = 6, NightMaxBrightness = 32, NightDefaultBrightness = 18;
constexpr uint8_t DefaultVolume = 50;
constexpr int GrassPatchCount = 2;
constexpr int MealHeartCapacity = 20;
constexpr int BigBubbleCapacity = 12;
constexpr int PopBurstCapacity = 8;
constexpr int TrailCapacity = 18;
constexpr int SoundEventCapacity = 8;

enum class SoundEvent : uint8_t {
    None, TapWater, ScatterFood, FeedEat, BubblePop,
    PufferPuff, PufferJet, PufferBlast, BoxfishBubbles, BelugaRing, TangZip,
    FishHappy, ClamOpen, CrabShy, Shake, Discovery, Shutdown,
    WhaleSong, MermaidChime, BottleOpen, CaveKnock, SandDrop, ChimeBell, GlassTap,
    MistWipe, OctopusInk,
    PomodoroDone, WonderManta, WonderSub, LuckyPearl, HydrateCue, SurfaceKiss, BlueTears,
    VortexSwirl, BubbleComboMax,
    GiggleBubbles, CuteBurp, FlipWhoosh, PetPurr, HuffPout, KeepyBoop, ShutterClick,
    SunriseAlarm, ChimeConcert, DistantThunder,
    BloomChime, LeafTrim, EggLay, EggHatch, WaterLap,
    MusicNote0, MusicNote1, MusicNote2, MusicNote3, MusicNote4, MusicNote5, MusicNote6, MusicNote7,
    TurntableTick, SeahorseSlurp, BabyGiggle
};

enum class FishMood : uint8_t {
    None = 0,
    Question,  // '?' — Blue Tang Dory moment / Gourami curiosity
    Surprised, // '!' — Blown by puffer blast / startled by Betta flare
    Note,      // '♪' — Beluga bubble ring / joyful humming
    Sleep,     // 'zZ' — Seahorse grass nap / Coral Puffer snooze
    Dizzy,     // '✦' — Puffer dizzy stars after mega-blast jet flight
    Heart,     // '♥' — Extra affectionate blush moment
    Hungry,    // Mini food-bowl bubble when tummy rumbles (>=0.76 hunger)
    Grumpy,    // '💢' — Adorable chibi huff/pout after 3-tap teasing or squabble!
};

enum class TouchZone : uint8_t {
    None = 0,
    Head,
    Belly,
    Tail,
    Body,
};

enum class FishQuirk : uint8_t {
    None = 0,
    DoryPause,
    SurfaceBreath,
    TerritorialFlare,
    SeahorseCling,
    TurtleTuck,
    AxolotlStroll,
    GouramiExplore,
    NeonFlash,
    GuppyWaltz,
    GoldfishSpin,
    ClownAnemone,
    JellyPulse,
    AngelHeart,
    KoiZen,
    DiscusParade,
    BoxfishHover,
    SurfaceKiss,
    HeadPet,
    BellyTickle,
    TailBoop,
    SulkyPout,
    LoopRoll,
    TailChase,
    BellyFloat,
    YawnStretch,
    ChaseOwnBubble,
    TrainFollow,
    TagRunner,
    TagChaser,
    Squabble,
    CrabTease,
    PlantWeave,
    Sunbathe,
    BestieSwim,
    BubbleElevator,
    ParadeSwim,
    RingDive,
    NoseKiss,
    HorizontalTwirl,
    FigureEight,
    DolphinArc,
    SpyHop,        // v29.0 Curious vertical head-up dolphin spy-hop + 3 playful cheek bubbles!
    SpiralClimb,   // v29.0 Graceful 3D spiral ascent from seabed to surface with trailing bubble ribbon!
    SideWaveDance, // v29.0 Joyful front-glass puppy-tail wiggle dance with rosy blush & floating heart!
    TailSplash,    // v29.7 Playful surface-crest tail-flick splash crown + ripple + gentle water kiss!
    AnemoneSnuggle,// v29.7 Cozy clownfish / reef-fish cuddle dive into swaying pink sea anemone tentacles!
    AngelGlide,    // v40.0 Angelfish regal slow-mo 3D vertical sail-display flourish!
    SeahorseTwirl, // v40.0 Seahorse joyful 3D vertical 360-deg spiral twirl + bubble tower!
    BelugaRingBow, // v40.0 Baby Beluga front-glass 3D pitch bow + mouth-pucker expanding bubble ring!
    OctoJetPeek,   // v40.0 Coral Octopus tentacles-first jet hop holding 3/4-front eye contact + galaxy ink!
};

enum class BigClockStyle : uint8_t {
    Classic = 0,      // Rounded translucent underwater bubble clock
    FlipClock = 1,    // Retro storybook split-flap desk flip cards
    MinimalAmber = 2, // Ultra-calm low-blue-light bedside dim amber clock
    AnalogDial = 3,   // Translucent submerged Scandinavian analog clock with sweeping second hand!
};

enum class AmbientMode : uint8_t {
    Off = 0,
    OceanFlow = 1,   // Warm soothing underwater flow & distant bubbles
    RainNight = 2,   // Continuous gentle raindrop patter on water surface
    MusicBox = 3,    // Slow pentatonic underwater music-box lullaby
    CrystalBowl = 4, // Ethereal underwater singing crystal bowl + deep slow tide
    Jukebox = 5,     // Hi-Fi FFat onboard audio jukebox (Ukulele/Rhodes/Marimba or user custom upload!)
};

enum class PureViewMode : uint8_t {
    Off = 0,        // Normal always-visible top bar
    ClockOnly = 1,  // Hide left/right icons; keep top-center bubble clock
    FullClean = 2,  // Hide all top bar icons for pure picture-book frame
    BigClock = 3,   // Translucent minimalist desk big clock / bedside night clock floating behind fish!
    Nightlight = 4, // Ultra-calm bedside breathing micro-nightlight (~15 FPS power-saving glow!)
};

enum class TankTheme : uint8_t {
    Sunlit = 0, // Default warm sunlit shallow ocean
    Sakura = 1, // Pastel rose-peach spring coral sea with gentle floating petals
    Aurora = 2, // Crystal teal-indigo deep sea with swaying northern-lights ribbons
    Amber = 3,  // Warm honey-amber lo-fi sunset café reef with golden dust & mellow kalimba!
};

enum class EcoPreset : uint8_t {
    Reef = 0,      // Sunlit + OceanFlow + classic tropical coral reef roster
    SakuraKoi = 1, // Sakura + MusicBox + koi/goldfish/betta/octopus/axolotl roster
    AuroraIce = 2, // Aurora + RainNight + neon/discus/jellyfish/beluga/sea-angel roster
    Custom = 3,    // User customized theme, soundscape, or fish roster away from preset (kept at 3 for NVS compat!)
    AmberCafe = 4, // Amber + MusicBox + warm sunset golden/coral fish roster!
};

enum class SyncBanner : uint8_t {
    None = 0,
    SyncOk = 1,
    SyncFail = 2,
    NeedWifi = 3,
};

enum class FishActivity : uint8_t {
    Swim, EnterCave, Hidden, LeaveCave,
    EnterGrass, HiddenGrass, PeekGrass, LeaveGrass,
};

enum class WonderType : uint8_t {
    None = 0,
    Whale,       // Deep-ocean gentle blue whale + companion minnows + whale song
    Manta,       // Deep-ocean graceful manta ray gliding slowly
    Submarine,   // Rare retro yellow mini-submarine + warm headlamp cone + bubble trail
    Mermaid,     // Night-only chibi crayon mermaid peeking near glass, tap/kiss/shake reactive
    MoonJellies, // Night-only moonlight shafts + drifting glowing moon-jellyfish school
    Bottle,      // Daytime floating corked drift bottle -> starlight double-affection pellets & charm
    RainRainbow, // Gentle surface rain ripples + raindrops + post-rain sunbeam & underwater rainbow
    BlueTears,   // Night-only bioluminescent ice-cyan ocean wave + fish/finger starlight trails!
    Lanternfish, // Night-only glowing baby lanternfish visitor (dynamic 3-color underwater light!)
};

enum class BreedingStyle : uint8_t {
    None = 0,          // Broadcast spawner / already-baby mammal or sea turtle / polyp jellyfish
    GrassEggs = 1,     // Classic seagrass translucent dewdrop clutch (Goldfish, Koi, Angelfish, Discus, Axolotl, Neon Tetra)
    BubbleNest = 2,    // Floating iridescent surface bubble nest (Betta, Pearl Gourami)
    AnemoneOrCave = 3, // Warm coral-orange clutch nestled by Anemone base or Cave lip + active fanning guard (Clownfish)
    CaveEggs = 4,      // Hanging pearl cluster / cave doorway stone clutch (Octopus, Puffers)
    Livebearer = 5,    // Direct live-birth fry ("百万鱼" Guppy — skips eggs, can birth cheerful twins!)
    PouchBirth = 6,    // Dad brooding-pouch / tail-brood direct birth! (Seahorse, Ice Leafy Seadragon)
};

enum class BabyFollowStyle : uint8_t {
    None = 0,          // Does not spawn a 3-star companion baby
    Trail = 1,         // Classic cheerful mini follower behind parent
    SideHug = 2,       // Discus (#9) iconic snug flank-hugging baby swim
    SchoolMate = 3,    // Neon Tetra (#7) tight parallel schooling offset alongside parent
    AnemoneStay = 4,   // Clownfish (#3) playful baby that orbits parent & peeks around Anemone
};

enum class EggNestKind : uint8_t {
    Grass = 0,         // Seagrass patch 0 or 1
    BubbleNest = 1,    // Floating surface bubble nest right beneath water meniscus
    Anemone = 2,       // Nestled beside swaying pink Anemone
    Cave = 3,          // Hanging under Stone Cave arch (Octopus) or beside Stone Cave doorway (Puffers / Clownfish fallback)
};

struct Fish {
    float x, y, vx, phase, vy, hunger;
    uint8_t species;
    FishActivity activity = FishActivity::Swim;
    float nextRest = 0;
    float wakeTime = 0;
    bool hiding = false;
    float fedUntil = 0;
    int8_t grassPatch = -1;
    uint8_t grassSlot = 0;
    float puff = 0, puffHold = 0;
    uint8_t puffLevel = 0;
    float puffJetUntil = 0;
    float puffBlastAt = 0;
    float dizzyUntil = 0;
    float reactionUntil = 0, scareUntil = 0;
    float petCooldown = 0;
    float socialUntil = 0;
    int8_t buddyIndex = -1;
    FishMood mood = FishMood::None;
    float moodUntil = 0;
    FishQuirk quirk = FishQuirk::None;
    float quirkUntil = 0;
    float quirkTimer = 4.0f;
    float quirkAnchorX = 0, quirkAnchorY = 0;
    float lastTapAt = -10.0f;
    float edgeOffset = 0.0f; // Smooth visual slide-in from off-screen edge while keeping x in [18, 302]!
    float facing = 1.0f;     // Smooth 2.5D horizontal turnaround state in [-1, +1]
    float chewUntil = 0.0f;  // Cute eating mouth-chew animation timer right after nibbling a pellet
    float fullUntil = 0.0f;  // Satisfied stuffed/burp food-coma timer when fed very full
    float starveTimer = 0.0f;// Tracks prolonged extreme hunger (>=0.94) for gentle crown/affection decay
    bool peekFront = false;  // Randomly peeks straight out with front-facing eyes vs side-profile in grass!
    float swimEffort = 0.25f;// Propulsion intensity [0..1] coupling tail beat speed & amplitude to effort
    float smoothPitch = 0.0f;// Smoothly interpolated body pitch tilt (no snappy flips on vy/turn!)
    float turnWhip = 0.0f;   // Turnaround caudal tail-whip follow-through impulse [-1..+1]
    float eatOpen = 0.0f;    // Anticipatory open-mouth factor [0..1] while lunging at target pellet
    float chompPulse = 0.0f; // Juicy squash-and-stretch chomp recoil timer [0..0.28s] right on bite
    float gaitPhase = 0.0f;  // Per-fish biological burst-and-coast / jet / flipper propulsion clock
    float finDrag = 0.0f;    // Velocity-lagged trailing inertia [-1..+1] for silk veils, fronds & tentacles
    float cStartTimer = 0.0f;// Snappy 0.14s C-Start coil-and-launch recoil on tap / startle / lunge
    float cStartDir = 1.0f;  // Direction of C-Start launch impulse
    float breathePhase = 0.0f;// Calm gill-breathing & water-sip cadence clock
    float sipUntil = 0.0f;   // Cute brief calm water-sip mouth flicker timer
    float glassPeekUntil = 0.0f; // Curious close-to-glass 1.09x depth approach looking right at user!
    float napPose = 0.0f;    // Smooth [0..1] blend into species-specific sleepy/stuffed resting pose
    uint8_t tapStreak = 0;   // Rapid consecutive tap streak for 3-tap easter eggs
    uint8_t lastTouchZone = 0; // Last touched Fish TouchZone (Head/Belly/Tail/Body)
    float rollAngle = 0.0f;  // 2D rotation radians for 360° barrel rolls, flips & dreamy floats
    float giggleUntil = 0.0f;// Belly-tickle playful shimmy wiggle timer
    float petBlissUntil = 0.0f; // Continuous gentle finger-petting cozy bliss timer
    float camoUntil = 0.0f;  // Coral Octopus shy translucent pastel camouflage timer
    float crownGlintUntil = 0.0f; // 3-star golden crown sparkle glint timer
    float tailLookBackAt = 0.0f; // Moment when tail-booped fish whips around to stare back with '?'
    bool quirkMidFired = false;  // Tracks one-shot midpoint cues (burp bubble, yawn bubble, bubble pop)
    float z = 0.52f;             // Continuous 3D depth in [0.0=far back .. 1.0=front glass]
    float zTarget = 0.52f;       // Smooth target 3D depth for organic weaving between foliage layers
    float zVel = 0.0f;           // v30.0 Smooth Z-axis cruising velocity for 3D keystone perspective warp
    float yaw3D = 0.0f;          // v31.0 Continuous 360-deg 3D yaw (0=+X right, +pi/2=front glass, pi=-X left, -pi/2=away)
    float bankRoll = 0.0f;       // v31.0 Organic gentle 3D banking lean into turns
    float nextZChange = 3.5f;    // Countdown until next gentle 3D depth cruise change
    float morningYawnAt = 0.0f;  // v24.0 Staggered morning wake-up yawn & stretch ritual timestamp
    uint8_t trickVariant = 0;    // v25.2 Per-trick direction/style variant (0=up/CW, 1=down/CCW)
    int8_t turnSide = 1;         // v30.0 +1=near-turn toward front glass (3/4 face), -1=far-turn into deep tank
    float trickAnchorZ = 0.52f;  // Starting Z-depth anchor for 3D horizontal left-right twirls
    float trickStartDir = 1.0f;  // Locked initial heading (+1/-1) during left-right horizontal turns
};
struct Food {
    float x, y;
    bool active;
    int8_t owner = -1;
    float drift = 0, sink = 13, readyAt = 0;
    float settledAt = -1;
    bool starlight = false;
    float nudgeCooldown = 0;
    bool fairy = false; // Iridescent rainbow fairy treat -> triggers 360° flip + rainbow hearts + full energy!
    bool inAir = false; // v29.5 Dropped above tilted waterline: accelerates through air and plops into surface!
    uint8_t zQ = 148;   // v40.0 Quantized 3D depth Z in [0..255] -> [0.0..1.0] (uses tail padding: +0 B DRAM!)
    float depthZ() const { return float(zQ) * (1.0f / 255.0f); }
    void setDepthZ(float z) {
        const float cz = z < 0.0f ? 0.0f : (z > 1.0f ? 1.0f : z);
        zQ = static_cast<uint8_t>(cz * 255.0f + 0.5f);
    }
};

class Scene {
public:
    Fish fish[N];
    Food food[MAX_FOOD]{};
    float time = 0;
    uint32_t meals = 0;
    uint32_t bubblesPopped = 0;
    uint32_t clamOpens = 0;
    uint32_t crabTaps = 0;
    uint32_t anemoneTaps = 0;
    uint32_t pets = 0;
    uint32_t wondersSeen = 0;
    uint32_t bottlesOpened = 0;
    uint32_t mermaidGreets = 0;
    uint32_t socialMoments = 0;
    static constexpr int8_t InvalidTempC = -128;
    uint32_t focusSessions = 0;
    uint32_t totalFocusMinutes = 0;
    uint16_t todayFocusCount = 0;
    uint32_t todayFocusDate = 0;
    uint32_t photoCalls = 0;
    uint32_t mistCleans = 0;
    uint16_t companionDays = 1;
    uint32_t lastDateCode = 0;
    bool statsDirty = false;
    uint8_t unlockedHidden = 0;
    uint8_t affection[TotalSpeciesCount]{};
    uint8_t activeFishCount = N;
    bool customRoster = false;
    bool collectionDirty = false;
    bool growthDirty = false;
    enum class GrowthStage : uint8_t {
        Juvenile = 0, // 0..19   幼鱼
        Young    = 1, // 20..49  少年
        Adult    = 2, // 50..84  成年
        Elder    = 3, // 85..100 大鱼
    };
    enum class BodyCondition : uint8_t {
        Slim     = 0, // 0..32   偏瘦
        Balanced = 1, // 33..67  匀称
        Chubby   = 2, // 68..100 圆滚滚
    };
    uint8_t wonderCounts[WonderKindCount]{};
    uint8_t unlockedCharms = 0; // bit 0..3 -> Starfish, Shell, Clover, MiniBottle
    uint8_t equippedCharmsMask = 0; // v27.0 4-bit mask: place 0..4 unlocked charms simultaneously!
    uint8_t equippedCharm = 0;  // Legacy mirror: first placed charm (1..4) or 0
    bool wonderDirty = false;
    bool layoutDirty = false;
    bool sceneryDirty = false;
    enum SeabedPropBit : uint8_t {
        PropCrab     = 1u << 0, // 0: 小螃蟹
        PropHermit   = 1u << 1, // 1: 小寄居蟹
        PropSnail    = 1u << 2, // 2: 黄金小螺
        PropEels     = 1u << 3, // 3: 花园鳗
        PropClam     = 1u << 4, // 4: 珍珠贝壳
        PropAnemone  = 1u << 5, // 5: 珊瑚海葵
        PropChest    = 1u << 6, // 6: 沉船宝箱
        PropAirStone = 1u << 7, // 7: 氧气石
    };
    static constexpr uint8_t AllSeabedPropsMask = 0xFFu;
    explicit Scene(uint32_t seed = 0x1d5a0be5);
    static size_t fishSpriteCachePixels();
    static size_t propSpriteCachePixels();
    static constexpr size_t ActiveFishSramPixels = 8500; // Fits worst-case 8 largest active species (~34 KB SRAM)
    static size_t hotPropSramPixels();                   // Row-trimmed 4 largest props: cave, grass_l, grass_r, waterweed (~42 KB SRAM)
    void setFishSpriteCache(uint32_t *buffer, size_t capacityPixels);
    void setPropSpriteCache(uint32_t *buffer, size_t capacityPixels);
    void setActiveFishSramCache(uint32_t *buffer, size_t capacityPixels);
    void setHotPropSramCache(uint32_t *buffer, size_t capacityPixels);
    void step(float dt);
    void stepBackgroundOnly(float dt);
    void rebaseTimeClock(float shift = 86400.0f);
    uint32_t clockRebaseCount() const { return clockRebases; }
    void draw(uint16_t *pixels, bool includeHearts = true, bool cleanSnapshot = false) const;
    void drawPolaroidBorderOverlay(uint16_t *pixels) const;
    float lotusBaseX() const { return tankTheme == TankTheme::Aurora ? 222.0f : 86.0f; }
    void drawHearts(uint16_t *pixels) const;
    bool isUnlocked(unsigned id) const;
    bool isInTank(unsigned id) const;
    bool isPinned(unsigned id) const;
    bool togglePinned(unsigned id);
    uint32_t pinnedMask() const { return pinnedSpeciesMask; }
    void setPinnedMask(uint32_t mask) { pinnedSpeciesMask = mask & ((1u << TotalSpeciesCount) - 1u); }
    bool pinnedDirty = false;
    enum DailyGoalBit : uint8_t {
        DailyFeed = 1u << 0,
        DailyPlay = 1u << 1,
        DailyFocusOrClam = 1u << 2,
        DailyFireworkDone = 1u << 3,
    };
    uint8_t dailyGoalMask() const { return dailyGoals; }
    uint32_t dailyGoalDate() const { return dailyGoalDateCode; }
    void restoreDailyGoals(uint32_t dateCode, uint8_t mask);
    void completeDailyGoal(uint8_t bit);
    bool dailyGoalsAllDone() const { return (dailyGoals & 0x07u) == 0x07u; }
    bool dailyGoalBannerActive() const { return time < dailyGoalBannerUntil; }
    bool dailyGoalsDirty = false;
    float currentLunarPhase() const { return lunarPhaseForDate(calDate); }
    HolidayKind currentHoliday() const { return holidayForDate(calDate); }
    SeasonKind seasonKind() const { return seasonForDate(calDate); }
    unsigned fishCount() const { return activeFishCount; }
    bool hasActiveFood() const {
        for (int i = 0; i < MAX_FOOD; ++i) {
            if (food[i].active) return true;
        }
        return false;
    }
    struct DrawProfile {
        uint32_t (*nowUs)() = nullptr;
        uint32_t bgCopyUs = 0, atmoUs = 0, causticMoonUs = 0, midPropsUs = 0, seabedPropsUs = 0;
        uint32_t fishUs = 0, babyUs = 0, fgWorldUs = 0;
        uint8_t bgRebaked = 0, fishLogged = 0;
        uint8_t fishSp[12]{};
        uint32_t fishEachUs[12]{};
        // Sub-stage breakdown of first bilateral 3D fish (drawCute3DBody) during one-shot 'B' probe!
        uint8_t subFishSp = 255;
        uint32_t subZInitUs = 0, subBodyUs = 0, subFaceUs = 0, subTailUs = 0, subDfinUs = 0, subPecUs = 0;
        uint32_t subMidVeilUs = 0, subMidKelpUs = 0, subMidLmUs = 0, subMidCaveUs = 0;
    };
    static void setDrawProfile(DrawProfile *prof);
    uint8_t affectionStars(unsigned id) const;
    void addAffection(unsigned id, uint8_t amount);
    void decayAffection(unsigned id, uint8_t amount, uint8_t floorScore = 20);
    bool isLateNightAwake() const;
    bool isFishFull(unsigned idx) const { return idx < activeFishCount && time < fish[idx].fullUntil; }
    bool allSwimmingFishFull() const;
    bool isCrabFull() const { return time < crabFullUntil; }
    bool mistBonusActive() const { return time < mistBonusUntil; }
    bool attentionBegActive() const { return begAttentionIdx >= 0 && time < begAttentionUntil; }
    uint32_t lastFedDate() const { return lastFedDateCode; }
    void setLastFedDate(uint32_t dateCode) { lastFedDateCode = dateCode; }
    bool lastFedDirty = false;
    void setDigestStamp(uint32_t dateCode, int16_t clockMinutes);
    uint32_t digestDate() const { return lastDigestDateCode; }
    int16_t digestMinutes() const { return lastDigestMin; }
    bool digestStampDirty = false;
    float speciesHunger(unsigned id) const;
    uint8_t speciesGrowthValue(unsigned id) const;
    uint8_t speciesPlumpValue(unsigned id) const;
    GrowthStage speciesGrowthStage(unsigned id) const;
    BodyCondition speciesBodyCondition(unsigned id) const;
    float speciesGrowthScale(unsigned id) const;
    float speciesPlumpScale(unsigned id) const;
    float speciesBodyScale(unsigned id) const;
    float speciesBellyPlump(unsigned id) const;
    float speciesStageProgress(unsigned id) const;
    void setSpeciesGrowthState(unsigned id, uint8_t growth, uint8_t plump);
    void seedGrowthFromLegacyAffection();
    bool addSpeciesGrowthAndPlump(unsigned id, uint8_t growthAdd, float plumpAdd, int fishIdx = -1);
    bool triggerJuvenileSchooling();
    uint32_t lastPearlDate() const { return lastPearlDateCode; }
    void setLastPearlDate(uint32_t dateCode) { lastPearlDateCode = dateCode; }
    bool lastPearlDirty = false;
    bool luckyPearlBannerActive() const { return time < luckyPearlBannerUntil; }
    uint8_t luckyPearlKind() const { return luckyPearlFortune; }
    void setHydrateMinutes(uint8_t mins);
    uint8_t hydrateMinutes() const { return hydrateIntervalMin; }
    void cycleHydrateMinutes();
    void triggerHydrateReminder();
    bool hydratePromptActive() const { return hydratePrompt && hydrateFishIdx >= 0; }
    bool hydrateDoneBannerActive() const { return time < hydrateDoneUntil; }
    bool tapHydratePrompt(float x, float y);
    void setNetworkInfo(const char *ssid, int syncMinutes);
    const char *networkSsid() const { return netSsid; }
    int lastSyncMinutes() const { return lastSyncMin; }
    float auroraVisitSeconds() const { return auroraVisitTimer; }
    uint8_t nightBubblePopCount() const { return nightBubblePops; }
    bool tankHasHungryFish() const;
    unsigned crownedFishCount() const;
    float surfaceTiltSlosh() const { return slosh; }
    float surfacePitchSlosh() const { return pitchSlosh; }
    float underwaterCurrentX() const { return waterCurrentX; }
    // Buoyant underwater foliage floats upright perpendicular to the horizontal water surface (-tiltX)
    // while bending smoothly in phase with the dynamic slosh current (+waterCurrentX).
    float plantFluidSway(float buoyancyGain, float currentGain) const {
        return -tiltX * buoyancyGain + waterCurrentX * currentGain;
    }
    float waterSurfaceYAt(float x) const {
        auto cl = [](float v, float lo, float hi) { return v < lo ? lo : (v > hi ? hi : v); };
        const float absSlosh = slosh < 0.0f ? -slosh : slosh;
        const float baseY = cl(11.0f + pitchSlosh + absSlosh * 0.24f, 4.0f, 56.0f);
        const float slope = (1.0f - 2.0f * cl(x, 0.0f, float(W - 1)) / float(W - 1)) * slosh;
        return cl(baseY + slope, 2.0f, 108.0f);
    }
    // v29.4 True 3D Top Water-Surface Depth Plane & Perspective Projection (0 = back wall, 1 = front glass!)
    float surfacePlaneDepth() const;
    float surfaceOpenAmount() const;
    float waterSurfaceYAtDepth(float x, float depthZ) const;
    float surfacePerspectiveX(float x, float depthZ) const;
    float surfacePerspectiveScale(float depthZ) const;
    float surfaceFloaterDepth() const { return floaterZ; }
    float iceFloeDepthZ() const { return iceFloeZ; }
    float lotusDepthZ() const { return lotusZ; }
    float parallaxOffsetX() const { return parallaxX; }
    float parallaxOffsetY() const { return parallaxY; }
    static constexpr float ForegroundFishZCutoff = 0.68f;
    static float fishDepthScale(float z) {
        const float cz = z < 0.0f ? 0.0f : (z > 1.0f ? 1.0f : z);
        return 0.64f + 0.60f * cz;
    }
    static float fishDepthSpeedMul(float z) {
        const float cz = z < 0.0f ? 0.0f : (z > 1.0f ? 1.0f : z);
        return 0.76f + 0.34f * cz;
    }
    void fishParallaxOffset(float z, float &ox, float &oy) const {
        const float cz = z < 0.0f ? 0.0f : (z > 1.0f ? 1.0f : z);
        const float d = 0.5f - cz;
        ox = d * parallaxX * 18.5f;
        oy = d * parallaxY * 13.0f;
    }
    bool crabScavenging() const { return crabTargetFood >= 0; }
    bool triggerGlassPeek(int fishIdx = -1);
    bool triggerFishLoopRoll(int fishIdx = -1);
    bool triggerFishTrick(FishQuirk trick, int fishIdx = -1);
    bool triggerSocialDrama(uint8_t kind);
    bool nudgeBubble(float x, float y, float vx, float vy);
    unsigned activeKeepyBalls() const;
    TouchZone lastFishTouchZone() const { return static_cast<TouchZone>(lastFishZone); }
    bool anyFishInQuirk(FishQuirk q) const;
    float activeTrickCooldown() const { return tankTrickCooldown; }
    float grassBrushSway(int idx) const { return (idx >= 0 && idx < GrassPatchCount) ? grassFishBrush[idx] : 0.0f; }
    float waterPlantBrushSway(int idx) const { return (idx >= 0 && idx < GrassPatchCount) ? waterPlantFishBrush[idx] : 0.0f; }
    float anemoneBrushSway() const { return anemoneFishBrush; }
    unsigned activeMiniRipples() const;
    bool inviteSpecies(unsigned id);
    bool removeSpecies(unsigned id);
    bool toggleSpeciesInTank(unsigned id);
    unsigned nextInTankSpecies(unsigned currentPage) const;
    static SoundEvent guidePokeSound(uint8_t species);
    void unlockHidden(unsigned hiddenIndex);
    bool spawnVisitor(unsigned hiddenIndex);
    bool tapVisitor(float x, float y);
    bool visitorActive() const { return visitor.active; }
    uint8_t visitorSpecies() const { return visitor.species; }
    float visitorDepthZ() const { return float(visitor.zQ) * (1.0f / 255.0f); }
    bool visitorCelebrating() const { return visitor.active && visitor.celebrateQ > 0u; }
    bool spawnDropInGuest(int forcedSpecies = -1);
    bool tapDropInGuest(float x, float y);
    bool dropInGuestActive() const { return dropIn.active; }
    uint8_t dropInGuestSpecies() const { return dropIn.species; }
    // True-3D Bubble-Cat Easter Egg (3-stage playful poke + shake-pop + true 3D doggy-paddle escape!)
    enum class CatVisit : uint8_t { Ordinary, Peek, Sprout, Wave };
    CatVisit bubbleCatVisit() const { return bubbleCat.active ? bubbleCat.visit : CatVisit::Ordinary; }
    bool spawnBubbleCat(int forcedDir = 0);
    bool tapBubbleCat(float x, float y);
    bool bubbleCatActive() const { return bubbleCat.active; }
    bool bubbleCatPopped() const { return bubbleCat.active && bubbleCat.popped; }
    bool bubbleCatPrePopping() const { return bubbleCat.active && bubbleCat.prePop; }
    bool bubbleCatShaking() const { return bubbleCat.active && bubbleCat.shakePanicTimer > 0.0f; }
    void onRepeatShake() {
        if (!isNightlightMode() && bubbleCatShaking()) beginBubbleCatPrePop();
    }
    uint8_t bubbleCatPokeCount() const { return bubbleCat.pokeCount; }
    void bubbleCatPosition(float &outX, float &outY) const {
        outX = bubbleCat.x + bubbleCat.recoilX;
        outY = bubbleCat.y + bubbleCat.recoilY;
    }
    unsigned activeLeavingFish() const;
    bool discoveryBannerActive() const { return time < discoveryUntil; }
    uint8_t lastDiscoverySpecies() const { return discoverySpecies; }
    void setDaylight(float value);
    void applyClockMinutes(int minutes, bool initialSync = false);
    int currentClockMinutes() const { return clockMin; }
    void setAutoDayNight(bool enabled);
    bool isAutoDayNight() const { return autoDayNight; }
    bool isCurtainActive() const { return curtainActive; }
    void setShowBubbleClock(bool enabled) { showBubbleClock = enabled; }
    bool isBubbleClockShown() const { return showBubbleClock; }
    void setHourlyChimeEnabled(bool enabled) { hourlyChimeEnabled = enabled; }
    bool isHourlyChimeEnabled() const { return hourlyChimeEnabled; }
    void setBatteryEcoMode(bool eco) { batteryEcoActive = eco; }
    bool isBatteryEcoActive() const { return batteryEcoActive; }
    void setPowerHint(int8_t pct, bool usb, bool eco) {
        batPctHint = pct;
        batUsbHint = usb;
        batteryEcoActive = eco;
    }
    int8_t batteryPercentHint() const { return batPctHint; }
    bool isUsbPoweredHint() const { return batUsbHint; }
    bool isLowBatteryDrowsy() const { return !batUsbHint && batPctHint >= 0 && batPctHint <= 12; }
    bool isCriticalBatterySleep() const { return !batUsbHint && batPctHint >= 0 && batPctHint <= 6; }
    uint16_t offlineGapDays() const { return offlineDaysGap; }
    void setAutoSleepMinutes(uint8_t mins);
    uint8_t autoSleepMinutes() const { return autoSleepMin; }
    void cycleAutoSleep();
    void toggleManualDayNight();
    void unlockCharm(uint8_t charmIndex);
    bool isCharmUnlocked(uint8_t charmIndex) const;
    bool isCharmEquipped(uint8_t charmIndex) const;
    uint8_t equippedCharms() const { return equippedCharmsMask; }
    bool hasUnreadDiscovery() const { return unreadDiscovery; }
    void markUnreadDiscovery() { unreadDiscovery = true; }
    void clearUnreadDiscovery() { unreadDiscovery = false; }
    void setEquippedCharmsMask(uint8_t mask, bool markDirty = true);
    bool equipCharm(uint8_t charmSlot); // Legacy: 0=clear all, 1..4=select single charm
    bool toggleCharm(uint8_t charmIndex); // v27.0 Multi-charm toggle (0..3): tap placed charm to remove, unplaced to drop in!
    bool propEnabled(uint8_t bit) const { return (seabedPropMask & bit) != 0; }
    uint8_t propMask() const { return seabedPropMask; }
    void setPropMask(uint8_t mask, bool markDirty = true);
    bool toggleProp(uint8_t propIdx); // 0..7 matching SeabedPropBit
    bool dailySceneryRotateEnabled() const { return dailySceneryRotate; }
    void setDailySceneryRotate(bool enabled, bool markDirty = true);
    bool toggleDailySceneryRotate();
    void randomizeSceneryOnly(bool celebratory = true);
    void toggleAllOrMinimalScenery();
    bool tapCave(float x, float y);
    bool isCavePeeking() const { return time < cavePeekUntil; }
    TankTheme theme() const { return tankTheme; }
    void setTheme(TankTheme t);
    void cycleTheme();
    void startPomodoro(uint8_t minutes);
    void startShortTimer(uint8_t minutes);
    void stopPomodoro();
    bool isFocusImmersionActive() const { return focusAutoPure || focusAutoAmb; }
    bool shortTimerMode() const { return pomoShortMode; }
    void toggleShortTimerMode() { pomoShortMode = !pomoShortMode; }
    bool activeTimerIsShort() const { return pomoRemaining > 0.0f && pomoIsShort; }
    bool shortTimerDoneBannerActive() const { return time < shortDoneUntil; }
    bool pomodoroActive() const { return pomoRemaining > 0.0f; }
    uint16_t pomodoroRemainingSec() const;
    float pomodoroProgress() const;
    bool pomodoroDoneBannerActive() const { return time < pomoDoneUntil; }
    bool pomodoroInBreak() const { return pomoBreakRemaining > 0.0f; }
    uint16_t pomodoroBreakRemainingSec() const;
    float pomodoroBreakProgress() const;
    bool breakDoneBannerActive() const { return time < breakDoneUntil; }
    bool tapWater(float x, float y);
    bool feedSpreeActive() const { return time < feedSpreeUntil; }
    bool polaroidFrameActive() const { return photoFrameAge >= 0.0f && photoFrameAge < 1.55f; }
    bool polaroidSnapReady() const { return snapPending; }
    bool dropFairyTreat(float x, float y);
    uint8_t activeCharmAnimKind() const;
    unsigned activeBabies() const;
    bool babyTreatActive() const {
        for (const auto &b : babies) if (b.active && b.treatActive) return true;
        return false;
    }
    bool babyHappyActive() const {
        for (const auto &b : babies) if (b.active && time < b.happyUntil) return true;
        return false;
    }
    bool babySpinningActive() const {
        for (const auto &b : babies) if (b.active && time < b.spinUntil) return true;
        return false;
    }
    // v15.0 Self-balancing closed-loop plant growth/bloom ecosystem & Egg->Hatchling Fry lifecycle
    static constexpr int MaxHatchlings = 2;
    static constexpr int PollenPoolCap = 8;
    float plantGrowth(unsigned patch) const { return patch < GrassPatchCount ? plantEco[patch].growth : 0.0f; }
    uint8_t plantBloomState(unsigned patch) const { return patch < GrassPatchCount ? plantEco[patch].bloomState : 0; }
    void setPlantEco(unsigned patch, float growth, uint8_t bloomState);
    bool bloomPlantNow(unsigned patch);
    bool tapPlantBloom(float x, float y);
    bool trimLushPlantAt(float x, float y, float vx);
    unsigned activePollenCount() const;
    static BreedingStyle speciesBreedingStyle(uint8_t sp);
    static BabyFollowStyle speciesBabyFollowStyle(uint8_t sp);
    static uint8_t speciesBreedingWeight(uint8_t sp);
    EggNestKind eggClutchNestKind() const;
    void eggClusterPosition(float &outX, float &outY) const { eggClusterPos(outX, outY); }
    bool deliverLiveBirth(int parentIdx);
    bool eggClutchActive() const { return eggs.active; }
    uint8_t eggClutchPatch() const { return eggs.patch; }
    uint8_t eggClutchSpecies() const { return eggs.species; }
    uint8_t eggClutchCount() const { return eggs.count; }
    float eggIncubationProgress() const { return eggs.active ? eggs.progress : 0.0f; }
    bool spawnEggClutch(int forcedPatch = -1, int forcedParentIdx = -1);
    void restoreEggClutch(bool active, uint8_t patch, uint8_t species, uint8_t count, float progress);
    bool tapEggs(float x, float y);
    bool bloomOrEggAtTouch(float x, float y) const;
    unsigned activeHatchlings() const;
    float hatchlingGrowth(unsigned idx) const { return (idx < MaxHatchlings && fry[idx].active) ? fry[idx].growth : 0.0f; }
    uint8_t hatchlingSpecies(unsigned idx) const { return (idx < MaxHatchlings && fry[idx].active) ? fry[idx].species : 255u; }
    bool tapHatchling(float x, float y);
    void applyOfflineEcoElapsed(int elapsedMinutes);
    uint16_t hatchedFryCount() const { return hatchedCount; }
    uint16_t totalBloomsCount() const { return bloomsCount; }
    void restoreEcoTotals(uint16_t hatched, uint16_t blooms) { hatchedCount = hatched; bloomsCount = blooms; }
    bool ecoBannerActive() const { return time < ecoBannerUntil && ecoBannerKind > 0; }
    uint8_t ecoBannerType() const { return ecoBannerKind; }
    bool ecoDirty = false;
    int8_t popPendingFfatSfx() { const int8_t v = pendingFfatSfx; pendingFfatSfx = -1; return v; }
    void queueFfatSfx(uint8_t idx) { pendingFfatSfx = int8_t(idx); }
    // v16.0 Jukebox Track Title Banner, 6-Axis Gyro Liquid Slosh, Daily Forecast Range & PC Messenger Fish
    void showJukeboxTrackBanner(uint8_t trackIdx, bool isCustom);
    bool jukeBannerActive() const { return time < jukeBannerUntil; }
    uint8_t jukeBannerTrack() const { return jukeBannerCode; } // 0..2 built-in, 3=custom
    void setGyroSlosh(float gx, float gy);
    void setDailyForecast(int8_t minC, int8_t maxC, int8_t rainProbPct);
    bool hasDailyTempRange() const { return dailyMinTempC != InvalidTempC && dailyMaxTempC != InvalidTempC; }
    int8_t dailyTempMinC() const { return dailyMinTempC; }
    int8_t dailyTempMaxC() const { return dailyMaxTempC; }
    int8_t dailyRainProbPct() const { return dailyRainProb; }
    bool needsUmbrellaToday() const { return dailyRainProb >= 60; }
    bool triggerMessengerNotice(const char *asciiTag = "");
    bool pcNoticeBannerActive() const { return time < pcNoticeUntil; }
    const char *pcNoticeTag() const { return pcNoticeLabel; }
    bool replayWonder(uint8_t wonderSlot);
    void setAmbientMode(AmbientMode m);
    AmbientMode ambientMode() const { return ambMode; }
    void cycleAmbientMode();
    bool isNightlightMode() const { return pureViewMode == PureViewMode::Nightlight; }
    void boostNightlight(float sec = 30.0f);
    bool isNightlightBoosted() const { return time < nightlightBoostUntil; }
    uint8_t nightlightColorTone() const { return nightlightTone; }
    void setNightlightColorTone(uint8_t tone);
    void cycleNightlightColorTone();
    bool nightlightToneBannerActive() const { return time < nightlightToneBannerUntil; }
    bool isLotusBlooming() const { return lotusBlooming; }
    float daylightLevel() const { return daylight; }
    float lotusOpenFactor() const { return lotusOpenBlend; }
    uint16_t happyBurpCount() const { return happyBurps; }
    void bloomLotusNow();
    bool tapLotus(float x, float y);
    bool tapIceFloe(float x, float y);
    bool tapSurfaceLeaf(float x, float y);
    bool tapMoonReflection(float x, float y);
    void moonCenter(int &outX, int &outY) const;
    bool moonRippleActive() const { return time < moonRippleUntil; }
    float iceFloePositionX() const { return iceFloeX; }
    bool lotusDragonflyResting() const { return lotusBlooming && lotusOpenBlend >= 0.65f && time < lotusDflyUntil; }
    void spawnLotusDragonflyNow() { lotusDflyUntil = time + 7.5f; lotusDflyNextIn = 46.0f; }
    bool lotusBannerActive() const { return time < lotusBannerUntil; }
    bool awayDiaryBannerActive() const { return time < awayDiaryUntil && awayDiaryKind > 0; }
    uint8_t awayDiaryType() const { return awayDiaryKind; }
    void recordFocusDayMinutes(uint16_t mins);
    uint16_t focusWeekDayMinutes(unsigned dayIdx) const { return dayIdx < 7 ? focusWeekMins[dayIdx] : 0; }
    uint32_t focusWeekStampDate() const { return focusWeekDateCode; }
    void restoreFocusWeek(uint32_t dateCode, const uint16_t mins[7]);
    bool focusWeekDirty = false;
    bool nightlightToneDirty = false;
    void gentleGlassKnock();
    bool gentleKnockBannerActive() const { return time < gentleKnockBannerUntil; }
    bool ringDiveBannerActive() const { return time < ringDiveBannerUntil; }
    bool noseKissBannerActive() const { return time < noseKissBannerUntil; }
    uint16_t ringDiveCount() const { return ringDives; }
    uint16_t noseKissCount() const { return noseKisses; }
    void spawnAutumnLeaf(float x = -1.0f);
    void spawnBubbleRing(float x, float y, float vx = 0.0f);
    void setPureView(PureViewMode m);
    PureViewMode pureView() const { return pureViewMode; }
    void cyclePureView();
    void togglePureViewQuick();
    void peekHud(float sec = 6.0f);
    bool hudVisible() const { return pureViewMode == PureViewMode::Off || time < hudPeekUntil; }
    bool clockPillVisible() const;
    bool clamAtTouch(float x, float y) const;
    bool beginClamDrag(int touchX, int touchY);
    void dragClamTo(int touchX, int touchY);
    void endClamDrag();
    bool anemoneAtTouch(float x, float y) const;
    bool beginAnemoneDrag(int touchX, int touchY);
    void dragAnemoneTo(int touchX, int touchY);
    void endAnemoneDrag();
    bool crabAtTouch(float x, float y) const;
    bool beginCrabDrag(int touchX, int touchY);
    void dragCrabTo(int touchX, int touchY);
    void endCrabDrag();
    bool charmAtTouch(float x, float y) const;
    bool beginCharmDrag(int touchX, int touchY);
    void dragCharmTo(int touchX, int touchY);
    void endCharmDrag();
    bool tapCharm(float x, float y);
    float clamPositionX() const { return clamX; }
    float clamPositionY() const { return clamY; }
    float anemonePositionX() const { return anemoneX; }
    float anemonePositionY() const { return anemoneY; }
    float crabPositionX() const { return crabX; }
    bool isCrabSleeping() const { return crabSleeping; }
    bool isHermitSleeping() const { return hermitSleeping; }
    bool isSnailNibbling() const { return time < snail.nibbleUntil; }
    bool foregroundFishAtTouch(float x, float y) const;
    bool tapCompanionBaby(float x, float y);
    float crabPositionY() const { return crabY; }
    float charmPositionX() const { return charms[activeCharmFocusIdx()].x; }
    float charmPositionY() const { return charms[activeCharmFocusIdx()].y; }
    float charmItemX(unsigned idx) const { return idx < SeabedCharmCount ? charms[idx].x : 112.0f; }
    float charmItemY(unsigned idx) const { return idx < SeabedCharmCount ? charms[idx].y : 224.0f; }
    void setCharmItemX(unsigned idx, float x);
    bool charmItemSettling(unsigned idx) const { return idx < SeabedCharmCount && charms[idx].settling; }
    int draggedCharmIndex() const { return draggedCharmIdx; }
    int cavePositionX() const { return caveX; }
    int cavePositionY() const { return caveY; }
    int grassPositionX(unsigned idx) const { return idx < GrassPatchCount ? grassX[idx] : 0; }
    float grassPositionY(unsigned idx) const { return idx < GrassPatchCount ? grassY[idx] : 0.0f; }
    int grassRootPositionY(unsigned idx) const { return idx < GrassPatchCount ? (int(grassY[idx] + 0.5f) + (idx == 1 ? 49 : 32)) : 0; }
    int waterPlantPositionX(unsigned idx) const { return idx < GrassPatchCount ? waterPlantX[idx] : 0; }
    float waterPlantPositionY(unsigned idx) const { return idx < GrassPatchCount ? waterPlantY[idx] : 0.0f; }
    float sandMidFloorAt(float x) const;
    float sandFrontFloorAt(float x) const;
    void applySceneryLayout(int newCaveX, int g0, int g1, int wp0, int wp1,
                            float newClamX, float newAnemoneX, float newCharmX);
    float gardenEelX(unsigned idx) const { return idx < GardenEelCount ? eels[idx].x : 0.0f; }
    void triggerGardenEelRelocate();
    bool triggerMusicBubbles();
    bool musicBannerActive() const { return time < musicDoneUntil; }
    void setGlassMistEnabled(bool enabled);
    bool isGlassMistEnabled() const { return glassMistEnabled; }
    bool glassMistActive() const;
    void spawnGlassMist();
    bool wipeMist(float x, float y);
    bool mistCleanBannerActive() const { return time < mistCleanUntil; }
    bool gardenEelsHidden() const;
    bool tapAnemone(float x, float y);
    bool tapGardenEels(float x, float y);
    bool gardenEelAtTouch(float x, float y) const;
    // Stage 2: Night Lanternfish, Sunken Treasure Chest + Bubble Column, Hermit Crab, Shooting Star & Seasons!
    bool spawnLanternfish();
    bool lanternfishActive() const { return lantern.active; }
    uint8_t lanternBulbColor() const { return lantern.bulbColor; }
    float lanternX() const { return lantern.x; }
    float lanternY() const { return lantern.y; }
    bool tapLanternfish(float x, float y);
    bool tapChest(float x, float y);
    bool chestAtTouch(float x, float y) const;
    bool beginChestDrag(int touchX, int touchY);
    void dragChestTo(int touchX, int touchY);
    void endChestDrag();
    void setChestPositionX(float x);
    bool chestOpen() const { return time < chestOpenUntil; }
    bool chestBannerActive() const { return time < chestBannerUntil; }
    float chestPositionX() const { return chestX; }
    float chestPositionY() const { return chestY; }
    // v6.0 Seabed Air Stone Bubbler (draggable + 3-mode soft/rich/off effervescent bubble curtain!)
    static constexpr float AirStoneDefaultX = 234.0f;
    static constexpr float AirStoneDefaultY = 232.0f;
    bool airStoneAtTouch(float x, float y) const;
    bool tapAirStone(float x, float y);
    void cycleAirStoneMode();
    void setAirStoneMode(uint8_t mode);
    void setAirStonePositionX(float x);
    bool beginAirStoneDrag(int touchX, int touchY);
    void dragAirStoneTo(int touchX, int touchY);
    void endAirStoneDrag();
    uint8_t airStoneLevel() const { return airStoneMode; }
    float airStonePositionX() const { return airStoneX; }
    float airStonePositionY() const { return airStoneY; }
    bool airBannerActive() const { return time < airBannerUntil; }
    uint8_t airBannerMode() const { return airStoneMode; }
    bool hasGoldenChargingBubble() const {
        for (const auto &ab : airBubbles) {
            if (ab.active && ab.golden) return true;
        }
        return false;
    }
    // v6.0 Hidden Pentatonic Underwater Wind-Chime Concert!
    void playWindChimeAt(float x, float y);
    bool chimeConcertBannerActive() const { return time < chimeConcertUntil; }
    // v6.0 Sunrise Wake-Up Bedside Alarm & Eye-Care Auto-Dimming!
    void setAutoDim(bool enabled) { autoDimEnabled = enabled; }
    bool isAutoDimEnabled() const { return autoDimEnabled; }
    void setAlarm(bool enabled, uint8_t hour, uint8_t minute);
    void cycleAlarmPreset();
    bool isAlarmEnabled() const { return alarmEnabled; }
    uint8_t alarmHourValue() const { return alarmHour; }
    uint8_t alarmMinuteValue() const { return alarmMinute; }
    int alarmMinutesOfDay() const { return int(alarmHour) * 60 + int(alarmMinute); }
    bool isAlarmRinging() const { return alarmRinging; }
    float sunriseProgress() const { return sunriseGlow; }
    bool sunriseWakeNeeded() const { return alarmRinging || sunriseGlow > 0.02f; }
    bool dismissAlarm();
    void triggerAlarmNow();
    bool alarmWakeBannerActive() const { return time < alarmWakeBannerUntil; }
    float liveRainAmbientLevel() const;
    // v7.0 Wall-Crawling Golden Mystery Snail, Floating Origami Paper Boat, 3 Desk Clock Faces & Living Fish Rhythms!
    bool snailAtTouch(float x, float y) const;
    bool tapSnail(float x, float y);
    bool beginSnailDrag(int touchX, int touchY);
    void dragSnailTo(int touchX, int touchY);
    void endSnailDrag();
    bool snailDragging() const { return snail.dragged; }
    bool snailParachuting() const { return snail.falling; }
    float snailPositionX() const { return snail.x; }
    float snailPositionY() const { return snail.y; }
    bool snailTucked() const { return time < snail.tuckedUntil; }
    uint8_t snailSurface() const { return snail.surface; }
    bool snailBannerActive() const { return time < snail.cleanBannerUntil; }
    void summonSnailToWall(uint8_t wall = 0);
    void summonSnailToFrontGlass();
    bool triggerWaveGreeting(float x, float y);
    bool waveGreetingActive() const { return time < waveGreetUntil; }
    bool pokeSandAt(float x, float y);
    bool spawnPaperBoat();
    bool paperBoatAtTouch(float x, float y) const;
    bool tapPaperBoat(float x, float y);
    bool paperBoatActive() const { return boat.active; }
    float paperBoatX() const { return boat.x; }
    bool paperBoatBannerActive() const { return time < boat.bannerUntil; }
    BigClockStyle bigClockStyle() const { return clockStyle; }
    void setBigClockStyle(BigClockStyle s) { clockStyle = static_cast<uint8_t>(s) < 4 ? s : BigClockStyle::Classic; }
    void cycleBigClockStyle(int8_t delta = 1);
    void triggerClockFlipAnim(int fromMinutes = -1);
    float clockFlipProgress() const { return (flipAnimAge >= 0.0f && flipAnimAge < 0.38f) ? (flipAnimAge / 0.38f) : -1.0f; }
    int clockFlipFromMinutes() const { return flipFromMin; }
    void triggerDistantThunder();
    bool distantFlashActive() const { return stormFlashAge >= 0.0f && stormFlashAge < 0.48f; }
    void onUsbPowerChanged(bool nowUsb, uint16_t estBatteryMinutes);
    bool usbBannerActive() const { return time < usbBannerUntil; }
    bool usbBannerIsCharging() const { return usbBannerPlugged; }
    uint16_t usbBannerEstMinutes() const { return usbBannerEstMin; }
    bool bestFriendsPair(int &idxA, int &idxB) const;
    bool bestFriendsBannerActive() const { return time < bestieBannerUntil; }
    uint8_t speciesMoodCode(unsigned sp) const;
    bool isMiddaySunbatheHour() const;
    // v8.0 Zero-UI Hidden Micro-Game: Underwater Hide-and-Seek (long-press stone cave!) & Cold/Hot Temp Atmosphere!
    bool startHideSeekGame();
    bool hideSeekActive() const { return hideSeek.active; }
    uint8_t hideSeekFoundCount() const { return hideSeek.foundCount; }
    uint8_t hideSeekTotalCount() const { return hideSeek.totalCount; }
    float hideSeekRemainingSec() const { return hideSeek.active ? std::max(0.0f, hideSeek.endAt - time) : 0.0f; }
    bool tapHideSeekSpot(float x, float y);
    bool hideSeekBannerActive() const { return time < hideSeek.bannerUntil; }
    uint8_t hideSeekBannerKind() const { return hideSeek.bannerKind; } // 0=start, 1=found, 2=win, 3=over
    bool isColdWeatherActive() const {
        return (hasRealTemp() && realTempC <= 5 && wxOverride != WeatherOverride::Clear) ||
               wxOverride == WeatherOverride::Snow;
    }
    bool isHotWeatherActive() const { return hasRealTemp() && realTempC >= 28; }
    // v9.0 Cross-Species Living Theater, Horizontal Ocean Current Wave, Hourly Fish Parade & Daily Fortune Slip!
    void triggerCurrentWave(int8_t dir, float y = 112.0f);
    bool triggerVerticalWave(int8_t dirY, float x = 160.0f);
    bool currentWaveActive() const { return currentWaveTimer > 0.0f; }
    int8_t currentWaveDirection() const { return currentWaveDir; }
    bool currentWaveBannerActive() const { return time < currentWaveBannerUntil; }
    bool triggerHourlyParade(int hour = -1);
    bool hourlyParadeActive() const { return paradeTimer > 0.0f; }
    bool hourlyParadeBannerActive() const { return time < paradeBannerUntil; }
    bool dailyFortuneBannerActive() const { return time < fortuneBannerUntil; }
    uint8_t dailyFortuneIndex() const { return fortuneIdx; }
    bool crabHermitMeetActive() const { return time < crabHermitMeetUntil; }
    bool snailFishMeetActive() const { return time < snailFishMeetUntil; }
    uint32_t boatBoopCount() const { return boatBoops; }
    // v10.0 Grand Finale: Gravity Rolling Pearl Marble, Boat Wave-Hop, Night Bio-Sand, Dusk Dragonfly,
    // Focus Grand Reward, Favorite #1 Wake Greet, Instant Snap & Spatial Audio Pan!
    bool spawnRollingPearl(float x = -1.0f);
    bool rollingPearlActive() const { return pearl.active; }
    float rollingPearlX() const { return pearl.x; }
    float rollingPearlY() const { return pearl.y; }
    float rollingPearlFloorY() const { return pearl.floorY; }
    bool tapRollingPearl(float x, float y);
    bool pearlMarbleBannerActive() const { return time < pearlBannerUntil; }
    uint16_t pearlBounceCount() const { return pearlBounces; }
    bool triggerBoatWaveHop();
    bool paperBoatHopping() const { return boat.active && boat.hopY > 0.5f; }
    float paperBoatHopY() const { return boat.hopY; }
    bool spawnDragonfly();
    bool dragonflyActive() const { return dfly.active; }
    float dragonflyX() const { return dfly.x; }
    unsigned activeBioSandCount() const;
    bool focusRewardBannerActive() const { return time < focusRewardBannerUntil; }
    uint8_t favoriteSpecies() const;
    bool greetOwnerOnWake();
    void prepareNaturalWake(float awaySeconds);
    void anticipateFeed(float x, float y);
    bool feedAnticipationActive() const { return time < feedAnticipateUntil; }
    bool favGreetBannerActive() const { return time < favGreetBannerUntil; }
    void triggerInstantSnap();
    void consumeInstantSnap() { snapPending = false; }
    enum class PolaroidTxNotice : uint8_t {
        SavedOk = 0,
        SaveFailed,
        SaveIndeterminate,
        AlbumRecovering,
        DeletedOk,
        DeleteFailed,
        DeleteIndeterminate,
        StorageNotReady,
        StorageRecovered
    };
    bool snapSavedBannerActive() const { return time < snapSavedBannerUntil; }
    bool isSnapSaveFailed() const {
        return polaroidNotice != PolaroidTxNotice::SavedOk &&
               polaroidNotice != PolaroidTxNotice::DeletedOk &&
               polaroidNotice != PolaroidTxNotice::StorageRecovered;
    }
    PolaroidTxNotice polaroidTxNotice() const { return polaroidNotice; }
    void setPolaroidSaveResult(bool ok) {
        setPolaroidTxNotice(ok ? PolaroidTxNotice::SavedOk : PolaroidTxNotice::SaveFailed);
    }
    void setPolaroidTxNotice(PolaroidTxNotice notice) {
        polaroidNotice = notice;
        snapSavedBannerUntil = time + (notice == PolaroidTxNotice::SavedOk ? 3.6f : 4.4f);
    }
    bool popSoundEventEx(SoundEvent &outEv, float &outPan);
    // v11.0 Front-Glass Gravity Sliding Dewdrops, Tappable Bubble Rings & Feeding Race Theater!
    bool spawnGlassDewdrop(float x = -1.0f, float y = 36.0f);
    bool tapGlassDewdrop(float x, float y);
    unsigned activeGlassDewdrops() const;
    bool popBubbleRing(float x, float y);
    uint32_t foodRaceCount() const { return foodRaces; }
    // v13.0 Distant Deep-Sea Silver Minnow School + Tactile Seabed Sand Puffs!
    float deepSchoolX() const { return school.cx; }
    int8_t deepSchoolDir() const { return school.dir; }
    void startleDeepSchool(float fromX = 160.0f);
    void spawnSandPuff(float x, float y = 228.0f, float vx = 0.0f, float vy = -14.0f);
    void spawnSandBurst(float x, float y = 228.0f, int count = 3, float spreadVx = 14.0f);
    unsigned activeSandPuffs() const;
    bool tapHermit(float x, float y);
    bool hermitHiding() const { return time < hermit.hideUntil; }
    uint8_t hermitShellStyle() const { return hermit.shellStyle; }
    float hermitPositionX() const { return hermit.x; }
    float hermitPositionY() const { return hermit.y; }
    bool spawnSpareHermitShell(float atX = -1.0f);
    bool hermitSpareActive() const { return hermit.spareActive; }
    bool hermitBannerActive() const { return time < hermitBannerUntil; }
    bool spawnShootingStar();
    bool shootingStarActive() const { return star.active && !star.wished; }
    bool wishOnShootingStar(float x, float y);
    bool starWishBannerActive() const { return time < starWishBannerUntil; }
    uint8_t currentSeason() const; // 0=Spring, 1=Summer, 2=Autumn, 3=Winter, 255=unset
    // Stage 3: 3-Star Hat Wardrobe, Underwater Laser Dot Toy, 4-7-8 Breathing Guide Halo!
    static constexpr uint8_t HatStyleCount = 6; // 0=Crown(auto-Xmas), 1=PinkBow, 2=Pirate, 3=Sprout, 4=None, 5=Santa(year-round!)
    bool hasAny3StarSpecies() const;
    uint8_t speciesHat(unsigned sp) const { return sp < TotalSpeciesCount ? speciesHats[sp] : 0; }
    void setSpeciesHat(unsigned sp, uint8_t style);
    uint8_t cycleSpeciesHat(unsigned sp);
    uint8_t crabHat() const { return crabHatStyle; }
    void setCrabHat(uint8_t style);
    uint8_t cycleCrabHat();
    void cheerCrab();
    void restoreCrabHat(uint8_t style);
    const uint8_t *allSpeciesHats() const { return speciesHats; }
    void restoreSpeciesHats(const uint8_t *hats, unsigned count);
    bool hatsDirty = false;
    bool laserActive() const { return time < laserUntil; }
    void startLaserToy(float x = 160.0f, float y = 116.0f);
    void moveLaserToy(float x, float y);
    void stopLaserToy() { laserUntil = -1.0f; }
    float laserPosX() const { return laserX; }
    float laserPosY() const { return laserY; }
    bool breathingActive() const { return time < breathUntil; }
    void startBreathingGuide(float durationSec = 57.0f);
    void stopBreathingGuide() { breathUntil = -1.0f; }
    uint8_t breathingPhase() const; // 0=Inhale(4s), 1=Hold(7s), 2=Exhale(8s)
    float breathingPhaseProgress() const;
    float breathingPhaseRemaining() const;
    // Stage 4: Custom Drift Bottle Whisper Notes (1-bit pre-rasterized bitmap from phone Canvas + ASCII fallback!)
    static constexpr int MaxBottleNotes = 4;
    static constexpr int BottleNoteW = 160;
    static constexpr int BottleNoteH = 18;
    static constexpr int BottleNoteBytes = (BottleNoteW / 8) * BottleNoteH; // 360 bytes
    struct CustomBottleNote {
        bool active = false;
        uint8_t width = 0;
        uint8_t height = 0;
        uint8_t bits[BottleNoteBytes]{};
        char asciiFallback[32]{};
    };
    bool setCustomBottleNote(unsigned slot, uint8_t w, uint8_t h, const uint8_t *bits, const char *ascii = nullptr);
    bool appendCustomBottleNote(uint8_t w, uint8_t h, const uint8_t *bits, const char *ascii = nullptr);
    void clearCustomBottleNotes();
    unsigned customBottleNoteCount() const;
    const CustomBottleNote *customBottleNote(unsigned slot) const { return slot < MaxBottleNotes ? &bottleNotes[slot] : nullptr; }
    bool bottleNoteCardActive() const { return activeBottleNoteIdx >= 0 && time < bottleNoteCardUntil; }
    int activeBottleNoteSlot() const { return activeBottleNoteIdx; }
    void showBottleNoteCard(int slot, float durationSec = 6.5f);
    bool bottleNotesDirty = false;
    // Stage 4/5 (v4.0): Custom Fish Nicknames (up to 8 species, 88x14 1-bit Canvas sprite + ASCII fallback) & 6 Milestone Badges!
    static constexpr int MaxCustomFishNames = 8;
    static constexpr int FishNameW = 88;
    static constexpr int FishNameH = 14;
    static constexpr int FishNameBytes = (FishNameW / 8) * FishNameH; // 154 bytes
    struct CustomFishName {
        bool active = false;
        uint8_t species = 0;
        uint8_t width = 0;
        uint8_t height = 0;
        uint8_t bits[FishNameBytes]{};
        char asciiFallback[16]{};
    };
    bool setFishNickname(uint8_t species, uint8_t w, uint8_t h, const uint8_t *bits, const char *ascii = nullptr);
    void clearFishNicknames();
    unsigned customFishNameCount() const;
    const CustomFishName *fishNicknameForSpecies(unsigned species) const;
    const CustomFishName *fishNicknameSlot(unsigned slot) const { return slot < MaxCustomFishNames ? &fishNames[slot] : nullptr; }
    bool nicknamesDirty = false;
    static constexpr int MilestoneBadgeCount = 6; // 0:7d, 1:100meals, 2:3x3star, 3:6wonders, 4:5focus, 5:wish/3bottles
    uint8_t milestoneBadgesMask() const { return milestoneBadges; }
    uint16_t starWishCount() const { return starWishes; }
    void restoreMilestoneBadges(uint8_t mask, uint16_t wishes);
    void checkMilestoneBadges();
    bool badgeBannerActive() const { return time < badgeBannerUntil; }
    bool studioSyncedBannerActive() const { return time < studioSyncedUntil; }
    bool backupRestoredBannerActive() const { return time < backupRestoredUntil; }
    void showStudioSyncedBanner() { studioSyncedUntil = time + 3.8f; }
    void showBackupRestoredBanner() { backupRestoredUntil = time + 4.2f; }
    bool badgesDirty = false;
    bool starlightWandActive() const { return stirring && stirHoldTime >= 0.35f; }
    void applyCalendarDate(const CalendarDate &date);
    CalendarDate calendarDate() const { return calDate; }
    void triggerDailyGreeting();
    bool greetingBannerActive() const { return time < greetingUntil; }
    uint8_t greetingKind() const { return greetingSlot; }
    void setLiveWeather(int8_t tempC, WeatherKind kind);
    bool hasRealTemp() const { return realTempC != InvalidTempC; }
    int8_t realTemperatureC() const { return realTempC; }
    WeatherKind liveWeatherKind() const { return liveWeather; }
    WeatherOverride weatherOverride() const { return wxOverride; }
    void setWeatherOverride(WeatherOverride mode, bool userTriggered = false);
    void cycleWeatherOverride();
    void showSyncBanner(SyncBanner b);
    SyncBanner activeSyncBanner() const { return time < syncBannerUntil ? syncBanner : SyncBanner::None; }
    void applyEcoPreset(EcoPreset preset);
    void cycleEcoPreset();
    void randomizeTank();
    void resetDefaultLayout();
    bool randomizeBannerActive() const { return time < randomBannerUntil; }
    void showCacheClearedBanner() { cacheClearedUntil = time + 4.2f; }
    bool cacheClearedBannerActive() const { return time < cacheClearedUntil; }
    void setEcoPresetState(EcoPreset preset) { ecoPreset = static_cast<uint8_t>(preset) <= 4 ? preset : EcoPreset::Custom; }
    EcoPreset currentEcoPreset() const { return ecoPreset; }
    bool snowActive() const;
    bool lanternActive() const;
    void setBackgroundCache(uint16_t *buffer) { bgCache = buffer; cachedNight = -1.0f; cachedWarm = -1.0f; cachedDawn = false; cachedTheme = 255; }
    void setQuiet(bool enabled, bool immediate = false);
    bool isQuiet() const { return quiet; }
    void setMuted(bool enabled);
    void applyNightAutoMute() { muted = true; }
    void toggleMute();
    bool isMuted() const { return muted; }
    bool isManualMuted() const { return manualMuted; }
    void setVolume(uint8_t percent);
    void restoreSavedVolume(uint8_t percent);
    uint8_t volume() const { return muted ? 0 : volumePercent; }
    uint8_t storedVolume() const { return savedVolume; }
    float volumeNormalized() const { return muted ? 0.0f : (volumePercent * 0.01f); }
    void setAmbientSound(bool enabled) { ambMode = enabled ? (ambMode == AmbientMode::Off ? AmbientMode::OceanFlow : ambMode) : AmbientMode::Off; }
    bool isAmbientSound() const { return ambMode != AmbientMode::Off; }
    void setModeBrightness(uint8_t dayVal, uint8_t nightVal);
    void setBrightnessNormalized(float norm);
    void adjustBrightness(float deltaPercent);
    void cycleBrightnessStep();
    uint8_t dayBrightnessValue() const { return static_cast<uint8_t>(dayBrightness + 0.5f); }
    uint8_t nightBrightnessValue() const { return static_cast<uint8_t>(nightBrightness + 0.5f); }
    float brightnessOsdAlpha() const;
    float brightnessNormalized() const;
    uint8_t brightness() const;
    void setTilt(float x, float y);
    void resetWaterMotion() {
        tiltX = tiltY = 0.0f;
        gyroFeedX = gyroFeedY = 0.0f;
        slosh = sloshVelocity = 0.0f;
        waterCurrentX = 0.0f;
        pitchSlosh = pitchSloshVelocity = 0.0f;
        parallaxX = parallaxY = 0.0f;
        floaterZ = 0.58f; floaterZv = 0.0f;
        iceFloeZ = 0.56f; iceFloeZv = 0.0f;
        lotusZ = 0.58f; lotusZv = 0.0f;
    }
    int grassAtTouch(int x, int y) const;
    bool caveAtTouch(int x, int y) const;
    bool beginCaveDrag(int touchX, int touchY);
    void dragCaveTo(int touchX, int touchY);
    void endCaveDrag();
    int waterPlantAtTouch(int x, int y) const;
    bool beginWaterPlantDrag(int plant, int touchX, int touchY);
    void dragWaterPlantTo(int touchX, int touchY);
    void endWaterPlantDrag();
    bool beginGrassDrag(int patch, int touchX, int touchY);
    void dragGrassTo(int touchX, int touchY);
    void endGrassDrag();
    void shake();
    void onDeskKnock();
    bool deskKnockActive() const { return time < deskKnockUntil; }
    void triggerSnowglobe();
    bool snowglobeActive() const { return time < snowglobeUntil; }
    float snowglobeLift() const;
    bool feed(float x, float y);
    bool inflatePuffer(float x, float y);
    bool interactFish(float x, float y);
    bool interact(float x, float y);
    bool popBubble(float x, float y, float extraRadius = 12.0f);
    bool tapClam(float x, float y);
    bool tapCrab(float x, float y);
    bool tapMermaid(float x, float y);
    bool tapBottle(float x, float y);
    bool tapSubmarine(float x, float y);
    bool spawnSandTreasure(float atX = -1.0f);
    bool brushSandTreasure(float x, float y);
    bool sandTreasureBuried() const { return treasure.active && !treasure.revealed; }
    bool sandTreasureRevealed() const { return treasure.active && treasure.revealed; }
    float sandTreasureX() const { return treasure.x; }
    bool sandTreasureBannerActive() const { return time < treasureBannerUntil; }
    bool spawnWonder(WonderType type);
    WonderType activeWonder() const { return wonder.type; }
    float rainAudioLevel() const;
    float snowAudioLevel() const;
    float windAudioLevel() const;
    float whaleAudioPresence() const;
    bool rainbowActive() const;
    uint8_t wonderVariant() const { return wonder.variant; }
    void setWonderVariant(uint8_t v) { wonder.variant = v; }
    bool blueTearsActive() const { return wonder.type == WonderType::BlueTears; }
    unsigned activeBioGlows() const;
    void stirWater(float x, float y);
    void endStir();
    bool triggerVortex(float cx, float cy, int dir = 1);
    bool vortexActive() const { return vortexTimer > 0.0f; }
    float vortexX() const { return vortexCx; }
    float vortexY() const { return vortexCy; }
    unsigned bubbleComboCount() const { return time <= bubbleComboUntil ? bubbleCombo : 0u; }
    bool isClamOpen() const { return time < clamOpenUntil; }
    bool isCrabShy() const { return time < crabShyUntil; }
    bool isCrabWaving() const { return time < crabWaveUntil || crabHop > 0.22f; }
    float gardenEelLook(unsigned idx) const { return idx < GardenEelCount ? eels[idx].look : 0.0f; }
    unsigned activeBigBubbles() const;
    unsigned activeShockWaves() const;
    unsigned activeBubbleRings() const;
    SoundEvent popSoundEvent();
    unsigned scatterFood(float x, float y, unsigned count = 5);

private:
    struct MealHeart { float x = 0, y = 0, age = 0; bool active = false; };
    struct BigBubble {
        float x = 0, y = 0, r = 6, vy = 18, vx = 0, phase = 0;
        uint8_t hue = 0;
        int8_t note = -1;
        uint8_t keepyHits = 0;
        bool keepyBall = false;
        float bounceCooldown = 0.0f;
        bool active = false;
    };
    struct PopBurst { float x = 0, y = 0, age = 0; uint8_t hue = 0; bool active = false; };
    struct TrailDot { float x = 0, y = 0, vx = 0, vy = 0, age = 0; uint8_t size = 2; bool active = false; };
    struct InkPuff { float x = 0, y = 0, age = 0; bool active = false; };
    struct ShockWave { float x = 0, y = 0, age = 0, duration = 0.72f, maxRadius = 60.0f; uint8_t style = 0; bool active = false; };
    struct BubbleRing { float x = 0, y = 0, vx = 0, r = 6.0f, age = 0; bool active = false; };
    struct PetalSpark { float x = 0, y = 0, vx = 0, vy = 0, age = 0; uint8_t kind = 0; bool active = false; };
    struct GardenEel {
        float x = 0, y = 0, maxH = 18, phase = 0, retract = 0, hideUntil = 0, look = 0.0f;
        uint8_t style = 0;
        bool pendingRelocate = false;
        float targetX = 0;
        float nibbleUntil = 0.0f;
        float nibbleDir = 0.0f;
    };
    struct MistPatch { float x = 0, y = 0, rx = 28, ry = 24, density = 0; };
    struct MysteryVisitor {
        bool active = false;
        uint8_t species = 14;
        uint8_t zQ = 46;         // v40.0 Smooth 3D depth approach (0.18 -> 0.80 -> 0.94 finale; +0 B DRAM!)
        uint8_t celebrateQ = 0;  // v40.0 >0 during 3D celebratory unlock finale
        float x = 0, y = 0, vx = 0, phase = 0, ttl = 0, sparkleTimer = 0;
    };
    struct DropInGuest {
        bool active = false;
        bool leaving = false;
        uint8_t species = 0;
        float x = 0, y = 0, vx = 0, vy = 0, phase = 0, elapsed = 0, visitDuration = 22.0f;
        float facing = 1.0f;
        int8_t dir = 1;
        FishMood mood = FishMood::None;
        float moodUntil = 0;
    };
    struct LeavingFish {
        bool active = false;
        uint8_t species = 0;
        float x = 0, y = 0, vx = 0, vy = 0, phase = 0, age = 0;
        FishMood mood = FishMood::Note;
    };
    struct WonderState {
        WonderType type = WonderType::None;
        uint8_t stage = 0; // Mermaid: 0=approach, 1=peek, 2=happy-leave, 3=scared-flee; Rain: 0=rain, 1=rainbow
        uint8_t variant = 0; // v31.0 Whale variant: 0=Realistic Blue Whale, 1=Realistic Humpback Whale
        int8_t dir = 1;    // +1 left->right, -1 right->left
        float x = 0, y = 0, baseY = 0, vx = 0;
        float elapsed = 0, duration = 0, stageTime = 0, auxTimer = 0;
        bool cuePlayed = false;
    };
    struct BottleCharm {
        bool active = false;
        uint8_t kind = 0; // 0=starfish, 1=shell, 2=clover
        float x = 0, y = 0, age = 0;
    };
    struct BabyFish {
        bool active = false;
        uint8_t parentIdx = 0;
        uint8_t species = 0;
        float x = 0, y = 0, vx = 0, vy = 0, phase = 0;
        float facing = 1.0f;
        float petJoinUntil = 0.0f;
        float spinUntil = 0.0f;
        float rollAngle = 0.0f;
        bool wandering = false;
        float wanderUntil = 0.0f;
        float wanderX = 0.0f, wanderY = 0.0f;
        // v43.3 Parent-child care feeding theater: glowing golden baby-crumb shared by mom/dad!
        bool treatActive = false;
        float treatX = 0.0f, treatY = 0.0f, treatVx = 0.0f, treatVy = 0.0f, treatAge = 0.0f;
        float happyUntil = 0.0f;
    };
    MealHeart hearts[MealHeartCapacity]{};
    BigBubble bigBubbles[BigBubbleCapacity]{};
    PopBurst popBursts[PopBurstCapacity]{};
    TrailDot trail[TrailCapacity]{};
    InkPuff inkPuffs[InkPuffCapacity]{};
    ShockWave shockWaves[4]{};
    BubbleRing bubbleRings[3]{};
    PetalSpark petals[14]{};
    GardenEel eels[GardenEelCount]{};
    MistPatch mist[GlassMistPatches]{};
    BabyFish babies[MaxBabyFish]{};
    MysteryVisitor visitor{};
    DropInGuest dropIn{};
    LeavingFish leaving[3]{};
    float nextGuestIn = 185.0f;
    int8_t nightShiftOutSpecies = -1;
    int8_t nightShiftInSpecies = -1;
    WonderState wonder{};
    BottleCharm charm{};
    WonderType lastWonder = WonderType::None;
    float nextWonderIn = 52.0f;
    float nextRainIn = 1800.0f;
    float mermaidCooldown = 0;
    float nightStirAccum = 0;
    uint8_t nightClamStreak = 0;
    uint8_t dayPopStreak = 0;
    float socialCooldown = 10.0f;
    float dramaCooldown = 14.0f;
    float eelPeekabooCooldown = 8.0f;
    float pufferBumpCooldown = 8.0f;
    float visitorCooldown = 0;
    float discoveryUntil = 0;
    uint8_t discoverySpecies = 0;
    uint8_t replaceCursor = 0;
    SoundEvent soundQueue[SoundEventCapacity]{};
    int8_t soundPanQueue[SoundEventCapacity]{};
    uint8_t soundHead = 0, soundTail = 0;
    void emitSound(SoundEvent ev);
    void emitSoundAt(SoundEvent ev, float x);
    void spawnHeart(float x, float y);
    void spawnBigBubble(float x, float y, float radius, uint8_t hue, int8_t note = -1);
    void spawnPopBurst(float x, float y, uint8_t hue);
    void spawnTrailDot(float x, float y, float vx, float vy, uint8_t size);
    void spawnInkPuff(float x, float y);
    void spawnShockWave(float x, float y, float maxRadius, float duration, uint8_t style);
    void spawnPetal(float x, float y, float vx, float vy, uint8_t kind);
    void spawnMiniRipple(float x, float y);
    void spawnBioGlow(float x, float y, float vx, float vy);
    void triggerPufferBlast(int pufferIdx);
    bool inflatePufferByIndex(int idx, float x, float y);
    void setFishMood(Fish &f, FishMood m, float duration);
    void spawnLeavingFish(const Fish &f, FishMood farewellMood = FishMood::Note);
    int pickReplaceSlot(unsigned incomingSpecies, bool isAuto) const;
    int pickEcoAttractedGuest();
    void performDayNightShift(bool enteringNight);
    bool petFishAt(float x, float y);
    void stepAlarmAndSunrise(float dt);
    void stepFocusAndBreakTimers(float dt);
    void stepHydrateTimer(float dt);
    void stepWonder(float dt);
    void stepSocialTheater(float dt);
    void syncBabies();
    void stepBabies(float dt);
    void drawBackgroundWonder(uint16_t *p, float night, const uint8_t *rMap, const uint8_t *gMap, const uint8_t *bMap) const;
    void drawMidgroundWonder(uint16_t *p, float night, const uint8_t *rMap, const uint8_t *gMap, const uint8_t *bMap) const;
    void drawForegroundWeather(uint16_t *p, float night) const;
    bool addPellet(float x, float y, float drift, float sink, bool starlight = false, bool fairy = false);
    uint32_t heartSequence = 0;
    uint32_t randomState;
    uint32_t random();
    int grassX[GrassPatchCount] = {36, 208};
    float grassY[GrassPatchCount] = {186.0f, 171.0f};
    float grassTargetY[GrassPatchCount] = {186.0f, 171.0f};
    float grassFallVelocity[GrassPatchCount]{};
    bool grassSettling[GrassPatchCount]{};
    int draggedGrass = -1, grassDragOffset = 0;
    int grassDragOffsetY = 0;
    int caveX = 260, caveY = 189;
    float caveYFloat = 189.0f, caveTargetY = 189.0f;
    int caveDragOffsetX = 0, caveDragOffsetY = 0;
    bool caveDragged = false, caveSettling = false;
    float caveFallVelocity = 0;
    float caveExitX = 223, caveExitY = 185;
    float caveKnockBounce = 0, cavePeekUntil = 0;
    uint8_t cavePeekSpecies = 0;
    int8_t cavePeekFishIdx = -1;
    int waterPlantX[2] = {103, 293};
    float waterPlantY[2] = {211.0f, 206.0f};
    float waterPlantTargetY[2] = {211.0f, 206.0f};
    float waterPlantFallVelocity[2]{};
    bool waterPlantSettling[2]{};
    int draggedWaterPlant = -1, waterPlantDragOffsetX = 0;
    int waterPlantDragOffsetY = 0;
    float clamX = 148.0f, clamY = 222.0f, clamTargetY = 222.0f, clamFallVelocity = 0.0f;
    int clamDragOffsetX = 0, clamDragOffsetY = 0;
    bool clamDragged = false, clamSettling = false;
    float clamOpenUntil = 0, clamBounce = 0, clamBubbleTimer = 0;
    float nextAmbientBigBubble = 6.5f;
    float anemoneX = 74.0f, anemoneY = 217.0f, anemoneTargetY = 217.0f, anemoneFallVelocity = 0.0f;
    int anemoneDragOffsetX = 0, anemoneDragOffsetY = 0;
    bool anemoneDragged = false, anemoneSettling = false;
    struct CharmSlot {
        float x = 112.0f;
        float y = 224.0f;
        float fallVelocity = 0.0f;
        bool settling = false;
        float animAge = -1.0f;
        int8_t rollDir = 1;
        FishMood bottleMood = FishMood::Heart;
        float flutterPhase = 0.0f;
        float settleBounce = 0.0f;
        float bubbleCd = 0.0f;
        float glintUntil = 0.0f;
        float targetY = 224.0f;
    };
    CharmSlot charms[SeabedCharmCount]{
        {112.0f, 224.0f, 0.0f, false, -1.0f,  1, FishMood::Heart, 0.0f, 0.0f, 0.0f, 0.0f, 224.0f},
        {146.0f, 224.0f, 0.0f, false, -1.0f,  1, FishMood::Heart, 1.4f, 0.0f, 0.0f, 0.0f, 224.0f},
        {212.0f, 224.0f, 0.0f, false, -1.0f, -1, FishMood::Heart, 2.8f, 0.0f, 0.0f, 0.0f, 224.0f},
        {258.0f, 224.0f, 0.0f, false, -1.0f, -1, FishMood::Heart, 4.1f, 0.0f, 0.0f, 0.0f, 224.0f},
    };
    int8_t draggedCharmIdx = -1;
    uint8_t lastFocusCharm = 0;
    int charmDragOffsetX = 0, charmDragOffsetY = 0;
    float charmInspectCooldown = 9.0f;
    uint8_t seabedPropMask = AllSeabedPropsMask;
    bool dailySceneryRotate = true;
    bool unreadDiscovery = false;
    int charmIndexAtTouch(float x, float y) const;
    uint8_t activeCharmFocusIdx() const {
        if (draggedCharmIdx >= 0 && draggedCharmIdx < SeabedCharmCount) return uint8_t(draggedCharmIdx);
        return lastFocusCharm < SeabedCharmCount ? lastFocusCharm : 0u;
    }
    void syncLegacyEquippedCharm();
    float crabX = 166, crabY = 233.0f, crabTargetY = 233.0f, crabHomeX = 166.0f, crabFallVelocity = 0.0f;
    int crabDragOffsetX = 0, crabDragOffsetY = 0;
    bool crabDragged = false, crabSettling = false;
    float crabDir = -1, crabPause = 0, crabWalk = 0;
    float crabShyUntil = 0, crabHop = 0, crabWaveUntil = 0;
    int8_t crabTargetFood = -1;
    uint8_t crabEatenStreak = 0;
    float crabFullUntil = 0.0f;
    float crabStreakResetAt = 0.0f;
    float plantNourish[GrassPatchCount]{};
    float grassFishBrush[GrassPatchCount]{};
    float grassFishBrushVel[GrassPatchCount]{};
    float waterPlantFishBrush[GrassPatchCount]{};
    float waterPlantFishBrushVel[GrassPatchCount]{};
    float anemoneFishBrush = 0.0f;
    float anemoneFishBrushVel = 0.0f;
    struct MiniRipple { float x = 0, y = 0, age = 0; bool active = false; };
    MiniRipple miniRipples[4]{};
    struct BioGlow { float x = 0, y = 0, vx = 0, vy = 0, age = 0; bool active = false; };
    BioGlow bioGlows[28]{};
    struct SandTreasure { bool active = false, revealed = false; float x = 132.0f, y = 225.0f, age = 0.0f; uint8_t kind = 0; };
    SandTreasure treasure{};
    float nextTreasureIn = 55.0f;
    float treasureBannerUntil = 0.0f;
    float nextGlassPeekIn = 38.0f;
    float tankTrickCooldown = 0.0f;
    uint8_t lastAutoTrick = 255;
    float nextEelRelocateAt = 32.0f;
    // Night-exclusive Lanternfish glowing visitor (v31.0: full-depth random spawn & graceful undulating vertical cruise!)
    struct LanternVisitor {
        bool active = false;
        float x = -34.0f, y = 116.0f, vx = 13.0f;
        float targetY = 116.0f;
        float nextDepthAt = 5.0f;
        float phase = 0.0f;
        uint8_t bulbColor = 0; // 0=Gold, 1=Sakura Pink, 2=Ice Cyan
        float pulseUntil = -1.0f;
        float stayUntil = -1.0f;
        float nextIn = 46.0f;
    } lantern{};
    // Sunken miniature treasure chest + bubble-surfing column (draggable & persisted!)
    float chestX = 296.0f, chestY = 222.0f, chestTargetY = 222.0f, chestFallVelocity = 0.0f;
    int chestDragOffsetX = 0, chestDragOffsetY = 0;
    bool chestDragged = false, chestSettling = false;
    float chestOpenUntil = -1.0f;
    float chestBubbleCd = 0.25f;
    float chestBannerUntil = -1.0f;
    float musicBeatClock = 0.0f;
    bool pomoShortMode = false;
    bool pomoIsShort = false;
    bool focusAutoPure = false;
    bool focusAutoAmb = false;
    PureViewMode focusSavedPureView = PureViewMode::Off;
    AmbientMode focusSavedAmbMode = AmbientMode::Off;
    void restoreFocusImmersion();
    void scheduleMorningYawns();
    float shortDoneUntil = -1.0f;
    // Shy shell-swapping mini hermit crab (patrols left-center sand x=58..136)
    struct HermitCrab {
        float x = 96.0f, y = 231.0f, vx = 7.2f;
        float facing = 1.0f;
        uint8_t shellStyle = 0; // 0=Striped Conch, 1=Pink Coral, 2=Golden Nautilus
        float hideUntil = -1.0f;
        float inspectUntil = -1.0f;
        float danceUntil = -1.0f;
        bool spareActive = false;
        float spareX = 120.0f, spareY = 231.0f;
        uint8_t spareStyle = 1;
        float nextSpareIn = 36.0f;
    } hermit{};
    float hermitBannerUntil = -1.0f;
    // Midnight shooting star reflection & wish
    struct ShootingStar {
        bool active = false;
        bool wished = false;
        float age = 0.0f, duration = 2.6f;
        float startX = 56.0f, startY = 20.0f;
        float vx = 76.0f, vy = 15.0f;
        float nextIn = 28.0f;
    } star{};
    float starWishBannerUntil = -1.0f;
    // Stage 3: 3-star per-species hat wardrobe, laser dot toy, 4-7-8 breathing halo
    uint8_t speciesHats[TotalSpeciesCount]{};
    uint8_t crabHatStyle = 0; // v33.1 Unified 6-style hat wardrobe for Little Crab (same enum as speciesHats!)
    float laserX = 160.0f, laserY = 116.0f, laserVx = 92.0f, laserVy = 64.0f;
    float laserUntil = -1.0f, laserZigIn = 0.9f, laserBumpCd = 0.0f;
    float laserTrailX[4]{}, laserTrailY[4]{};
    float breathStart = -10.0f, breathUntil = -1.0f;
    uint8_t lastBreathPhase = 255;
    CustomBottleNote bottleNotes[MaxBottleNotes]{};
    uint8_t nextBottleNoteSlot = 0;
    uint8_t bottleNoteReadCursor = 0;
    int8_t activeBottleNoteIdx = -1;
    float bottleNoteCardUntil = -1.0f;
    CustomFishName fishNames[MaxCustomFishNames]{};
    uint8_t nextFishNameSlot = 0;
    int8_t namePopupFishIdx = -1;
    float namePopupUntil = -1.0f;
    uint8_t milestoneBadges = 0;
    uint16_t starWishes = 0;
    float badgeBannerUntil = -1.0f;
    float studioSyncedUntil = -1.0f;
    float backupRestoredUntil = -1.0f;
    float pickGardenEelColonyX(float oldBaseX);
    uint32_t lastPearlDateCode = 0;
    bool dailyPearlClaimed = false;
    float luckyPearlBannerUntil = 0.0f;
    uint8_t luckyPearlFortune = 0;
    float luckyPearlOrbAge = -1.0f;
    uint8_t hydrateIntervalMin = 0; // 0=off, 45, 60
    float hydrateElapsed = 0.0f;
    bool hydratePrompt = false;
    int8_t hydrateFishIdx = -1;
    float hydratePromptAge = 0.0f;
    float hydrateDoneUntil = 0.0f;
    char netSsid[40]{};
    int16_t lastSyncMin = -1;
    float waterWavePhase = 0.0f;
    bool stirring = false;
    float stirX = 0, stirY = 0, stirVx = 0, stirVy = 0, stirEnergy = 0, stirHoldTime = 0;
    float stirCenterX = 0, stirCenterY = 0, stirLastAngle = 0, stirAngleAccum = 0, stirPathLen = 0;
    bool stirHasAngle = false;
    float vortexCx = 160.0f, vortexCy = 112.0f, vortexTimer = 0.0f, vortexStrength = 0.0f, vortexAngle = 0.0f;
    float vortexDir = 1.0f;
    bool vortexRewarded = false;
    uint8_t bubbleCombo = 0;
    float bubbleComboUntil = 0.0f;
    float anemoneBounce = 0;
    float lastTrailX = -999, lastTrailY = -999;
    void splash(float x, float y);
    float tiltX = 0, tiltY = 0, disturbance = 0;
    float parallaxX = 0.0f, parallaxY = 0.0f; // Smooth IMU 3D parallax window offset in [-1..+1]
    float slosh = 0, sloshVelocity = 0;
    float waterCurrentX = 0.0f;
    float pitchSlosh = 0, pitchSloshVelocity = 0;
    float waterLapCd = 0.0f;
    float floaterZ = 0.58f, floaterZv = 0.0f;
    float iceFloeZ = 0.56f, iceFloeZv = 0.0f;
    float lotusZ = 0.58f, lotusZv = 0.0f;
    float iceFloeX = 84.0f, iceFloeVx = 0.0f, iceFloeWobble = 0.0f, iceBoopCooldown = 14.0f;
    uint8_t iceFloeTapStreak = 0;
    float iceFloeTapResetAt = -1.0f;
    int8_t iceBoopFishIdx = -1;
    float iceBoopApproachUntil = -1.0f;
    float lotusDflyUntil = -1.0f, lotusDflyNextIn = 32.0f;
    float rippleX = 0, rippleY = 0, rippleTime = 0;
    float rallyX = 0, rallyY = 0, rallyUntil = 0;
    float daylight = 1, daylightTarget = 1;
    float warmGlow = 0, warmGlowTarget = 0;
    int clockMin = -1;
    bool autoDayNight = true;
    bool curtainActive = false;
    bool lastNaturalNight = false;
    bool showBubbleClock = true;
    bool hourlyChimeEnabled = true;
    bool batteryEcoActive = false;
    int8_t batPctHint = -1;
    bool batUsbHint = true;
    uint16_t offlineDaysGap = 0;
    bool reunionGreeted = false;
    uint8_t autoSleepMin = 0; // 0=always on, 5, 15, 30
    TankTheme tankTheme = TankTheme::Sunlit;
    float pomoTotal = 0.0f, pomoRemaining = 0.0f, pomoDoneUntil = 0.0f;
    float pomoBreakTotal = 0.0f, pomoBreakRemaining = 0.0f, breakDoneUntil = -1.0f;
    uint8_t activePomoMinutes = 0;
    int8_t lastChimeHour = -1;
    float lastWaterTapTime = -10.0f;
    float feedSpreeUntil = -1.0f;
    bool snapPending = false;
    float photoFrameAge = -1.0f;
    float deskKnockUntil = -1.0f;
    float snowglobeStart = -10.0f;
    float snowglobeUntil = -1.0f;
    uint16_t *bgCache = nullptr;
    mutable float cachedNight = -1.0f;
    mutable float cachedWarm = -1.0f;
    mutable bool cachedDawn = false;
    mutable uint8_t cachedTheme = 255;
    struct CachedSprite { uint8_t w = 0, h = 0; const uint32_t *pixels = nullptr; };
    struct TrimmedProp {
        uint8_t w = 0, h = 0;
        uint8_t rowMinX[88]{};
        uint8_t rowMaxX[88]{};
        uint16_t rowOff[88]{};
        const uint32_t *pixels = nullptr;
    };
    CachedSprite propCache[7]{};
    TrimmedProp hotPropCache[4]{}; // 0=cave, 1=grass_left, 2=grass_right, 3=waterweed
    bool propCacheReady = false;
    bool hotPropCacheReady = false;
    bool quiet = false, muted = false, manualMuted = false;
    AmbientMode ambMode = AmbientMode::OceanFlow;
    PureViewMode pureViewMode = PureViewMode::Off;
    float hudPeekUntil = 0.0f;
    uint8_t musicNotesHit = 0;
    float musicSessionUntil = 0.0f, musicDoneUntil = 0.0f;
    bool glassMistEnabled = true;
    float nextMistIn = 1020.0f; // ~17 min initial calm period
    float mistWipeSfxUntil = 0.0f, mistCleanUntil = 0.0f, mistBonusUntil = 0.0f;
    float idleAttentionTimer = 0.0f, begAttentionUntil = 0.0f;
    int8_t begAttentionIdx = -1;
    uint32_t lastFedDateCode = 0;
    uint32_t lastDigestDateCode = 0;
    uint32_t plumpDropSettledDate = 0;
    int16_t lastDigestMin = -1;
    void syncOfflineDigestion(bool skipPlumpDrop = false);
    float lateNightYawnTimer = 6.0f;
    float crownGiftCooldown = 18.0f;
    uint8_t nightBubblePops = 0;
    float auroraVisitTimer = 0.0f;
    uint32_t pinnedSpeciesMask = 0;
    uint32_t dailyGoalDateCode = 0;
    uint8_t dailyGoals = 0;
    float dailyGoalBannerUntil = 0.0f;
    float randomBannerUntil = 0.0f;
    float cacheClearedUntil = 0.0f;
    uint8_t lastFishZone = 0;
    void triggerDailyFireworks();
    CalendarDate calDate{};
    int8_t realTempC = InvalidTempC;
    WeatherKind liveWeather = WeatherKind::Unknown;
    WeatherKind syncedWeather = WeatherKind::Unknown;
    WeatherOverride wxOverride = WeatherOverride::Auto;
    float greetingUntil = 0.0f;
    uint8_t greetingSlot = 0;
    SyncBanner syncBanner = SyncBanner::None;
    float syncBannerUntil = 0.0f;
    // v6.0 Seabed Air Stone Bubbler + Pentatonic Wind-Chime + Bedside Sunrise Alarm!
    uint8_t airStoneMode = 1; // 0=off, 1=soft fine curtain, 2=rich tumbling column
    float airStoneX = AirStoneDefaultX, airStoneY = AirStoneDefaultY, airStoneTargetY = AirStoneDefaultY, airStoneFallVelocity = 0.0f;
    int airStoneDragOffsetX = 0, airStoneDragOffsetY = 0;
    bool airStoneDragged = false, airStoneSettling = false;
    float airEmitAccum = 0.0f;
    float chargeBubbleAccum = 0.0f;
    float airBannerUntil = -1.0f;
    uint32_t airRng = 0x51A92026u;
    struct AirBubble { bool active = false; bool golden = false; float x = 0, y = 0, vx = 0, vy = 0, r = 2.0f; };
    AirBubble airBubbles[22]{};
    uint8_t chimeStreak = 0;
    float chimeWindowUntil = -1.0f;
    float chimeConcertUntil = -1.0f;
    bool autoDimEnabled = false;
    bool alarmEnabled = false;
    uint8_t alarmHour = 7, alarmMinute = 30;
    bool alarmRinging = false;
    float sunriseGlow = 0.0f;
    float alarmRingElapsed = 0.0f;
    float alarmChimeNext = 0.0f;
    float alarmWakeBannerUntil = -1.0f;
    uint32_t alarmDismissDay = 0;
    int16_t alarmDismissMin = -1;
    mutable float cachedSunrise = -1.0f;
    mutable bool cachedReefBaked = false;
    mutable uint8_t cachedWeather = 255;
    // v7.0/v26.0 Free-Roaming Golden Mystery Snail (LeftWall / Floor / RightWall / FrontGlass + Draggable Bubble-Parachute!)
    struct GoldenSnail {
        uint8_t surface = 0; // 0=LeftWall, 1=Floor, 2=RightWall, 3=FrontGlass
        int8_t dir = -1;     // -1=up on left wall, +1=down on left wall / right on floor / up on right wall
        float x = 11.0f, y = 146.0f, vy = 0.0f;
        float tuckedUntil = -1.0f;
        bool falling = false;
        bool dragged = false;
        int dragOffsetX = 0, dragOffsetY = 0;
        float fallSpin = 0.0f;
        float chuteBubbleCd = 0.0f;
        float frontVx = 7.2f, frontVy = -4.6f;
        float frontStayUntil = -1.0f;
        float frontCooldown = 26.0f;
        float mistCleaned = 0.0f;
        float cleanBannerUntil = -1.0f;
        float wavePhase = 0.0f;
        float nibbleUntil = -1.0f;
        float nibbleBubbleCd = 0.0f;
    } snail{};
    // v26.0 Wave-at-glass gesture tracker + autonomous micro-theater cooldowns
    float waveLastTurnX = 0.0f;
    float waveLastDir = 0.0f;
    uint8_t waveFlips = 0;
    float waveWindowStart = -10.0f;
    float waveGreetUntil = -1.0f;
    float eelPeekCooldown = 14.0f;
    float lotusBoopCooldown = 18.0f;
    float waveSurfCooldown = 8.0f;
    struct PaperBoat {
        bool active = false;
        float x = 160.0f, vx = 6.5f, phase = 0.0f, rock = 0.0f;
        float elapsed = 0.0f, duration = 42.0f;
        float nextBoatIn = 380.0f;
        float bannerUntil = -1.0f;
        float hopY = 0.0f, hopVy = 0.0f, waveCharge = 0.0f;
        int8_t lastTiltSign = 0;
    } boat{};
    BigClockStyle clockStyle = BigClockStyle::Classic;
    float bestieBannerUntil = -1.0f;
    float bestieCooldown = 14.0f;
    float sunbatheCooldown = 12.0f;
    uint32_t v7Rng = 0x7026BEEFu;
    // v8.0 Underwater Hide-and-Seek hidden mini-game (long-press stone cave!)
    struct HideSeekState {
        bool active = false;
        uint8_t totalCount = 0;
        uint8_t foundCount = 0;
        int8_t fishIdx[4]{-1, -1, -1, -1}; // Spot 0:Cave, 1:Grass0, 2:Grass1, 3:Anemone/Clam
        bool spotFound[4]{};
        float endAt = -1.0f;
        float bannerUntil = -1.0f;
        uint8_t bannerKind = 0; // 0=start, 1=found, 2=win, 3=over
        float nextClueBubble = 0.0f;
    } hideSeek{};
    float coldBreathTimer = 2.0f;
    // v9.0 Cross-species theater + Current Wave + Hourly Parade + Daily First-Meal Fortune Slip
    float currentWaveTimer = 0.0f;
    float currentWaveY = 112.0f;
    int8_t currentWaveDir = 1;
    float currentWaveBannerUntil = -1.0f;
    float swipeStartX = 0.0f, swipeStartY = 0.0f, swipeStartAt = -10.0f;
    float swipeMaxDevX = 0.0f;
    float swipeMaxDevY = 0.0f;
    uint8_t nextShowOffTrick = 0;
    bool swipeFired = false;
    float surfaceSprinkleAccum = 0.0f;
    uint8_t surfaceSprinkleCount = 0;
    float crabHermitCooldown = 14.0f, crabHermitMeetUntil = -1.0f;
    float hermitFriendCd = 16.0f;
    float boatBoopCooldown = 4.0f;
    uint32_t boatBoops = 0;
    float elevatorCooldown = 13.0f;
    float snailFishCooldown = 14.0f, snailFishMeetUntil = -1.0f;
    float paradeTimer = 0.0f, paradeBannerUntil = -1.0f;
    float paradeNextBubble = 0.0f;
    uint32_t fortuneDateCode = 0;
    float fortuneBannerUntil = -1.0f;
    uint8_t fortuneIdx = 0;
    void maybeTriggerDailyFortune(float x, float y);
    // v10.0 Grand Finale state
    struct RollingPearl {
        bool active = false;
        float x = 148.0f, y = 229.0f, vx = 24.0f, vy = 0.0f;
        float floorY = 229.0f, vFloor = 0.0f;
        float age = 0.0f, ttl = 14.0f, rot = 0.0f, boopCd = 0.0f;
    } pearl{};
    float pearlBannerUntil = -1.0f;
    uint16_t pearlBounces = 0;
    // v29.7 Moon-tap ripples, surface water-skim throttle & 4 living reef micro-theater cooldowns!
    float moonRippleUntil = -1.0f;
    float lastMoonTapAt = -10.0f;
    float surfaceSkimSfxUntil = -1.0f;
    float anemoneSnuggleCooldown = 26.0f;
    float clamSpontBubbleCooldown = 36.0f;
    float crabPearlBatCd = 0.0f;
    float chestPeekCooldown = 14.0f;
    float rainPeckCooldown = 18.0f;
    struct BioSand { bool active = false; float x = 0, y = 224.0f, age = 0.0f, r = 6.5f; };
    BioSand bioSand[18]{};
    float bioSandStepCd = 0.0f;
    void spawnBioSand(float x, float y, float r = 6.5f);
    struct Dragonfly {
        bool active = false;
        int8_t dir = 1;
        bool kissed = false;
        float x = -20.0f, y = 18.0f, vx = 42.0f;
        float age = 0.0f, wingPhase = 0.0f, kissX = 160.0f, nextIn = 22.0f;
    } dfly{};
    float wakeSparkAccum = 0.0f;
    float focusRewardBannerUntil = -1.0f;
    float favGreetBannerUntil = -1.0f;
    float feedAnticipateX = 160.0f, feedAnticipateY = 80.0f, feedAnticipateUntil = -1.0f;
    float snapSavedBannerUntil = -1.0f;
    PolaroidTxNotice polaroidNotice = PolaroidTxNotice::SavedOk;
    uint32_t v10Rng = 0x102026A5u;
    // v11.0 Caustics, Front-Glass Dewdrops & Living Theater 2.0 state (isolated v11Rng!)
    struct GlassDewdrop {
        bool active = false;
        float x = 0.0f, y = 36.0f, vx = 0.0f, vy = 9.0f;
        float r = 3.2f, pause = 0.0f, age = 0.0f;
    };
    GlassDewdrop dewdrops[3]{};
    float nextDewdropIn = 18.0f;
    uint32_t foodRaces = 0;
    float bubbleRingBreathCd = 18.0f;
    uint32_t v11Rng = 0x112026C3u;
    // v12.0 Split-flap clock animation, Windy/Rain Thunder atmosphere & USB plug/unplug ceremony!
    int flipFromMin = -1;
    float flipAnimAge = -1.0f;
    float stormFlashAge = -1.0f;
    float stormThunderAt = -1.0f;
    float nextStormFlashIn = 26.0f;
    float nextWindLeafIn = 2.5f;
    float usbBannerUntil = -1.0f;
    bool usbBannerPlugged = true;
    uint16_t usbBannerEstMin = 0;
    uint32_t v12Rng = 0x122026E7u;
    // v13.0 Distant Deep-Sea Silver Minnow School & Tactile Sand Puffs (isolated v13Rng!)
    struct DeepSchool {
        float cx = 96.0f, cy = 86.0f, vx = 11.0f, vy = 0.0f;
        float phase = 0.0f, boost = 0.0f, turnCd = 0.0f;
        int8_t dir = 1;
    } school{};
    struct SandPuff {
        bool active = false;
        float x = 0.0f, y = 228.0f, vx = 0.0f, vy = -14.0f;
        float r = 3.0f, age = 0.0f;
    };
    SandPuff sandPuffs[20]{};
    uint32_t v13Rng = 0x132026D1u;
    // v15.0 Self-balancing closed-loop plant growth/bloom + Egg->Hatchling Fry lifecycle (isolated v15Rng!)
    struct PlantEco {
        float growth = 0.46f;   // Strictly bounded [0.0..1.0]; visual sprouts scale smoothly & reset after bloom/trim!
        uint8_t bloomState = 0; // 0=None, 1=Bud, 2=Bloom
        float bloomAge = 0.0f;  // Elapsed seconds inside Bud (16s) or Bloom (75s)
        float grazeCd = 10.0f;  // Cooldown before next herbivore nibble (turtle/crab/snail)
        float trimCd = 0.0f;    // Cooldown after user swipe-trim
        float bloomCd = 12.0f;  // Rest period after a bloom cycle disperses pollen
    };
    struct PollenMote {
        bool active = false;
        bool isLeaf = false;    // false=glowing blossom pollen (drifts up), true=tender green trimmed leaf (drifts down)
        float x = 0.0f, y = 0.0f, vx = 0.0f, vy = 0.0f, age = 0.0f, ttl = 5.8f;
        uint8_t hue = 0;
    };
    struct EggClutch {
        bool active = false;
        uint8_t patch = 0;
        uint8_t species = 0;
        int8_t parentFishIdx = -1;
        uint8_t count = 4;
        float progress = 0.0f;      // [0.0..1.0]; offline cap <= 0.94 so user always sees the hatch moment!
        float jiggleUntil = -1.0f;
        float careCd = 0.0f;
        float nextBubbleIn = 2.4f;
        float offsetX = 0.0f;
    };
    struct HatchlingFry {
        bool active = false;
        bool graduating = false;
        uint8_t species = 0;
        int8_t parentIdx = -1;
        float x = 0.0f, y = 0.0f, vx = 0.0f, vy = 0.0f, z = 0.68f;
        float facing = 1.0f, phase = 0.0f;
        float growth = 0.0f;        // [0.0..1.0] -> graduates gracefully to open sea + drops Fairy Treat gift!
        float spinUntil = -1.0f;
        float gradTimer = 0.0f;
        float curiousUntil = -1.0f; // v16.0 Curious '?' moment when meeting Lanternfish / Blue Tears / Whale!
    };
    PlantEco plantEco[GrassPatchCount]{};
    PollenMote pollen[PollenPoolCap]{};
    EggClutch eggs{};
    HatchlingFry fry[MaxHatchlings]{};
    float nextEggCheckIn = 75.0f;
    uint16_t hatchedCount = 0;
    uint16_t bloomsCount = 0;
    float ecoBannerUntil = -1.0f;
    uint8_t ecoBannerKind = 0; // 0=none, 1=bloom, 2=trim, 3=eggLay, 4=eggHatch, 5=fryGraduate, 6=eggCare, 7..10=breed, 11=fishGrew
    uint8_t speciesGrowth[TotalSpeciesCount]{};
    float speciesPlumpF[TotalSpeciesCount]{};
    float juvenileFollowCooldown = 22.0f;
    int8_t pendingFfatSfx = -1;
    uint32_t v15Rng = 0x152026F3u;
    // v16.0 Jukebox title toast, Gyro liquid feedforward, Daily high/low forecast & PC companion messenger
    float jukeBannerUntil = -1.0f;
    uint8_t jukeBannerCode = 0;
    float gyroFeedX = 0.0f, gyroFeedY = 0.0f;
    int8_t dailyMinTempC = InvalidTempC, dailyMaxTempC = InvalidTempC;
    int8_t dailyRainProb = -1;
    float pcNoticeUntil = -1.0f;
    char pcNoticeLabel[16]{};
    // v17.0 Craft Harmony & Living Behavior Polish (isolated v17Rng!)
    bool crabSleeping = false;
    float crabWakeUntil = -1.0f;
    bool hermitSleeping = false;
    float hermitWakeUntil = -1.0f;
    float hermitFullUntil = -1.0f;
    float wonderCuriousCd = 4.0f;
    uint32_t v17Rng = 0x172026B9u;
    // v18.0 Four Seasons, Bedside Breathing Nightlight, Ring Dive, Gentle Knock & Social Micro-Theaters (isolated v18Rng!)
    struct AutumnLeaf {
        bool active = false;
        float x = 0.0f, y = 30.0f, vx = 4.5f, phase = 0.0f, age = 0.0f;
        uint8_t hue = 0; // 0=maple red, 1=golden ginkgo
    };
    struct BubblePass {
        bool active = false;
        float x = 0.0f, y = 0.0f, vx = 0.0f, vy = 0.0f, age = 0.0f;
        int8_t fromIdx = -1, targetIdx = -1;
        bool bounced = false;
    };
    AutumnLeaf autumnLeaves[3]{};
    BubblePass bubblePass{};
    float nightlightBoostUntil = -1.0f;
    float gentleKnockBannerUntil = -1.0f;
    float ringDiveBannerUntil = -1.0f;
    float noseKissBannerUntil = -1.0f;
    float ringDiveCooldown = 2.0f;
    float noseKissCooldown = 14.0f;
    float snailCrabGreetCd = 6.0f;
    float autumnLeafTimer = 7.0f;
    int8_t hermitTargetFood = -1;
    uint16_t ringDives = 0;
    uint16_t noseKisses = 0;
    uint32_t v18Rng = 0x182026D9u;
    // v19.0 Grand Polish Finale: 3-tone Nightlight, Blooming Water Lotus, Away Diary & 7-Day Focus History!
    uint8_t nightlightTone = 0; // 0=Warm Amber Candle, 1=Moonlight Deep Blue, 2=Rose Dawn Blush
    float nightlightToneBannerUntil = -1.0f;
    bool lotusBlooming = false;
    float lotusBloomAge = 0.0f;
    float lotusWobble = 0.0f;
    float lotusNextCheck = 42.0f;
    float lotusBannerUntil = -1.0f;
    uint8_t awayDiaryKind = 0; // 0=none, 1=egg progressed, 2=plant grew lush, 3=snail polished glass
    float awayDiaryUntil = -1.0f;
    uint32_t focusWeekDateCode = 0;
    uint16_t focusWeekMins[7]{}; // Index 6 = today, index 0 = 6 days ago
    void rollFocusWeekToDate(uint32_t todayCode);
    uint32_t v19Rng = 0x192026E3u;
    // v20.0 LTS Craft Perfection: Lotus day-open/night-fold rhythm & happy full-belly bubble burps!
    float lotusOpenBlend = 1.0f; // 1.0 = sunlit blooming open petals, 0.0 = dusk/night folded sleeping bud
    float fullBurpCd = 9.0f;
    uint16_t happyBurps = 0;
    uint32_t v20Rng = 0x202026A7u;
    // True-3D Bubble-Cat Easter Egg state (isolated catRng + fixed-size VFX pool, zero heap, relative timers!)
    struct BubbleCatFx {
        bool active = false;
        uint8_t kind = 0; // 0=bubble, 1=star, 2=heart, 3=tap-ring, 4=sleep-z
        float x = 0.0f, y = 0.0f, vx = 0.0f, vy = 0.0f;
        float life = 0.0f, maxLife = 1.0f, r = 2.0f;
    };
    struct BubbleCatState {
        static constexpr int FxCap = 28;
        static constexpr float PrePopDur = 0.22f;
        CatVisit visit = CatVisit::Ordinary;
        bool active = false;
        bool popped = false;
        bool prePop = false;
        bool exiting = false;
        bool fleeLeft = false;
        int8_t enterDir = 1; // +1 enters from left, -1 enters from right
        uint8_t pokeCount = 0;
        float x = -48.0f, y = 106.0f, vx = 0.0f, vy = 0.0f;
        float cruiseX = 160.0f, cruiseY = 104.0f;
        float recoilX = 0.0f, recoilY = 0.0f, recoilVx = 0.0f, recoilVy = 0.0f;
        float wobble = 0.0f, wobbleVel = 0.0f;
        float bubbleTension = 0.0f, bubbleScale = 1.0f;
        float t = 0.0f;
        float stayLeft = 36.0f;
        float nextIn = 132.0f;
        float poke1Timer = 0.0f;
        float nervousLeft = 0.0f;
        float shakePanicTimer = 0.0f;
        float prePopTimer = 0.0f;
        float popAge = 0.0f;
        float panicTimer = 0.0f;
        float popRingAge = -1.0f, popX = 0.0f, popY = 0.0f;
        float pokeDirX = 1.0f, pokeDirY = 0.0f;
        float sweatAlpha = 0.0f;
        float trailAccum = 0.0f, leakAccum = 0.0f, sleepZAccum = 0.0f;
        float fishCuriosityCd = 0.0f;
        // Smoothly damped 3D articulated cat pose
        float bodyYaw = 0.0f, bodyPitch = 0.0f, bodyRoll = 0.0f;
        float headYaw = 0.0f, headPitch = 0.0f, headRoll = 0.0f;
        float eyeOpen = 0.0f, gazeX = 0.0f, gazeY = 0.0f;
        float mouthOpen = 0.0f;
        float earTwitchL = 0.0f, earTwitchR = 0.0f, earPin = 0.0f;
        float pawLiftL = 0.0f, pawLiftR = 0.0f, pawReachL = 0.0f, pawReachR = 0.0f;
        float pawSpread = 0.0f, scrunch = 0.0f;
        float swimStretch = 0.0f, swimPhase = 0.0f;
        float tailWag = 0.0f, tailCurl = 0.90f, breath = 0.0f;
        BubbleCatFx fx[FxCap]{};
    } bubbleCat{};
    uint32_t catRng = 0x3DCA7999u;
    uint32_t catRand();
    float catRandf();
    void spawnBubbleCatFx(uint8_t kind, float x, float y, float vx, float vy, float maxLife, float r);
    void beginBubbleCatPrePop();
    void triggerBubbleCatPop();
    void stepBubbleCat(float dt);
    void drawBubbleCat(uint16_t *p, float night) const;
    void spawnPollenMote(float x, float y, float vx, float vy, bool isLeaf, uint8_t hue);
    void dispersePlantBloom(unsigned patch, bool byTap);
    void hatchEggClutch();
    void stepLivingEcosystem(float dt);
    void plantTipPos(unsigned patch, float &outX, float &outY) const;
    void eggClusterPos(float &outX, float &outY) const;
    uint32_t clockRebases = 0;
    EcoPreset ecoPreset = EcoPreset::Reef;
    uint8_t volumePercent = DefaultVolume;
    uint8_t savedVolume = DefaultVolume;
    float dayBrightness = 50.0f;
    float nightBrightness = float(NightDefaultBrightness);
    float brightnessOsdUntil = -1.0f;
    float quietBlend = 0, ambientTime = 0;
};

// v43.3 ESP32-S3 128-bit PIE SIMD burst copy (64 B/iter = 2 OPI PSRAM cache lines) with clean std::memcpy fallback!
void fastCopyFrame(void *dst, const void *src, size_t nBytes);

// v43.4 Storybook LCD wireless OTA progress overlay (stage: 0=writing, 1=verifying, 2=success/reboot, 3=error/aborted).
void drawOtaProgressOverlay(uint16_t *pixels, float progress01, uint8_t stage, const char *detail = nullptr);
}
