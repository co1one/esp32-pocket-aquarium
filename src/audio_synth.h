#pragma once
#include "scene.h"
#include <cmath>
#include <cstdint>
#include <algorithm>

namespace aquarium {

// Lightweight polyphonic procedural underwater sound synthesizer.
// Pure C++ (no hardware deps) so it can be unit-tested on host and streamed
// through ESP32-S3 I2S DMA on Core 0 with zero render-loop impact.
class AudioSynth {
public:
    static constexpr uint32_t SampleRate = 22050;
    static constexpr int MaxVoices = 8;

    void setMuted(bool value) { muted = value; }
    bool isMuted() const { return muted; }
    void setVolume(uint8_t percent) { volumePercent = percent > 100 ? 100 : percent; }
    uint8_t volume() const { return volumePercent; }
    void setAmbientEnabled(bool enabled) { ambientMode = enabled ? (ambientMode == AmbientMode::Off ? AmbientMode::OceanFlow : ambientMode) : AmbientMode::Off; }
    bool isAmbientEnabled() const { return ambientMode != AmbientMode::Off; }
    void setAmbientMode(AmbientMode mode) { ambientMode = mode; }
    AmbientMode getAmbientMode() const { return ambientMode; }
    void setNightAmbience(bool night) { nightAmbience = night; }
    void setLateNightSoft(bool soft) { lateNightSoft = soft; }
    bool isLateNightSoft() const { return lateNightSoft; }
    void setRainLevel(float level) { rainTarget = std::isfinite(level) ? (level < 0.0f ? 0.0f : (level > 1.0f ? 1.0f : level)) : 0.0f; }
    float rainLevel() const { return rainTarget; }
    void setSnowLevel(float level) { snowTarget = std::isfinite(level) ? (level < 0.0f ? 0.0f : (level > 1.0f ? 1.0f : level)) : 0.0f; }
    float snowLevel() const { return snowTarget; }
    void setWindLevel(float level) { windTarget = std::isfinite(level) ? (level < 0.0f ? 0.0f : (level > 1.0f ? 1.0f : level)) : 0.0f; }
    float windLevel() const { return windTarget; }
    void setWhalePresence(float level) { whaleTarget = std::isfinite(level) ? (level < 0.0f ? 0.0f : (level > 1.0f ? 1.0f : level)) : 0.0f; }
    float whalePresence() const { return whaleTarget; }
    void setTheme(TankTheme t) { audioTheme = t; }
    TankTheme theme() const { return audioTheme; }
    void setAirStoneLevel(uint8_t level) { airStoneTarget = level == 0 ? 0.0f : (level == 1 ? 0.55f : 1.0f); }
    float airStoneLevel() const { return airStoneTarget; }
    bool shouldStream(bool extClipActive = false) const {
        if (!muted && volumePercent > 0 && (ambientMode != AmbientMode::Off || airStoneTarget > 0.01f || active() || extClipActive)) return true;
        return (masterGain > 0.002f && (ambientGain > 0.002f || rainGain > 0.002f || snowGain > 0.002f || windGain > 0.002f || musicBoxGain > 0.002f || bowlGain > 0.002f || jukeGain > 0.002f || airStoneGain > 0.002f || revEnergy > 0.0015f || active() || extClipActive))
            || fabsf(outLpL) > 0.001f || fabsf(outLpR) > 0.001f;
    }

