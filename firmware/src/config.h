#pragma once
#include <cstdint>
#include <cstring>

// ---- Pin Definitions ----
// Match the assembly guide wiring table
#define PIN_LED_DATA    48      // GPIO 48 → level shifter LV1
#define PIN_I2C_SDA     8       // GPIO 8  → GY-521 SDA
#define PIN_I2C_SCL     9       // GPIO 9  → GY-521 SCL

// ---- LED Strip ----
#define DEFAULT_TRAMPOLINE_DIAMETER  38    // inches — reference: 38" = ~3m circumference = 150 LEDs
#define MAX_LEDS_PER_NODE   300           // Max for array allocation (~6m strip)
#define LEDS_PER_NODE       150           // Default: 50 LEDs/m × 3m strip (kept for backward compat)
#define SOFT_START_MS       1200          // ramp LED brightness 0→full at boot to limit inrush

// Compute LED count from trampoline diameter (inches)
// 50 LEDs/m, rounded down to nearest WS2812B cut point (every 3 LEDs)
inline uint16_t ledsForDiameter(float inches) {
    float circumference = 3.14159265f * inches * 0.0254f; // meters
    uint16_t raw = (uint16_t)(circumference * 50.0f);
    return (raw / 3) * 3; // round to cut point
}

// ---- MPU6050 ----
#define MPU6050_ADDR            0x68
#define CALIBRATION_SAMPLES     100     // ~1 second at 10ms intervals
#define IDLE_RECALIBRATION_MS   30000   // re-trim baseline after 30s of quiet
#define MIN_BASELINE_SAMPLES    100     // need this many quiet samples to re-trim
// Landing intensity is measured as a fractional spike above the rest baseline
// (verticalG/restG - 1), so it's independent of the sensor's absolute scale.
// A spike of MAX_EXCESS_RATIO above rest = full intensity (1.0). Tuned from
// field data: a vigorous jump peaks at ~0.78 above rest, so 0.85 lets hard
// jumps reach near-full while leaving a little headroom.
#define MAX_EXCESS_RATIO       0.85f

// ---- Momentum ----
#define MOMENTUM_DECAY_RATE     0.0001f // Per millisecond
#define MOMENTUM_GAIN           0.15f
#define MOMENTUM_MAX            1.0f
// Cross-node ripple: a jump echoes to other nodes at this fraction of intensity.
#define CROSS_NODE_RIPPLE_GAIN  0.35f

// ---- WiFi AP ----
// SSID + password live in secrets.h (gitignored). First build on a fresh
// clone: cp src/secrets.h.example src/secrets.h and edit.
#if __has_include("secrets.h")
#include "secrets.h"
#else
#error "Missing firmware/src/secrets.h — copy secrets.h.example to secrets.h and set your WiFi credentials."
#endif
#define WIFI_CHANNEL        1
#define HEARTBEAT_INTERVAL  5000    // ms between heartbeat broadcasts

// ---- NVS ----
#define NVS_NAMESPACE       "sonic"
#define NVS_SAVE_DELAY_MS   2000    // Debounce: save 2s after last config change

// ---- Render ----
#define TARGET_FPS      60
#define FRAME_MS        (1000 / TARGET_FPS)

// ---- Types ----

struct RGB8 {
    uint8_t r, g, b;
};

struct RGBf {
    float r, g, b;
};

enum class NodeState : uint8_t {
    IDLE,
    ACTIVE,
    DECAYING
};

enum class IdleProfile : uint8_t {
    OFF,
    BREATHE,
    GLOW,
    ORBIT,
    TRAVEL
};

static const uint8_t NUM_IDLE_PROFILES = 5;  // count of IdleProfile values

enum class ActiveMode : uint8_t {
    SPIN,
    STROBE,
    RAINBOW_RIPPLE,
    LIGHTNING
};

struct NodeConfig {
    float sensitivityThreshold;
    uint32_t debounceMs;
    ActiveMode activeMode;
    RGB8 primaryColor;
    RGB8 secondaryColor;
    uint32_t decayMs;
    float trampolineDiameter;  // inches — LED count derived from circumference
};

struct SystemConfig {
    float maxBrightness;
    uint32_t idleTimeoutMs;
    bool crossNodeEnabled;
    IdleProfile idleProfile;                  // active profile
    RGB8 idleColors[NUM_IDLE_PROFILES];       // per-profile color (indexed by IdleProfile)
    float momentumGain;
    float spinSpeedMax;
    bool spinCycleColors;      // spin: rainbow comet instead of fixed primary/secondary
    bool cycleModesEnabled;    // auto-rotate the active mode every 3 rests (hub-driven)
    ActiveMode cycleMode;      // mode the auto-cycle currently has selected
    // Password handled separately (web auth layer)
};

struct NodeRuntime {
    uint8_t id;
    NodeConfig config;
    SystemConfig* system;
    NodeState state;
    float momentum;
    uint32_t lastImpactTime;
    float lastImpactIntensity;
    uint16_t ledCount;               // Computed from trampolineDiameter at boot
    RGBf leds[MAX_LEDS_PER_NODE];    // Sized for max, only ledCount entries used
};

// ---- Defaults (match simulation) ----

inline NodeConfig defaultNodeConfig() {
    return {
        .sensitivityThreshold = 0.10f,  // tuned on a real trampoline (0.30 missed light/medium jumps)
        .debounceMs = 350,  // collapse the trampoline mat's ring-out into one trigger per jump
        .activeMode = ActiveMode::SPIN,
        .primaryColor = {0, 150, 255},
        .secondaryColor = {255, 0, 100},
        .decayMs = 2000,
        .trampolineDiameter = (float)DEFAULT_TRAMPOLINE_DIAMETER,
    };
}

inline SystemConfig defaultSystemConfig() {
    return {
        .maxBrightness = 0.25f,
        .idleTimeoutMs = 4000,   // active mode lingers this long after the last
                                 // jump, then crossfades to idle. Keep it short:
                                 // some modes (Strobe) render nothing once their
                                 // burst ends, so a long value leaves the
                                 // trampoline dark — a trip hazard after dark.
        .crossNodeEnabled = true,
        .idleProfile = IdleProfile::BREATHE,
        .idleColors = {
            {0, 0, 0},        // OFF
            {20, 100, 200},   // BREATHE
            {200, 120, 20},   // GLOW
            {120, 0, 200},    // ORBIT
            {0, 180, 160},    // TRAVEL
        },
        .momentumGain = MOMENTUM_GAIN,
        .spinSpeedMax = 30.0f,
        .spinCycleColors = false,
        .cycleModesEnabled = false,
        .cycleMode = ActiveMode::SPIN,
    };
}