    void trigger(SoundEvent ev, float pan = 0.0f) {
        if (ev == SoundEvent::None || muted || volumePercent == 0) return;
        pendingPan = std::isfinite(pan) ? std::max(-1.0f, std::min(1.0f, pan)) : 0.0f;
        switch (ev) {
            case SoundEvent::TapWater: {
                // Soft warm liquid water-drop "bloop" with +-7% organic pitch life
                const float p = nextOrganicPitch();
                addVoice(340.0f * p, 650.0f * p, 0.072f, 0.25f, Wave::Sine, 0.0f, 0.0f);
                break;
            }
            case SoundEvent::ScatterFood:
                // 3 gentle warm liquid pellet drops (non-shrill midrange!)
                addVoice(420.0f, 640.0f, 0.058f, 0.21f, Wave::Sine, 0.0f, 0.00f);
                addVoice(500.0f, 740.0f, 0.058f, 0.19f, Wave::Sine, 0.0f, 0.050f);
                addVoice(580.0f, 840.0f, 0.064f, 0.17f, Wave::Sine, 0.0f, 0.100f);
                break;
            case SoundEvent::FeedEat: {
                // Soft organic underwater nibble-bloop with 160ms anti-overlap guard + +-7% organic pitch!
                if (feedEatCooldown > 0) break;
                feedEatCooldown = SampleRate * 160u / 1000u;
                const float p = nextOrganicPitch();
                addVoice(260.0f * p, 470.0f * p, 0.060f, 0.17f, Wave::Sine, 0.0f, 0.00f);
                addVoice(340.0f * p, 520.0f * p, 0.054f, 0.12f, Wave::Sine, 0.0f, 0.048f);
                break;
            }
            case SoundEvent::BubblePop: {
                // Pure juicy round underwater bubble "boop!" with +-7% natural size/pitch variation
                const float p = nextOrganicPitch();
                addVoice(290.0f * p, 760.0f * p, 0.054f, 0.25f, Wave::Sine, 0.0f, 0.0f);
                break;
            }
            case SoundEvent::PufferPuff:
                // Comical chubby rising elastic "puji~"
                addVoice(205.0f, 440.0f, 0.140f, 0.28f, Wave::SoftTri, 0.0f, 0.0f);
                break;
            case SoundEvent::PufferJet:
                // Playful bubbly descending "pururu~!"
                addVoice(610.0f, 220.0f, 0.215f, 0.26f, Wave::SoftTri, 32.0f, 0.0f);
                addVoice(380.0f, 700.0f, 0.068f, 0.16f, Wave::Sine, 0.0f, 0.070f);
                break;
            case SoundEvent::PufferBlast:
                // Comical bouncy mega-puff explosion "PU-BOING-prrr!" with warm bubbly splash!
                addVoice(265.0f, 105.0f, 0.135f, 0.30f, Wave::SoftTri, 0.0f, 0.00f);
                addVoice(250.0f, 155.0f, 0.145f, 0.20f, Wave::NoiseWater, 0.0f, 0.01f);
                addVoice(660.0f, 245.0f, 0.230f, 0.24f, Wave::SoftTri, 34.0f, 0.045f);
                addVoice(420.0f, 860.0f, 0.072f, 0.19f, Wave::Sine, 0.0f, 0.095f);
                break;
            case SoundEvent::BoxfishBubbles:
                // Rapid cute warm liquid staccato triplet "boop-boop-boop!" from Yellow Boxfish
                addVoice(380.0f, 680.0f, 0.042f, 0.22f, Wave::Sine, 0.0f, 0.000f);
                addVoice(440.0f, 760.0f, 0.042f, 0.22f, Wave::Sine, 0.0f, 0.054f);
                addVoice(510.0f, 860.0f, 0.048f, 0.24f, Wave::Sine, 0.0f, 0.108f);
                break;
            case SoundEvent::BelugaRing:
                // Warm cheerful ocean-aquarium Beluga ring hum "goo-loo~"
                addVoice(290.0f, 480.0f, 0.150f, 0.24f, Wave::Sine, 5.5f, 0.00f);
                addVoice(490.0f, 660.0f, 0.130f, 0.15f, Wave::Bell, 0.0f, 0.055f);
                break;
            case SoundEvent::TangZip:
                // Silky upward-swoosh dart sound "zwoooip!" for Blue Tang
                addVoice(300.0f, 860.0f, 0.098f, 0.22f, Wave::Sine, 0.0f, 0.00f);
                addVoice(560.0f, 340.0f, 0.088f, 0.14f, Wave::NoiseWater, 0.0f, 0.03f);
                break;
            case SoundEvent::FishHappy: {
                // Warm gentle underwater liquid bloop + mellow wooden marimba pluck (A4, organic +-7% life!)
                const float p = nextOrganicPitch();
                addVoice(320.0f * p, 510.0f * p, 0.066f, 0.16f, Wave::Sine, 0.0f, 0.00f);
                addVoice(440.00f * p, 440.00f * p, 0.115f, 0.13f, Wave::Bell, 0.0f, 0.048f);
                break;
            }
            case SoundEvent::ClamOpen:
                // Warm pastel pearl marimba arpeggio C4 -> E4 -> G4 -> C5
                addVoice(261.63f, 261.63f, 0.13f, 0.16f, Wave::Bell, 0.0f, 0.00f);
                addVoice(329.63f, 329.63f, 0.14f, 0.16f, Wave::Bell, 0.0f, 0.062f);
                addVoice(392.00f, 392.00f, 0.15f, 0.16f, Wave::Bell, 0.0f, 0.124f);
                addVoice(523.25f, 523.25f, 0.20f, 0.16f, Wave::Bell, 0.0f, 0.186f);
                break;
            case SoundEvent::CrabShy:
                // Cute soft wooden double tip-toe chirp
                addVoice(520.0f, 420.0f, 0.054f, 0.20f, Wave::SoftTri, 0.0f, 0.00f);
                addVoice(440.0f, 340.0f, 0.058f, 0.17f, Wave::SoftTri, 0.0f, 0.060f);
                break;
            case SoundEvent::Shake:
                // Soft muffled water swish + bubbly bloops
                addVoice(180.0f, 110.0f, 0.19f, 0.21f, Wave::NoiseWater, 0.0f, 0.00f);
                addVoice(300.0f, 580.0f, 0.068f, 0.18f, Wave::Sine, 0.0f, 0.035f);
                addVoice(390.0f, 720.0f, 0.068f, 0.16f, Wave::Sine, 0.0f, 0.095f);
                break;
            case SoundEvent::Discovery:
                // Warm wooden music-box discovery chord C4 -> E4 -> G4 -> C5!
                addVoice(261.63f, 261.63f, 0.15f, 0.16f, Wave::Bell, 0.0f, 0.00f);
                addVoice(329.63f, 329.63f, 0.16f, 0.16f, Wave::Bell, 0.0f, 0.075f);
                addVoice(392.00f, 392.00f, 0.17f, 0.17f, Wave::Bell, 0.0f, 0.150f);
                addVoice(523.25f, 523.25f, 0.28f, 0.18f, Wave::Bell, 0.0f, 0.225f);
                break;
            case SoundEvent::Shutdown:
                // Cozy descending goodnight lullaby E4 -> C4 -> G3
                addVoice(329.63f, 329.63f, 0.20f, 0.19f, Wave::Bell, 0.0f, 0.00f);
                addVoice(261.63f, 261.63f, 0.22f, 0.18f, Wave::Bell, 0.0f, 0.16f);
                addVoice(196.00f, 196.00f, 0.36f, 0.18f, Wave::Bell, 0.0f, 0.34f);
                break;
            case SoundEvent::WhaleSong:
                // Dreamy distant resonant whale hum (gentle warm rise then deep sigh)
                addVoice(155.0f, 226.0f, 0.62f, 0.24f, Wave::Sine, 2.2f, 0.00f);
                addVoice(310.0f, 452.0f, 0.56f, 0.07f, Wave::Sine, 0.0f, 0.04f);
                addVoice(222.0f, 146.0f, 0.78f, 0.22f, Wave::Sine, 1.8f, 0.48f);
                break;
            case SoundEvent::MermaidChime:
                // Warm underwater harp arpeggio G4 -> B4 -> D5 -> F#5/G5 (velvet top attenuation!)
                addVoice(392.00f, 392.00f, 0.16f, 0.15f, Wave::Bell, 0.0f, 0.00f);
                addVoice(493.88f, 493.88f, 0.17f, 0.15f, Wave::Bell, 0.0f, 0.062f);
                addVoice(587.33f, 587.33f, 0.19f, 0.14f, Wave::Bell, 0.0f, 0.124f);
                addVoice(659.25f, 659.25f, 0.28f, 0.14f, Wave::Bell, 0.0f, 0.186f);
                break;
            case SoundEvent::BottleOpen:
                // Round cork "pop!" + soft warm water chime
                addVoice(240.0f, 660.0f, 0.052f, 0.24f, Wave::Sine, 0.0f, 0.00f);
                addVoice(440.00f, 440.00f, 0.14f, 0.14f, Wave::Bell, 0.0f, 0.060f);
                addVoice(523.25f, 523.25f, 0.17f, 0.14f, Wave::Bell, 0.0f, 0.120f);
                break;
            case SoundEvent::CaveKnock:
                // Cute hollow double cobblestone knock "dong-dong!"
                addVoice(285.0f, 200.0f, 0.058f, 0.24f, Wave::SoftTri, 0.0f, 0.00f);
                addVoice(320.0f, 225.0f, 0.064f, 0.22f, Wave::SoftTri, 0.0f, 0.095f);
                break;
            case SoundEvent::SandDrop:
                // Soft muffled underwater sandy thud "puf~"
                addVoice(155.0f, 76.0f, 0.095f, 0.21f, Wave::Sine, 0.0f, 0.00f);
                addVoice(190.0f, 110.0f, 0.11f, 0.12f, Wave::NoiseWater, 0.0f, 0.00f);
                break;
            case SoundEvent::ChimeBell:
                // Gentle mellow woody underwater chime G4 -> B4 -> D5 (warm & cozy, zero shrill ding!)
                addVoice(392.00f, 392.00f, 0.19f, 0.14f, Wave::Bell, 0.0f, 0.00f);
                addVoice(493.88f, 493.88f, 0.21f, 0.14f, Wave::Bell, 0.0f, 0.11f);
                addVoice(587.33f, 587.33f, 0.29f, 0.15f, Wave::Bell, 0.0f, 0.22f);
                break;
            case SoundEvent::GlassTap:
                // Soft muffled underwater double glass tap (warm SoftTri — zero high-pitched clang!)
                addVoice(460.0f, 350.0f, 0.048f, 0.18f, Wave::SoftTri, 0.0f, 0.00f);
                addVoice(520.0f, 390.0f, 0.054f, 0.17f, Wave::SoftTri, 0.0f, 0.095f);
                break;
            case SoundEvent::MistWipe:
                // Soft gentle glass wipe "shhh-bloop"
                addVoice(620.0f, 840.0f, 0.065f, 0.14f, Wave::NoiseWater, 0.0f, 0.00f);
                addVoice(480.0f, 690.0f, 0.050f, 0.12f, Wave::Sine, 0.0f, 0.025f);
                break;
            case SoundEvent::OctopusInk:
                // Adorable bubbly pastel ink cloud "poof-bloop!"
                addVoice(260.0f, 175.0f, 0.11f, 0.24f, Wave::NoiseWater, 0.0f, 0.00f);
                addVoice(320.0f, 660.0f, 0.075f, 0.22f, Wave::SoftTri, 0.0f, 0.035f);
                break;
            case SoundEvent::PomodoroDone:
                // Soothing 4-note warm wooden marimba healing chord: C4 -> E4 -> G4 -> C5!
                addVoice(261.63f, 261.63f, 0.34f, 0.17f, Wave::Bell, 0.0f, 0.00f);
                addVoice(329.63f, 329.63f, 0.36f, 0.17f, Wave::Bell, 0.0f, 0.12f);
                addVoice(392.00f, 392.00f, 0.38f, 0.18f, Wave::Bell, 0.0f, 0.24f);
                addVoice(523.25f, 523.25f, 0.52f, 0.19f, Wave::Bell, 0.0f, 0.36f);
                break;
            case SoundEvent::WonderManta:
                // Graceful airy underwater harp glide A3 -> C4 -> E4
                addVoice(220.00f, 224.00f, 0.36f, 0.16f, Wave::Sine, 3.0f, 0.00f);
                addVoice(261.63f, 264.00f, 0.38f, 0.15f, Wave::Bell, 0.0f, 0.13f);
                addVoice(329.63f, 329.63f, 0.46f, 0.16f, Wave::Bell, 0.0f, 0.26f);
                break;
            case SoundEvent::WonderSub:
                // Playful distant warm mini-submarine sonar "ping... ping~"
                addVoice(440.00f, 440.00f, 0.28f, 0.17f, Wave::Sine, 0.0f, 0.00f);
                addVoice(440.00f, 440.00f, 0.32f, 0.10f, Wave::Sine, 0.0f, 0.42f);
                break;
            case SoundEvent::LuckyPearl:
                // Warm ascending pearl marimba arpeggio G4 -> B4 -> D5 -> E5!
                addVoice(392.00f, 392.00f, 0.18f, 0.15f, Wave::Bell, 0.0f, 0.00f);
                addVoice(493.88f, 493.88f, 0.20f, 0.15f, Wave::Bell, 0.0f, 0.072f);
                addVoice(587.33f, 587.33f, 0.22f, 0.15f, Wave::Bell, 0.0f, 0.144f);
                addVoice(659.25f, 659.25f, 0.36f, 0.15f, Wave::Bell, 0.0f, 0.216f);
                break;
            case SoundEvent::HydrateCue:
                // Soft gentle 2-note liquid chime E4 -> A4 (friendly, never startling!)
                addVoice(329.63f, 340.0f, 0.18f, 0.15f, Wave::Bell, 0.0f, 0.00f);
                addVoice(440.00f, 440.0f, 0.26f, 0.15f, Wave::Bell, 0.0f, 0.14f);
                break;
            case SoundEvent::SurfaceKiss: {
                // Whisper-soft tiny water-surface 'boop' droplet with +-7% organic pitch
                const float p = nextOrganicPitch();
                addVoice(360.0f * p, 640.0f * p, 0.050f, 0.13f, Wave::Sine, 0.0f, 0.00f);
                break;
            }
            case SoundEvent::WaterLap: {
                // v29.3 Velvety low-passed glass-bowl liquid wave swish when tilting left/right or forward/back!
                const float p = nextOrganicPitch();
                addVoice(135.0f * p, 240.0f * p, 0.24f, 0.13f, Wave::NoiseWater, 0.0f, 0.00f);
                addVoice(185.0f * p, 265.0f * p, 0.11f, 0.09f, Wave::Sine, 0.0f, 0.045f);
                break;
            }
            case SoundEvent::BlueTears:
                // Silky warm night-ocean bioluminescence chime E4 -> G#4 -> B4 (deep & dreamy, never piercing!)
                addVoice(329.63f, 329.63f, 0.26f, 0.14f, Wave::Bell, 0.0f, 0.00f);
                addVoice(415.30f, 415.30f, 0.28f, 0.14f, Wave::Bell, 0.0f, 0.12f);
                addVoice(493.88f, 493.88f, 0.38f, 0.14f, Wave::Bell, 0.0f, 0.24f);
                break;
            case SoundEvent::VortexSwirl:
                // Silky swirling underwater current + soft rising water harp shimmer!
                addVoice(200.0f, 380.0f, 0.30f, 0.17f, Wave::NoiseWater, 0.0f, 0.00f);
                addVoice(329.63f, 392.00f, 0.18f, 0.14f, Wave::Bell, 0.0f, 0.05f);
                addVoice(523.25f, 523.25f, 0.26f, 0.14f, Wave::Bell, 0.0f, 0.16f);
                break;
            case SoundEvent::BubbleComboMax:
                // Joyful warm wooden pentatonic flourish: G4 -> A4 -> C5 -> E5!
                addVoice(392.00f, 392.00f, 0.20f, 0.16f, Wave::Bell, 0.0f, 0.00f);
                addVoice(440.00f, 440.00f, 0.22f, 0.16f, Wave::Bell, 0.0f, 0.072f);
                addVoice(523.25f, 523.25f, 0.26f, 0.16f, Wave::Bell, 0.0f, 0.144f);
                addVoice(659.25f, 659.25f, 0.36f, 0.15f, Wave::Bell, 0.0f, 0.216f);
                break;
            case SoundEvent::GiggleBubbles:
                // Ticklish belly-giggle: 3 bouncy warm liquid bubble chirps ("咕噜噜!")
                addVoice(330.0f, 560.0f, 0.056f, 0.18f, Wave::Sine, 0.0f, 0.00f);
                addVoice(395.0f, 650.0f, 0.056f, 0.18f, Wave::Sine, 0.0f, 0.058f);
                addVoice(460.0f, 740.0f, 0.064f, 0.17f, Wave::Sine, 0.0f, 0.116f);
                break;
            case SoundEvent::CuteBurp:
                // Soft round comical full-belly bubble burp ("啵噜~")
                addVoice(185.0f, 340.0f, 0.095f, 0.22f, Wave::Sine, 12.0f, 0.00f);
                addVoice(340.0f, 600.0f, 0.065f, 0.17f, Wave::Sine, 0.0f, 0.075f);
                break;
            case SoundEvent::FlipWhoosh:
                // Silky 360° underwater somersault swirl + warm bubble pop!
                addVoice(220.0f, 460.0f, 0.18f, 0.16f, Wave::NoiseWater, 0.0f, 0.00f);
                addVoice(380.0f, 720.0f, 0.075f, 0.18f, Wave::Sine, 0.0f, 0.085f);
                break;
            case SoundEvent::PetPurr:
                // Warm cozy two-note liquid marimba nuzzle for head-pet
                addVoice(330.0f, 330.0f, 0.12f, 0.15f, Wave::Sine, 0.0f, 0.00f);
                addVoice(392.0f, 440.0f, 0.15f, 0.14f, Wave::Bell, 0.0f, 0.075f);
                break;
            case SoundEvent::HuffPout:
                // Snappy comic sulky puff ("哼噗!") for 3-tap teasing & nose-to-nose squabbles
                addVoice(380.0f, 180.0f, 0.085f, 0.19f, Wave::NoiseWater, 0.0f, 0.00f);
                addVoice(310.0f, 220.0f, 0.095f, 0.18f, Wave::Sine, 0.0f, 0.02f);
                break;
            case SoundEvent::KeepyBoop: {
                // Soft elastic bubble boop ("咚啵!") with +-7% playful pitch variation
                const float p = nextOrganicPitch();
                addVoice(310.0f * p, 580.0f * p, 0.072f, 0.20f, Wave::Sine, 0.0f, 0.00f);
                break;
            }
            case SoundEvent::ShutterClick:
                // Soft mechanical camera shutter ("咔嚓") + mellow woody marimba note
                addVoice(720.0f, 290.0f, 0.030f, 0.19f, Wave::NoiseWater, 0.0f, 0.00f);
                addVoice(580.0f, 240.0f, 0.034f, 0.16f, Wave::NoiseWater, 0.0f, 0.046f);
                addVoice(440.00f, 440.00f, 0.18f, 0.12f, Wave::Bell, 0.0f, 0.088f);
                break;
            case SoundEvent::SunriseAlarm:
                // Gentle escalating sunrise harp arpeggio in warm midrange (C4 -> E4 -> G4 -> B4 -> C5)
                addVoice(261.63f, 261.63f, 0.55f, 0.18f, Wave::Bell, 0.0f, 0.00f);
                addVoice(329.63f, 329.63f, 0.55f, 0.19f, Wave::Bell, 0.0f, 0.16f);
                addVoice(392.00f, 392.00f, 0.62f, 0.20f, Wave::Bell, 0.0f, 0.32f);
                addVoice(493.88f, 493.88f, 0.68f, 0.19f, Wave::Bell, 0.0f, 0.48f);
                addVoice(523.25f, 523.25f, 0.90f, 0.21f, Wave::Sine, 4.5f, 0.64f);
                break;
            case SoundEvent::ChimeConcert:
                // Warm wooden 5-note pentatonic celebration (C4..C5)
                addVoice(261.63f, 261.63f, 0.34f, 0.17f, Wave::Bell, 0.0f, 0.00f);
                addVoice(293.66f, 293.66f, 0.34f, 0.17f, Wave::Bell, 0.0f, 0.075f);
                addVoice(329.63f, 329.63f, 0.38f, 0.18f, Wave::Bell, 0.0f, 0.150f);
                addVoice(392.00f, 392.00f, 0.44f, 0.18f, Wave::Bell, 0.0f, 0.225f);
                addVoice(523.25f, 523.25f, 0.60f, 0.19f, Wave::Bell, 0.0f, 0.300f);
                break;
            case SoundEvent::DistantThunder:
                // Ultra-soft muffled underwater distant summer rain thunder (gentle & deeply soothing, never jarring!)
                addVoice(76.0f, 44.0f, 1.65f, 0.14f, Wave::NoiseWater, 0.0f, 0.00f);
                addVoice(64.0f, 42.0f, 1.80f, 0.13f, Wave::Sine, 2.2f, 0.12f);
                break;
            case SoundEvent::BloomChime:
                // Gentle warm botanical kalimba bloom (G4 -> B4 -> D5)
                addVoice(392.00f, 392.00f, 0.16f, 0.15f, Wave::Bell, 0.0f, 0.00f);
                addVoice(493.88f, 493.88f, 0.18f, 0.15f, Wave::Bell, 0.0f, 0.065f);
                addVoice(587.33f, 587.33f, 0.24f, 0.16f, Wave::Sine, 4.0f, 0.130f);
                break;
            case SoundEvent::LeafTrim:
                // Crisp gentle aquatic snip + buoyant leaf-drop bubbles
                addVoice(520.0f, 310.0f, 0.055f, 0.16f, Wave::NoiseWater, 0.0f, 0.00f);
                addVoice(420.0f, 760.0f, 0.050f, 0.18f, Wave::Sine, 0.0f, 0.035f);
                addVoice(510.0f, 880.0f, 0.055f, 0.16f, Wave::Sine, 0.0f, 0.080f);
                break;
            case SoundEvent::EggLay:
                // Tender lullaby triplet C4 -> E4 -> G4 (soft maternal warmth)
                addVoice(261.63f, 261.63f, 0.22f, 0.17f, Wave::Sine, 3.0f, 0.00f);
                addVoice(329.63f, 329.63f, 0.24f, 0.17f, Wave::Bell, 0.0f, 0.09f);
                addVoice(392.00f, 392.00f, 0.34f, 0.18f, Wave::Bell, 0.0f, 0.18f);
                break;
            case SoundEvent::EggHatch:
                // Joyful liquid shell-pop + warm wooden baby harp celebration!
                addVoice(310.0f, 760.0f, 0.056f, 0.20f, Wave::Sine, 0.0f, 0.00f);
                addVoice(392.00f, 392.00f, 0.22f, 0.15f, Wave::Bell, 0.0f, 0.055f);
                addVoice(523.25f, 523.25f, 0.26f, 0.16f, Wave::Bell, 0.0f, 0.125f);
                addVoice(587.33f, 587.33f, 0.38f, 0.16f, Wave::Sine, 4.5f, 0.195f);
                break;
            case SoundEvent::MusicNote0: case SoundEvent::MusicNote1:
            case SoundEvent::MusicNote2: case SoundEvent::MusicNote3:
            case SoundEvent::MusicNote4: case SoundEvent::MusicNote5:
            case SoundEvent::MusicNote6: case SoundEvent::MusicNote7: {
                // Warm woody kalimba pentatonic octave (C4..E5, zero ear-piercing high harmonics!)
                static constexpr float scale[8] = {
                    261.63f, 293.66f, 329.63f, 392.00f, 440.00f, 523.25f, 587.33f, 659.25f
                };
                const int idx = static_cast<int>(ev) - static_cast<int>(SoundEvent::MusicNote0);
                const float f = scale[idx & 7];
                addVoice(f, f, 0.26f, 0.17f, Wave::Bell, 0.0f, 0.00f);
                break;
            }
            case SoundEvent::TurntableTick: {
                // Velvety aquatic wood-bead detent whisper when crossing 90-deg turntable quadrants
                const float p = nextOrganicPitch();
                addVoice(360.0f * p, 490.0f * p, 0.028f, 0.085f, Wave::Sine, 0.0f, 0.0f);
                break;
            }
            case SoundEvent::SeahorseSlurp: {
                // v43.3 Cute upward liquid straw-slurp "chuu-p!" for Seahorse & Ice Leafy Seadragon suction feeding!
                const float p = nextOrganicPitch();
                addVoice(240.0f * p, 720.0f * p, 0.056f, 0.22f, Wave::Sine, 0.0f, 0.000f);
                addVoice(540.0f * p, 860.0f * p, 0.038f, 0.16f, Wave::Sine, 0.0f, 0.044f);
                break;
            }
            case SoundEvent::BabyGiggle: {
                // v43.3 Tiny joyful double bubble-giggle "bloop-pipi~" when baby fish catches parent's shared crumb!
                const float p = nextOrganicPitch();
                addVoice(500.0f * p, 820.0f * p, 0.044f, 0.17f, Wave::Sine, 0.0f, 0.000f);
                addVoice(620.0f * p, 960.0f * p, 0.048f, 0.16f, Wave::Sine, 0.0f, 0.056f);
                addVoice(659.25f, 659.25f, 0.110f, 0.11f, Wave::Bell, 0.0f, 0.098f);
                break;
            }
            default:
                break;
        }
    }

    bool active() const {
        for (const auto &v : voices) {
            if (v.active) return true;
        }
        return false;
    }

    // Fast continuous sine approximation for rad in [0, 2*pi], max error ~0.001, zero libm/Flash calls.
    static inline float fastSin(float rad) {
        const float x = rad - 3.14159265f;
        const float y = 1.27323954f * x - 0.40528473f * x * fabsf(x);
        return -(0.225f * (y * fabsf(y) - y) + y);
    }

    // Renders `frames` interleaved stereo int16 samples (L, R, L, R...).
    // Optional `extJukeMono` (FFat Hi-Fi Jukebox/Alarm track) and `extSfxMono` (FFat fun soundboard/greet clip)
    // mix seamlessly BEFORE the underwater glass-tank reverb & soft-clip limiter!
    void renderStereo(int16_t *out, size_t frames,
                      const int16_t *extJukeMono = nullptr, float extJukeTarget = 0.0f,
                      const int16_t *extSfxMono = nullptr, float extSfxTarget = 0.0f) {
        if (!out || !frames) return;
        if (!std::isfinite(outLpL)) outLpL = 0.0f;
        if (!std::isfinite(outLpR)) outLpR = 0.0f;
        if (!std::isfinite(revLp)) revLp = 0.0f;
        const float normVol = volumePercent * 0.01f;
        const float curvedVol = normVol * (0.20f + 0.80f * normVol);
        const float targetGain = (muted || volumePercent == 0) ? 0.0f : (MaxMasterGain * curvedVol);
        const bool soundOn = !muted && volumePercent > 0;
        const float targetAmbient = (soundOn && ambientMode != AmbientMode::Off)
            ? (ambientMode == AmbientMode::OceanFlow ? 1.0f
               : ambientMode == AmbientMode::MusicBox ? 0.40f
               : ambientMode == AmbientMode::CrystalBowl ? 0.34f
               : ambientMode == AmbientMode::Jukebox ? 0.24f : 0.45f)
            : 0.0f;
        const float targetRain = (soundOn && (ambientMode == AmbientMode::RainNight || (ambientMode != AmbientMode::Off && rainTarget > 0.01f)))
            ? (ambientMode == AmbientMode::RainNight ? std::max(0.85f, rainTarget) : rainTarget)
            : 0.0f;
        const float targetSnow = (soundOn && ambientMode != AmbientMode::Off && snowTarget > 0.01f) ? snowTarget : 0.0f;
        const float targetWind = (soundOn && ambientMode != AmbientMode::Off && windTarget > 0.01f) ? windTarget : 0.0f;
        const float targetMusicBox = (soundOn && ambientMode == AmbientMode::MusicBox) ? 1.0f : 0.0f;
        const float targetBowl = (soundOn && ambientMode == AmbientMode::CrystalBowl) ? 1.0f : 0.0f;
        const float targetJuke = (soundOn && extJukeMono && extJukeTarget > 0.005f) ? extJukeTarget : 0.0f;
        const float targetAirStone = (soundOn && airStoneTarget > 0.01f) ? airStoneTarget : 0.0f;
        const bool extSfxOn = (soundOn && extSfxMono && extSfxTarget > 0.005f);
        uint8_t activeVoiceCount = 0;
        for (const auto &v : voices) {
            if (v.active) ++activeVoiceCount;
        }
        const bool anyVoice = activeVoiceCount > 0;
        const uint8_t targetDuckQ8 = (extSfxOn || activeVoiceCount >= 2u) ? 210u : 255u; // ~0.82x gentle bed ducking during SFX/chords
        // Update ultra-slow breathing wave LFOs once per chunk (~23ms) instead of every sample.
        const float chunkDt = float(frames) / float(SampleRate);
        ambWave1 += 6.2831853f * 0.133f * chunkDt;
        if (ambWave1 >= 6.2831853f) ambWave1 -= 6.2831853f;
        ambWave2 += 6.2831853f * 0.208f * chunkDt;
        if (ambWave2 >= 6.2831853f) ambWave2 -= 6.2831853f;
        whaleDuck += (whaleTarget - whaleDuck) * std::min(1.0f, chunkDt * 1.4f);
        const float swell = 0.65f + 0.22f * fastSin(ambWave1) + 0.13f * fastSin(ambWave2);
        // When the colossal deep-sea whale glides past, subtly deepen & soften water flow for cavernous underwater presence!
        const float lpCoeff = (nightAmbience ? 0.058f : 0.082f) * (1.0f - 0.36f * whaleDuck);
        const float waterScale = (nightAmbience ? 0.25f : 0.30f) * swell * (1.0f - 0.22f * whaleDuck);

        for (size_t i = 0; i < frames; ++i) {
            // v43.1 Studio-grade asymmetric master fade + lush ~250ms soundscape crossfade envelope:
            // Fast ~10ms attack keeps tap/bubble SFX instant; velvety ~225-260ms lullaby fade-out when
            // muting/entering quiet mode/sleeping (targetGain == 0); silky ~200ms swell-in when unmuting ambient!
            const float mCoeff = (targetGain < 0.001f) ? 0.00118f
                               : (targetGain < masterGain) ? 0.0044f
                               : ((anyVoice || extSfxOn) ? 0.0095f : 0.00085f);
            masterGain += (targetGain - masterGain) * mCoeff;
            ambientGain += (targetAmbient - ambientGain) * 0.00055f;
            rainGain += (targetRain - rainGain) * 0.00052f;
            snowGain += (targetSnow - snowGain) * 0.00048f;
            windGain += (targetWind - windGain) * 0.00052f;
            musicBoxGain += (targetMusicBox - musicBoxGain) * 0.00055f;
            bowlGain += (targetBowl - bowlGain) * 0.00052f;
            jukeGain += (targetJuke - jukeGain) * 0.00060f;
            airStoneGain += (targetAirStone - airStoneGain) * 0.00065f;
            // Click-free ~3.5ms attack/release ramp on external FFat SFX clips + smooth ~18ms bed ducking!
            if (extSfxOn) {
                if (sfxGainQ10 < 1024u) sfxGainQ10 = (sfxGainQ10 + 14u > 1024u) ? 1024u : uint16_t(sfxGainQ10 + 14u);
            } else if (sfxGainQ10 > 0u) {
                sfxGainQ10 = (sfxGainQ10 > 12u) ? uint16_t(sfxGainQ10 - 12u) : 0u;
            }
            if ((i & 7u) == 0u) {
                if (sfxDuckQ8 > targetDuckQ8) --sfxDuckQ8;
                else if (sfxDuckQ8 < targetDuckQ8) ++sfxDuckQ8;
            }
            const float bedDuck = float(sfxDuckQ8) * (1.0f / 255.0f);
            float mix = 0.0f;
            float mixL = 0.0f, mixR = 0.0f;
            float wetSend = 0.0f;
            if (extJukeMono && jukeGain > 0.001f) {
                const float js = (float(extJukeMono[i]) * (1.0f / 32768.0f)) * jukeGain * bedDuck * (nightAmbience ? 0.72f : 1.0f);
                mix += js * 0.84f;
                wetSend += js * 0.22f;
            }
            if (extSfxMono && extSfxTarget > 0.005f && sfxGainQ10 > 0u) {
                const float sfxEnv = float(sfxGainQ10) * (1.0f / 1024.0f);
                const float ss = (float(extSfxMono[i]) * (1.0f / 32768.0f)) * extSfxTarget * sfxEnv * (nightAmbience ? 0.78f : 1.0f);
                mix += ss * 0.90f;
                wetSend += ss * 0.28f;
            }
            // 14-second ultra-gentle natural tidal breathing envelope (+-14% organic ebb & flow for long listening!).
            tidalPhase += (6.2831853f / (14.0f * float(SampleRate)));
            if (tidalPhase >= 6.2831853f) tidalPhase -= 6.2831853f;
            const float tidalEnv = 0.86f + 0.14f * fastSin(tidalPhase);

            // 1) Velvety 2-pole low-passed ocean flow whisper + soft warm bubble murmurs.
            if (ambientGain > 0.001f) {
                ambientNoise = ambientNoise * 1664525u + 1013904223u;
                const float white = float(int32_t(ambientNoise) >> 16) * (1.0f / 32768.0f);
                ambLp1 += (white - ambLp1) * lpCoeff;
                ambLp2 += (ambLp1 - ambLp2) * lpCoeff;
                ambDc  += (ambLp2 - ambDc) * 0.018f;
                const float ambWater = (ambLp2 - ambDc) * waterScale;
                float ambBubble = 0.0f;

                if (ambBubbleSamplesLeft == 0) {
                    if (ambNextBubble > 0) {
                        --ambNextBubble;
                    } else {
                        ambientNoise = ambientNoise * 1664525u + 1013904223u;
                        const uint32_t r = ambientNoise >> 16;
                        ambBubblePan = (float(int((r >> 8) & 63u) - 32) / 32.0f) * 0.35f;
                        if (nightAmbience && (r % 5) == 0) {
                            ambBubbleF0 = 180.0f + float(r % 45);
                            ambBubbleF1 = ambBubbleF0 * 1.22f;
                            ambBubbleTotal = SampleRate * 360 / 1000;
                        } else {
                            ambBubbleF0 = (nightAmbience ? 185.0f : 210.0f) + float(r % 95);
                            ambBubbleF1 = ambBubbleF0 * (1.48f + float((r >> 5) % 35) * 0.01f);
                            ambBubbleTotal = SampleRate * (62 + (r % 38)) / 1000;
                        }
                        ambBubbleSamplesLeft = ambBubbleTotal;
                        ambBubblePhase = 0.0f;
                        if (!nightAmbience && !ambTwinPending && (r % 100) < 30) {
                            ambTwinPending = true;
                            ambNextBubble = SampleRate * 115 / 1000;
                        } else {
                            ambTwinPending = false;
                            const uint32_t gapMs = nightAmbience ? (3200 + (r % 2800)) : (2100 + (r % 2100));
                            ambNextBubble = SampleRate * gapMs / 1000;
                        }
                    }
                }
                if (ambBubbleSamplesLeft > 0) {
                    const uint32_t idx = ambBubbleTotal - ambBubbleSamplesLeft;
                    const float p = float(idx) / float(ambBubbleTotal);
                    const float freq = ambBubbleF0 + (ambBubbleF1 - ambBubbleF0) * p;
                    ambBubblePhase += (6.2831853f * freq) * (1.0f / float(SampleRate));
                    if (ambBubblePhase >= 6.2831853f) ambBubblePhase -= 6.2831853f;
                    const float env = 4.0f * p * (1.0f - p);
                    ambBubble = fastSin(ambBubblePhase) * env * env * (nightAmbience ? 0.07f : 0.095f);
                    --ambBubbleSamplesLeft;
                }
                const float gainEnv = ambientGain * tidalEnv * bedDuck;
                const float waterOut = ambWater * gainEnv;
                const float bubbleOut = ambBubble * gainEnv;
                const float bedPan = 0.10f * fastSin(tidalPhase * 0.5f);
                mixL += waterOut * (1.0f - bedPan) + bubbleOut * (1.0f - ambBubblePan);
                mixR += waterOut * (1.0f + bedPan) + bubbleOut * (1.0f + ambBubblePan);
                wetSend += (waterOut + bubbleOut) * 0.18f;
            }

            // 2) Silky warm rainfall hush (2-pole filtered — zero harsh static!) + gentle sparse pond droplets.
            if (rainGain > 0.002f) {
                ambientNoise = ambientNoise * 1664525u + 1013904223u;
                const float rWhite = float(int32_t(ambientNoise) >> 16) * (1.0f / 32768.0f);
                rainLp += (rWhite - rainLp) * 0.088f;
                rainLp2 += (rainLp - rainLp2) * 0.088f;
                rainHp += (rainLp2 - rainHp) * 0.022f;
                float rSample = (rainLp2 - rainHp) * (0.17f * swell);
                if (rainDropLeft == 0) {
                    if (rainNextDrop > 0) {
                        --rainNextDrop;
                    } else {
                        ambientNoise = ambientNoise * 1664525u + 1013904223u;
                        const uint32_t rr = ambientNoise >> 16;
                        // Warm gentle pond droplets (270-510 Hz, calm spacing — never sharp electronic chirps!)
                        rainDropF0 = 270.0f + float(rr % 210);
                        rainDropF1 = rainDropF0 * (1.20f + float((rr >> 4) % 18) * 0.01f);
                        rainDropTotal = SampleRate * (32 + (rr % 26)) / 1000;
                        rainDropLeft = rainDropTotal;
                        rainDropPhase = 0.0f;
                        rainNextDrop = SampleRate * (260 + (rr % 380)) / 1000;
                    }
                }
                if (rainDropLeft > 0) {
                    const uint32_t idx = rainDropTotal - rainDropLeft;
                    const float p = float(idx) / float(rainDropTotal);
                    const float freq = rainDropF0 + (rainDropF1 - rainDropF0) * p;
                    rainDropPhase += (6.2831853f * freq) * (1.0f / float(SampleRate));
                    if (rainDropPhase >= 6.2831853f) rainDropPhase -= 6.2831853f;
                    const float env = 4.0f * p * (1.0f - p);
                    rSample += fastSin(rainDropPhase) * env * env * 0.068f;
                    --rainDropLeft;
                }
                mix += rSample * rainGain * tidalEnv * bedDuck;
            }

            // 2B) v43.3 Winter Snow Ambience: hushed cozy hearth warmth + delicate sparse winter crystal chimes!
            if (snowGain > 0.002f) {
                ambientNoise = ambientNoise * 1664525u + 1013904223u;
                const float sWhite = float(int32_t(ambientNoise) >> 16) * (1.0f / 32768.0f);
                snowHearthLp += (sWhite - snowHearthLp) * 0.032f;
                snowHearthDc += (snowHearthLp - snowHearthDc) * 0.004f;
                const float sSample = (snowHearthLp - snowHearthDc) * (0.068f * (0.82f + 0.18f * swell));
                if (snowChimeLeft == 0) {
                    if (snowNextChime > 0) --snowNextChime;
                    else {
                        static constexpr float snowNotes[5] = {523.25f, 587.33f, 659.25f, 783.99f, 880.00f};
                        ambientNoise = ambientNoise * 1664525u + 1013904223u;
                        const uint32_t rr = ambientNoise >> 16;
                        snowChimeFreq = snowNotes[rr % 5u] * (nightAmbience ? 0.75f : 1.0f);
                        snowChimeTotal = SampleRate * (780u + (rr % 360u)) / 1000u;
                        snowChimeLeft = snowChimeTotal;
                        snowChimePhase = 0.0f;
                        snowChimePan = (float(int(rr % 11u) - 5) * 0.07f);
                        snowNextChime = SampleRate * (2100u + (rr % 2100u)) / 1000u;
                    }
                }
                if (snowChimeLeft > 0) {
                    const float p = float(snowChimeTotal - snowChimeLeft) / float(snowChimeTotal);
                    snowChimePhase += (6.2831853f * snowChimeFreq) * (1.0f / float(SampleRate));
                    if (snowChimePhase >= 6.2831853f) snowChimePhase -= 6.2831853f;
                    const float atk = p < 0.06f ? (p / 0.06f) : 1.0f;
                    const float rem = 1.0f - p;
                    const float cOut = fastSin(snowChimePhase) * atk * rem * rem * (nightAmbience ? 0.062f : 0.082f) * snowGain * bedDuck;
                    mixL += cOut * (1.0f - snowChimePan);
                    mixR += cOut * (1.0f + snowChimePan);
                    wetSend += cOut * 0.72f;
                    --snowChimeLeft;
                }
                mix += sSample * snowGain * tidalEnv * bedDuck;
            }

            // 2C) v43.3 Sea Breeze / Windy Ripple Ambience: silky low-passed breathing breeze over water!
            if (windGain > 0.002f) {
                ambientNoise = ambientNoise * 1664525u + 1013904223u;
                const float wWhite = float(int32_t(ambientNoise) >> 16) * (1.0f / 32768.0f);
                windLfo += (6.2831853f / (6.8f * float(SampleRate)));
                if (windLfo >= 6.2831853f) windLfo -= 6.2831853f;
                const float gust = 0.45f + 0.55f * (0.5f + 0.5f * fastSin(windLfo));
                const float wCut = 0.042f + 0.056f * gust;
                windLp1 += (wWhite - windLp1) * wCut;
                windLp2 += (windLp1 - windLp2) * wCut;
                windHp += (windLp2 - windHp) * 0.014f;
                const float wOut = (windLp2 - windHp) * (0.21f * gust) * windGain * tidalEnv * bedDuck;
                const float wPan = 0.24f * fastSin(windLfo * 0.5f);
                mixL += wOut * (1.0f - wPan);
                mixR += wOut * (1.0f + wPan);
                wetSend += wOut * 0.26f;
            }

            // 3) Cozy Studio-Ghibli-inspired 5-song underwater lullaby with gentle rubato breathing
            //    and theme-matched timbre (Sakura=Warm Kalimba, Aurora=Crystal MusicBox, Sunlit=Soft Harp)!
            //    Tuned strictly in the sweet warm midrange (220-587 Hz, zero piercing highs on small speakers!).
            if (musicBoxGain > 0.002f) {
                static constexpr float melodies[5][16] = {
                    // 1. Warm Sakura Pond Lullaby (C major pentatonic gentle arch)
                    {261.63f, 329.63f, 392.00f, 440.00f, 392.00f, 329.63f, 293.66f, 261.63f,
                     329.63f, 392.00f, 523.25f, 440.00f, 392.00f, 329.63f, 293.66f, 261.63f},
                    // 2. Moonlit Coral Cradle (soothing warm descent)
                    {392.00f, 440.00f, 523.25f, 440.00f, 392.00f, 329.63f, 293.66f, 220.00f,
                     261.63f, 329.63f, 392.00f, 440.00f, 392.00f, 329.63f, 293.66f, 261.63f},
                    // 3. Drifting Starlight Waltz (floating F/C pentatonic)
                    {293.66f, 329.63f, 392.00f, 523.25f, 440.00f, 392.00f, 329.63f, 261.63f,
                     220.00f, 261.63f, 329.63f, 392.00f, 440.00f, 392.00f, 329.63f, 293.66f},
                    // 4. Sunlit Tide Dream (G major warm rolling arpeggio)
                    {293.66f, 392.00f, 440.00f, 493.88f, 440.00f, 392.00f, 329.63f, 293.66f,
                     246.94f, 293.66f, 392.00f, 493.88f, 440.00f, 392.00f, 329.63f, 293.66f},
                    // 5. Deep Aurora Cradle (dreamy ethereal A-minor/C-major floating motif)
                    {220.00f, 261.63f, 329.63f, 392.00f, 329.63f, 293.66f, 261.63f, 220.00f,
                     261.63f, 329.63f, 440.00f, 392.00f, 329.63f, 293.66f, 246.94f, 220.00f},
                };
                // Natural rubato breathing weights per 16th-note phrase position (subtle musical ebb & flow).
                static constexpr float rubato[16] = {
                    1.06f, 0.94f, 0.98f, 1.38f, 1.02f, 0.95f, 1.00f, 1.52f,
                    1.08f, 0.93f, 0.97f, 1.36f, 1.04f, 0.96f, 1.12f, 1.72f
                };
                if (mbNextNote > 0) {
                    --mbNextNote;
                } else {
                    const uint8_t stepNow = mbStep & 15;
                    const float baseFreq = melodies[mbSong % 5][stepNow] * (nightAmbience ? 0.78f : 1.0f);
                    auto &mv = mbVoices[mbVoiceIdx & 1];
                    mbVoiceIdx ^= 1;
                    mv.freq = baseFreq;
                    mv.phase = 0.0f;
                    mv.subPhase = 0.0f;
                    const uint32_t durMs = audioTheme == TankTheme::Aurora ? (nightAmbience ? 2400 : 2100)
                                         : audioTheme == TankTheme::Sunlit ? (nightAmbience ? 2150 : 1850)
                                         : (nightAmbience ? 2250 : 1900);
                    mv.total = SampleRate * durMs / 1000;
                    mv.left = mv.total;
                    // Gentle phrase accent: bar starts & phrase peaks slightly warmer/fuller.
                    mv.vel = ((stepNow & 3) == 0) ? 1.06f : ((stepNow & 3) == 3) ? 0.92f : 0.98f;
                    mbStep = (mbStep + 1) & 15;
                    if (mbStep == 0) mbSong = (mbSong + 1) % 5;
                    const float basePaceMs = nightAmbience ? 1520.0f : 1240.0f;
                    const float breath = 0.95f + 0.08f * fastSin(ambWave1 + float(stepNow) * 0.4f);
                    const uint32_t paceMs = static_cast<uint32_t>(basePaceMs * rubato[stepNow] * breath);
                    mbNextNote = SampleRate * paceMs / 1000;
                }
                // Barely-audible warm breathing harmonic pillow pad matched to current theme!
                const float padF1 = audioTheme == TankTheme::Aurora ? 110.00f
                                  : audioTheme == TankTheme::Amber ? 174.61f : 130.81f; // A2 Aurora, F3 Amber, C3 else
                const float padF2 = audioTheme == TankTheme::Aurora ? 164.81f
                                  : audioTheme == TankTheme::Amber ? 220.00f : 196.00f; // E3 Aurora, A3 Amber, G3 else
                mbPadPhase1 += (6.2831853f * padF1) * (1.0f / float(SampleRate));
                if (mbPadPhase1 >= 6.2831853f) mbPadPhase1 -= 6.2831853f;
                mbPadPhase2 += (6.2831853f * padF2) * (1.0f / float(SampleRate));
                if (mbPadPhase2 >= 6.2831853f) mbPadPhase2 -= 6.2831853f;
                float mbMix = (fastSin(mbPadPhase1) * 0.58f + fastSin(mbPadPhase2) * 0.42f) * (0.025f * swell);
                for (auto &mv : mbVoices) {
                    if (mv.left == 0) continue;
                    const uint32_t idx = mv.total - mv.left;
                    const float p = float(idx) / float(mv.total);
                    const float dPhase = (6.2831853f * mv.freq) * (1.0f / float(SampleRate));
                    mv.phase += dPhase;
                    if (mv.phase >= 6.2831853f) mv.phase -= 6.2831853f;
                    mv.subPhase += dPhase * 0.5f;
                    if (mv.subPhase >= 6.2831853f) mv.subPhase -= 6.2831853f;
                    const float rem = 1.0f - p;
                    float attack = 1.0f, decay = 1.0f, tone = 0.0f;
                    auto smoothAtk = [](float frac, float span) -> float {
                        if (frac >= span) return 1.0f;
                        const float u = frac / span;
                        return u * u * (3.0f - 2.0f * u);
                    };
                    if (audioTheme == TankTheme::Aurora) {
                        // Velvet Music Box: round crystal fundamental with gentle decaying 2nd overtone
                        float p2 = mv.phase * 2.0f;
                        if (p2 >= 6.2831853f) p2 -= 6.2831853f;
                        attack = smoothAtk(p, 0.028f);
                        decay = rem * rem * (0.40f + 0.60f * rem);
                        tone = 0.86f * fastSin(mv.phase) + 0.14f * fastSin(p2) * rem * rem;
                    } else if (audioTheme == TankTheme::Sunlit) {
                        // Soft Underwater Plucked Harp: warm airy pluck with silky 2nd harmonic & true sub-octave bloom
                        float p2 = mv.phase * 2.0f;
                        if (p2 >= 6.2831853f) p2 -= 6.2831853f;
                        attack = smoothAtk(p, 0.030f);
                        decay = rem * rem * (0.50f + 0.50f * rem);
                        tone = 0.78f * fastSin(mv.phase) + 0.16f * fastSin(p2) * rem * rem + 0.06f * fastSin(mv.subPhase);
                    } else if (audioTheme == TankTheme::Amber) {
                        // Lo-Fi Sunset Café Rhodes/Wood Kalimba: silky warm fundamental + true sub-octave body
                        attack = smoothAtk(p, 0.068f);
                        decay = rem * rem * (0.45f + 0.55f * rem);
                        tone = 0.82f * fastSin(mv.phase) + 0.18f * fastSin(mv.subPhase);
                    } else {
                        // Sakura: Warm Woody Kalimba with velvety true sub-octave body resonance
                        attack = smoothAtk(p, 0.052f);
                        decay = rem * rem * rem;
                        tone = 0.84f * fastSin(mv.phase) + 0.16f * fastSin(mv.subPhase);
                    }
                    mbMix += tone * attack * decay * mv.vel * (nightAmbience ? 0.11f : 0.145f);
                    --mv.left;
                }
                mix += mbMix * musicBoxGain * bedDuck;
                wetSend += mbMix * musicBoxGain * bedDuck * 0.72f;
            }

            // 3.25) 4th Soundscape: Ethereal Underwater Crystal Singing Bowl (slow bloom + 2.756x crystal rim shimmer)!
            if (bowlGain > 0.002f) {
                if (bowlNextStrike > 0) {
                    --bowlNextStrike;
                } else {
                    static constexpr float kBowlNotes[5] = {261.63f, 392.00f, 293.66f, 440.00f, 329.63f};
                    const float pitchScale = audioTheme == TankTheme::Aurora ? 1.122f
                                           : audioTheme == TankTheme::Amber ? 0.891f : 1.0f;
                    auto &bv = bowlVoices[bowlIdx & 1];
                    bowlIdx ^= 1;
                    bv.freq = kBowlNotes[bowlStep % 5] * pitchScale;
                    bv.phase1 = 0.0f;
                    bv.phase2 = 0.0f;
                    bv.phaseRim = 0.0f;
                    bv.total = SampleRate * (nightAmbience ? 5400u : 4600u) / 1000u;
                    bv.left = bv.total;
                    bowlStep = (bowlStep + 1) % 5;
                    const uint32_t gapMs = nightAmbience ? 5600u : 4400u;
                    bowlNextStrike = SampleRate * gapMs / 1000u;
                }
                float bMix = 0.0f;
                for (auto &bv : bowlVoices) {
                    if (bv.left == 0) continue;
                    const float p = float(bv.total - bv.left) / float(bv.total);
                    const float dtS = 1.0f / float(SampleRate);
                    bv.phase1 += 6.2831853f * bv.freq * dtS;
                    if (bv.phase1 >= 6.2831853f) bv.phase1 -= 6.2831853f;
                    bv.phase2 += 6.2831853f * (bv.freq + 1.55f) * dtS; // Gentle meditative binaural shimmer beat!
                    if (bv.phase2 >= 6.2831853f) bv.phase2 -= 6.2831853f;
                    bv.phaseRim += 6.2831853f * (bv.freq * 2.756f) * dtS; // Authentic singing-bowl metallic rim partial!
                    if (bv.phaseRim >= 6.2831853f) bv.phaseRim -= 6.2831853f;
                    float atk = 1.0f;
                    if (p < 0.08f) {
                        const float u = p / 0.08f;
                        atk = u * u * (3.0f - 2.0f * u);
                    }
                    const float rem = 1.0f - p;
                    const float env = atk * rem * rem * (0.45f + 0.55f * rem);
                    const float tone = 0.70f * fastSin(bv.phase1) + 0.25f * fastSin(bv.phase2) +
                                       0.05f * fastSin(bv.phaseRim) * rem * rem;
                    bMix += tone * env * (nightAmbience ? 0.14f : 0.17f);
                    --bv.left;
                }
                mix += bMix * bowlGain * tidalEnv * bedDuck;
                wetSend += bMix * bowlGain * tidalEnv * bedDuck * 0.85f;
            }

            // 3.5) Delicate fizzy seabed Air Stone micro-bubble effervescence!
            if (airStoneGain > 0.002f) {
                ambientNoise = ambientNoise * 1664525u + 1013904223u;
                const float aw = float(int32_t(ambientNoise) >> 16) * (1.0f / 32768.0f);
                airLp += (aw - airLp) * 0.16f;
                airHp += (airLp - airHp) * 0.055f;
                float aSample = (airLp - airHp) * (0.085f * (0.75f + 0.25f * swell));
                if (airPopLeft == 0) {
                    if (airNextPop > 0) --airNextPop;
                    else {
                        ambientNoise = ambientNoise * 1664525u + 1013904223u;
                        const uint32_t rr = ambientNoise >> 16;
                        airPopF0 = 380.0f + float(rr % 260);
                        airPopTotal = SampleRate * (18 + (rr % 16)) / 1000;
                        airPopLeft = airPopTotal;
                        airPopPhase = 0.0f;
                        const uint32_t gap = (airStoneGain > 0.7f) ? (85 + (rr % 130)) : (180 + (rr % 240));
                        airNextPop = SampleRate * gap / 1000;
                    }
                }
                if (airPopLeft > 0) {
                    const float p = float(airPopTotal - airPopLeft) / float(airPopTotal);
                    airPopPhase += (6.2831853f * airPopF0 * (1.0f + 0.45f * p)) * (1.0f / float(SampleRate));
                    if (airPopPhase >= 6.2831853f) airPopPhase -= 6.2831853f;
                    const float env = 4.0f * p * (1.0f - p);
                    aSample += fastSin(airPopPhase) * env * env * 0.055f;
                    --airPopLeft;
                }
                mix += aSample * airStoneGain;
            }

            if (feedEatCooldown > 0) --feedEatCooldown;
            if (anyVoice) {
                for (auto &v : voices) {
                    if (!v.active) continue;
                    if (v.delaySamples > 0) {
                        --v.delaySamples;
                        continue;
                    }
                    const float progress = float(v.sampleIndex) / float(v.totalSamples);
                    const float freq = v.startFreq + (v.endFreq - v.startFreq) * progress;
                    const float dPhase = (6.2831853f * freq) * (1.0f / float(SampleRate));
                    v.phase += dPhase;
                    if (v.phase >= 6.2831853f) v.phase -= 6.2831853f;
                    v.subPhase += dPhase * 0.5f;
                    if (v.subPhase >= 6.2831853f) v.subPhase -= 6.2831853f;

                    float sample = 0.0f;
                    switch (v.wave) {
                        case Wave::Sine:
                            sample = fastSin(v.phase);
                            break;
                        case Wave::Bell: {
                            if (nightAmbience) {
                                // v21.1 Nighttime: Velvet Underwater Celeste / Soft Harp (warm 2nd octave bloom, zero harsh 2.75x clang!)
                                float p2 = v.phase * 2.0f;
                                if (p2 >= 6.2831853f) p2 -= 6.2831853f;
                                sample = 0.88f * fastSin(v.phase) + 0.12f * fastSin(p2) * (1.0f - progress * 0.78f);
                            } else {
                                // v37.0 Daytime: Warm Felt-Mallet Wooden Marimba (sub-octave wood warmth, zero bright clang!)
                                const float mallet = progress < 0.11f ? (1.0f - progress / 0.11f) : 0.0f;
                                float p2 = v.phase * 2.0f;
                                if (p2 >= 6.2831853f) p2 -= 6.2831853f;
                                sample = 0.84f * fastSin(v.phase) + 0.13f * fastSin(v.subPhase) + 0.03f * fastSin(p2) * mallet;
                            }
                            break;
                        }
                        case Wave::SoftTri: {
                            float p3 = v.phase * 3.0f;
                            while (p3 >= 6.2831853f) p3 -= 6.2831853f;
                            sample = 0.86f * fastSin(v.phase) + 0.14f * fastSin(p3) * 0.26f;
                            break;
                        }
                        case Wave::NoiseWater: {
                            noiseState = noiseState * 1664525u + 1013904223u;
                            const float white = (float(int32_t(noiseState) >> 16) * (1.0f / 32768.0f));
                            lowpass += (white - lowpass) * 0.14f;
                            sample = lowpass * 1.4f;
                            break;
                        }
                    }
                    if (v.tremoloHz > 0.0f) {
                        const float cyc = v.tremoloHz * float(v.sampleIndex) * (1.0f / float(SampleRate));
                        const float t = cyc - float(static_cast<int>(cyc));
                        sample *= 0.65f + 0.35f * fastSin(6.2831853f * t);
                    }
                    // v37.0 Click-free S-curve attack (14% normal, 20% late-night, >= 64 samples floor) + smooth decay!
                    const float minAtkFrac = std::min(0.42f, 64.0f / float(v.totalSamples));
                    const float atkSpan = std::max(minAtkFrac, lateNightSoft ? 0.20f : 0.14f);
                    float attack = 1.0f;
                    if (progress < atkSpan) {
                        const float u = progress / atkSpan;
                        attack = u * u * (3.0f - 2.0f * u);
                    }
                    const float rem = 1.0f - progress;
                    const float env = attack * rem * rem;
                    const float voiceSoft = (nightAmbience ? 0.65f : 1.0f) * (lateNightSoft ? 0.74f : 1.0f);
                    const float vOut = sample * env * v.amp * voiceSoft;
                    const float panShift = v.pan * 0.36f;
                    mixL += vOut * (1.0f - panShift);
                    mixR += vOut * (1.0f + panShift);
                    wetSend += vOut * (v.wave == Wave::NoiseWater ? 0.25f : (nightAmbience ? 0.96f : 0.78f));

                    if (++v.sampleIndex >= v.totalSamples) v.active = false;
                }
            }
            // 4) Underwater Glass-Tank Shimmer Reverb (2-tap mutually-prime damped stereo reflections: 53ms + 85ms)!
            const float tapA = float(revBuf[(revIdx - 1171u) & RevMask]) * (1.0f / 32768.0f);
            const float tapB = float(revBuf[(revIdx - 1877u) & RevMask]) * (1.0f / 32768.0f);
            const float revRaw = (tapA + tapB) * 0.5f;
            revLp += (revRaw - revLp) * 0.34f; // Warm underwater high-frequency absorption!
            const float fb = std::max(-0.95f, std::min(0.95f, wetSend + revLp * 0.42f));
            revBuf[revIdx] = static_cast<int16_t>(fb * 32767.0f);
            revIdx = (revIdx + 1u) & RevMask;
            revEnergy = revEnergy * 0.997f + fabsf(revLp) * 0.003f;

            // Velvety warm speaker low-pass shaper (~2.1 kHz roll-off tames tiny-speaker harshness while keeping bubbles crisp!)
            const float rawL = (mix + mixL + tapA * 0.24f + tapB * 0.12f) * masterGain;
            const float rawR = (mix + mixR + tapB * 0.24f + tapA * 0.12f) * masterGain;
            outLpL += (rawL - outLpL) * 0.42f;
            outLpR += (rawR - outLpR) * 0.42f;
            if (targetGain == 0.0f && masterGain < 0.0004f) {
                masterGain = 0.0f;
                if (fabsf(outLpL) < 0.0002f) outLpL = 0.0f;
                if (fabsf(outLpR) < 0.0002f) outLpR = 0.0f;
            }
            const float limL = outLpL / (1.0f + fabsf(outLpL) * 0.35f);
            const float limR = outLpR / (1.0f + fabsf(outLpR) * 0.35f);
            out[i * 2] = static_cast<int16_t>(std::max(-26000.0f, std::min(26000.0f, limL * 32767.0f)));
            out[i * 2 + 1] = static_cast<int16_t>(std::max(-26000.0f, std::min(26000.0f, limR * 32767.0f)));
        }
    }

private:
    enum class Wave : uint8_t { Sine, Bell, SoftTri, NoiseWater };
    struct Voice {
        bool active = false;
        Wave wave = Wave::Sine;
        float startFreq = 440, endFreq = 440, amp = 0.25f, phase = 0, subPhase = 0, tremoloHz = 0, pan = 0.0f;
        uint32_t sampleIndex = 0, totalSamples = 1, delaySamples = 0;
    };
    static constexpr float MaxMasterGain = 0.52f;
    static constexpr float DefaultMasterGain = 0.156f; // ~50% default volume
    Voice voices[MaxVoices]{};
    struct MbVoice { float freq = 329.63f, phase = 0.0f, subPhase = 0.0f, vel = 1.0f; uint32_t total = 1, left = 0; };
    MbVoice mbVoices[2]{};
    float masterGain = DefaultMasterGain;
    float ambientGain = 0.0f;
    float rainTarget = 0.0f;
    float rainGain = 0.0f;
    float snowTarget = 0.0f;
    float snowGain = 0.0f;
    float snowHearthLp = 0.0f, snowHearthDc = 0.0f, snowChimeFreq = 523.25f, snowChimePhase = 0.0f, snowChimePan = 0.0f;
    uint32_t snowChimeTotal = 1, snowChimeLeft = 0, snowNextChime = SampleRate / 2;
    float windTarget = 0.0f;
    float windGain = 0.0f;
    float windLp1 = 0.0f, windLp2 = 0.0f, windHp = 0.0f, windLfo = 0.0f;
    float whaleTarget = 0.0f;
    float whaleDuck = 0.0f;
    float airStoneTarget = 0.0f;
    float airStoneGain = 0.0f;
    float airLp = 0.0f, airHp = 0.0f;
    float airPopF0 = 420.0f, airPopPhase = 0.0f;
    uint32_t airPopTotal = 1, airPopLeft = 0, airNextPop = SampleRate / 6;
    float musicBoxGain = 0.0f;
    struct BowlVoice { float freq = 261.63f, phase1 = 0.0f, phase2 = 0.0f, phaseRim = 0.0f; uint32_t total = 1, left = 0; };
    BowlVoice bowlVoices[2]{};
    float bowlGain = 0.0f;
    float jukeGain = 0.0f;
    uint32_t bowlNextStrike = SampleRate / 8;
    uint8_t bowlStep = 0, bowlIdx = 0;
    uint16_t sfxGainQ10 = 0; // Packed into existing 2-byte struct padding before revBuf (+0 B DRAM!)
    static constexpr uint32_t RevSize = 2048u;
    static constexpr uint32_t RevMask = RevSize - 1u;
    int16_t revBuf[RevSize]{};
    uint32_t revIdx = 0;
    float revLp = 0.0f, revEnergy = 0.0f;
    float tidalPhase = 0.0f;
    float pendingPan = 0.0f;
    float mbPadPhase1 = 0.0f, mbPadPhase2 = 0.0f;
    uint32_t mbNextNote = SampleRate / 5;
    uint8_t mbStep = 0, mbSong = 0, mbVoiceIdx = 0;
    float rainLp = 0.0f, rainLp2 = 0.0f, rainHp = 0.0f;
    float rainDropF0 = 360.0f, rainDropF1 = 440.0f, rainDropPhase = 0.0f;
    uint32_t rainDropTotal = 1, rainDropLeft = 0, rainNextDrop = SampleRate / 3;
    float lowpass = 0.0f;
    float ambLp1 = 0.0f, ambLp2 = 0.0f, ambDc = 0.0f;
    float ambWave1 = 0.0f, ambWave2 = 0.7f;
    float ambBubbleF0 = 220.0f, ambBubbleF1 = 360.0f, ambBubblePhase = 0.0f, ambBubblePan = 0.0f;
    uint32_t ambBubbleTotal = 1, ambBubbleSamplesLeft = 0, ambNextBubble = SampleRate;
    bool ambTwinPending = false;
    uint32_t noiseState = 0x51a7c3d9u;
    uint32_t ambientNoise = 0x9e3779b9u;
    uint8_t volumePercent = 50;
    bool muted = false;
    uint8_t sfxDuckQ8 = 255; // Packed into existing struct padding before feedEatCooldown (+0 B DRAM!)
    uint32_t feedEatCooldown = 0;
    float outLpL = 0.0f, outLpR = 0.0f;
    AmbientMode ambientMode = AmbientMode::Off;
    TankTheme audioTheme = TankTheme::Sunlit;
    bool nightAmbience = false;
    bool lateNightSoft = false;

    float nextOrganicPitch() {
        noiseState = noiseState * 1664525u + 1013904223u;
        const float u = float((noiseState >> 16) & 0xFFFFu) / 65535.0f;
        return 0.93f + u * 0.14f;
    }

    void addVoice(float f0, float f1, float durSec, float amp, Wave wave, float tremHz, float delaySec) {
        Voice *slot = nullptr;
        for (auto &v : voices) {
            if (!v.active) { slot = &v; break; }
        }
        if (!slot) {
            // Recycle the voice closest to completion.
            slot = &voices[0];
            float best = -1.0f;
            for (auto &v : voices) {
                const float prog = v.delaySamples ? 0.0f : float(v.sampleIndex) / float(v.totalSamples);
                if (prog > best) { best = prog; slot = &v; }
            }
        }
        const uint32_t total = std::max<uint32_t>(1, static_cast<uint32_t>(durSec * SampleRate));
        const uint32_t delay = static_cast<uint32_t>(delaySec * SampleRate);
        *slot = {true, wave, f0, f1, amp, 0.0f, 0.0f, tremHz, pendingPan, 0, total, delay};
    }
};

}
