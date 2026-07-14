#include "modes.h"
#include "engine.h"
#include "mesh.h"
#include <math.h>

#ifndef M_PI
#define M_PI 3.14159265358979323846f
#endif

// ---- Forward declarations ----

static void renderIdle(RenderContext& ctx, RGBf* leds);
static void renderSpin(RenderContext& ctx, RGBf* leds);
static void renderStrobe(RenderContext& ctx, RGBf* leds);
static void renderRainbowRipple(RenderContext& ctx, RGBf* leds);
static void renderLightning(RenderContext& ctx, RGBf* leds);

// ================================================================
//  Helpers
// ================================================================

static void hslToRgb(float h, float s, float l, float& r, float& g, float& b) {
    float c = (1.0f - fabsf(2.0f * l - 1.0f)) * s;
    float x = c * (1.0f - fabsf(fmodf(h / 60.0f, 2.0f) - 1.0f));
    float m = l - c / 2.0f;

    r = g = b = 0;
    if      (h < 60)  { r = c; g = x; }
    else if (h < 120) { r = x; g = c; }
    else if (h < 180) { g = c; b = x; }
    else if (h < 240) { g = x; b = c; }
    else if (h < 300) { r = x; b = c; }
    else              { r = c; b = x; }

    r = (r + m) * 255.0f;
    g = (g + m) * 255.0f;
    b = (b + m) * 255.0f;
}

// ================================================================
//  Idle profiles
// ================================================================

static void renderIdle(RenderContext& ctx, RGBf* leds) {
    IdleProfile profile = ctx.system.idleProfile;
    const RGB8& ic = ctx.system.idleColors[(uint8_t)profile];
    const int N = ctx.node.ledCount;
    const uint32_t mnow = meshNow();  // mesh-synced clock so idle animations match across nodes

    // ---- Off ----
    if (profile == IdleProfile::OFF) {
        for (int i = 0; i < N; i++) {
            leds[i] = {0, 0, 0};
        }
        return;
    }

    // ---- Orbit: light point with 30-LED tail, 4s period ----
    if (profile == IdleProfile::ORBIT) {
        const uint32_t period = 2000;
        float position = ((float)(mnow % period) / (float)period) * N;
        const float tailLength = 30.0f;

        for (int i = 0; i < N; i++) {
            float dist = fmodf(position - i + N, (float)N);
            if (dist < tailLength) {
                float t = dist / tailLength;
                float brightness = 0.55f * (1.0f - t * t);
                leds[i].r = ic.r * brightness;
                leds[i].g = ic.g * brightness;
                leds[i].b = ic.b * brightness;
            } else {
                leds[i] = {0, 0, 0};
            }
        }
        return;
    }

    // ---- Travel: rainbow-tailed light orbiting idle nodes in sequence ----
    if (profile == IdleProfile::TRAVEL) {
        uint8_t nodeCount = ctx.idleNodeCount;

        if (nodeCount == 0) {
            for (int i = 0; i < N; i++) leds[i] = {0, 0, 0};
            return;
        }

        // Find this node's index in the idle list
        int8_t myIdx = -1;
        for (uint8_t j = 0; j < nodeCount; j++) {
            if (ctx.idleNodeIds[j] == ctx.node.id) { myIdx = j; break; }
        }
        if (myIdx < 0) {
            for (int i = 0; i < N; i++) leds[i] = {0, 0, 0};
            return;
        }

        const float TAIL_LENGTH = 30.0f;
        const uint32_t HUE_CYCLE_MS = 5000;

        // Single idle node — just orbit locally
        if (nodeCount == 1) {
            const uint32_t period = 2000;
            float position = ((float)(mnow % period) / (float)period) * N;
            float baseHue = (float)(mnow % HUE_CYCLE_MS) / (float)HUE_CYCLE_MS * 360.0f;
            for (int i = 0; i < N; i++) {
                float dist = fmodf(position - i + N, (float)N);
                if (dist < TAIL_LENGTH) {
                    float t = dist / TAIL_LENGTH;
                    float hue = fmodf(baseHue + t * 120.0f, 360.0f);
                    float bright = 0.55f * (1.0f - t * t);
                    float r, g, b;
                    hslToRgb(hue, 1.0f, 0.5f, r, g, b);
                    leds[i].r = r * bright;
                    leds[i].g = g * bright;
                    leds[i].b = b * bright;
                } else {
                    leds[i] = {0, 0, 0};
                }
            }
            return;
        }

        const uint32_t ORBIT_MS = 2000;
        const uint32_t TRANSITION_MS = 500;
        const uint32_t SLOT_MS = ORBIT_MS + TRANSITION_MS;
        const uint32_t CYCLE_MS = SLOT_MS * nodeCount;

        uint32_t cyclePos = mnow % CYCLE_MS;
        uint8_t currentSlotIdx = cyclePos / SLOT_MS;
        uint32_t slotPos = cyclePos - currentSlotIdx * SLOT_MS;
        uint8_t nextSlotIdx = (currentSlotIdx + 1) % nodeCount;

        float envelope = 0.0f;
        if ((uint8_t)myIdx == currentSlotIdx) {
            envelope = slotPos < ORBIT_MS ? 1.0f : 1.0f - (float)(slotPos - ORBIT_MS) / (float)TRANSITION_MS;
        } else if ((uint8_t)myIdx == nextSlotIdx && slotPos >= ORBIT_MS) {
            envelope = (float)(slotPos - ORBIT_MS) / (float)TRANSITION_MS;
        }

        if (envelope <= 0.0f) {
            for (int i = 0; i < N; i++) leds[i] = {0, 0, 0};
            return;
        }

        float position = 0.0f;
        if ((uint8_t)myIdx == currentSlotIdx) {
            float orbitT = fminf((float)slotPos, (float)(ORBIT_MS + TRANSITION_MS)) / (float)ORBIT_MS;
            position = fmodf(orbitT * N, (float)N);
        } else {
            float tp = (float)(slotPos - ORBIT_MS) / (float)TRANSITION_MS;
            float raw = (tp - 1.0f) * (float)TRANSITION_MS / (float)ORBIT_MS * N;
            position = fmodf(fmodf(raw, (float)N) + N, (float)N);
        }

        float baseHue = (float)(mnow % HUE_CYCLE_MS) / (float)HUE_CYCLE_MS * 360.0f;

        for (int i = 0; i < N; i++) {
            float dist = fmodf(position - i + N, (float)N);
            if (dist < TAIL_LENGTH) {
                float t = dist / TAIL_LENGTH;
                float hue = fmodf(baseHue + t * 120.0f, 360.0f);
                float bright = 0.55f * (1.0f - t * t) * envelope;
                float r, g, b;
                hslToRgb(hue, 1.0f, 0.5f, r, g, b);
                leds[i].r = r * bright;
                leds[i].g = g * bright;
                leds[i].b = b * bright;
            } else {
                leds[i] = {0, 0, 0};
            }
        }
        return;
    }

    // ---- Breathe / Glow: uniform fill at varying intensity ----
    float intensity = 1.0f;
    if (profile == IdleProfile::BREATHE) {
        // 4-second cycle (15 breaths/min), range 2%-50% (nearly off at the trough)
        intensity = 0.02f + 0.48f * (0.5f + 0.5f * sinf((float)mnow * M_PI / 2000.0f));
    } else if (profile == IdleProfile::GLOW) {
        intensity = 0.35f;
    }

    for (int i = 0; i < N; i++) {
        leds[i].r = ic.r * intensity;
        leds[i].g = ic.g * intensity;
        leds[i].b = ic.b * intensity;
    }
}

// ================================================================
//  Active modes — each matches the TypeScript simulation exactly
// ================================================================

// ---- Spin: comet orbiting the ring, speed scales with momentum ----
static float spinPositions[3] = {0, 0, 0};
static uint32_t spinLastTime[3] = {0, 0, 0};

static void renderSpin(RenderContext& ctx, RGBf* leds) {
    const RGB8& pc = ctx.node.config.primaryColor;
    const RGB8& sc = ctx.node.config.secondaryColor;
    float momentum = ctx.node.momentum;
    const int N = ctx.node.ledCount;
    uint8_t id = ctx.node.id;
    bool cycle = ctx.system.spinCycleColors;
    float baseHue = fmodf((float)meshNow() / 5000.0f * 360.0f, 360.0f); // synced rainbow

    if (spinLastTime[id] == 0) spinLastTime[id] = ctx.now;
    uint32_t dt = ctx.now - spinLastTime[id];
    spinLastTime[id] = ctx.now;

    float baseSpeed = 0.05f;
    float speedMultiplier = 1.0f + momentum * (ctx.system.spinSpeedMax - 1.0f);
    spinPositions[id] = fmodf(spinPositions[id] + baseSpeed * speedMultiplier / 1000.0f * N * dt, (float)N);

    float position = spinPositions[id];
    float tailLength = 10.0f + momentum * 20.0f;

    for (int i = 0; i < N; i++) {
        float dist = fmodf(position - i + N, (float)N);

        if (dist < tailLength) {
            float t = dist / tailLength;
            float brightness = 1.0f - t * t;
            if (cycle) {
                float cr, cg, cb;
                hslToRgb(fmodf(baseHue + t * 60.0f, 360.0f), 1.0f, 0.5f, cr, cg, cb);
                leds[i].r = cr * brightness;
                leds[i].g = cg * brightness;
                leds[i].b = cb * brightness;
            } else {
                leds[i].r = (pc.r + (float)(sc.r - pc.r) * t) * brightness;
                leds[i].g = (pc.g + (float)(sc.g - pc.g) * t) * brightness;
                leds[i].b = (pc.b + (float)(sc.b - pc.b) * t) * brightness;
            }
        } else {
            leds[i] = {0, 0, 0};
        }
    }

    // Flash on impact — a dim wash over the whole ring, kept well below the
    // orbiting comet so the spin stays the dominant element. Fades over 200ms.
    const uint32_t flashMs = 200;
    const float IMPACT_FLASH_GAIN = 0.25f;
    uint32_t timeSinceImpact = ctx.now - ctx.node.lastImpactTime;
    if (ctx.node.lastImpactTime > 0 && timeSinceImpact < flashMs) {
        float flash = (1.0f - (float)timeSinceImpact / flashMs) * ctx.node.lastImpactIntensity * IMPACT_FLASH_GAIN;
        float fr = pc.r, fg = pc.g, fb = pc.b;
        if (cycle) hslToRgb(baseHue, 1.0f, 0.5f, fr, fg, fb);
        for (int i = 0; i < N; i++) {
            leds[i].r = fminf(255.0f, leds[i].r + fr * flash);
            leds[i].g = fminf(255.0f, leds[i].g + fg * flash);
            leds[i].b = fminf(255.0f, leds[i].b + fb * flash);
        }
    }
}

// ---- Strobe Burst: rapid on/off, rate and color alternation scale with momentum ----
static void renderStrobe(RenderContext& ctx, RGBf* leds) {
    const RGB8& pc = ctx.node.config.primaryColor;
    const RGB8& sc = ctx.node.config.secondaryColor;
    float momentum = ctx.node.momentum;
    const int N = ctx.node.ledCount;

    const float burstDuration = 250.0f;
    uint32_t timeSinceImpact = ctx.now - ctx.node.lastImpactTime;
    if ((float)timeSinceImpact > burstDuration) {
        for (int i = 0; i < N; i++) leds[i] = {0, 0, 0};
        return;
    }

    // Faster strobe rate with momentum: 80ms period → 40ms at full momentum
    float strobePeriod = 80.0f - momentum * 40.0f;
    bool phase = ((uint32_t)((float)timeSinceImpact / strobePeriod) % 2) == 0;
    float fade = 1.0f - (float)timeSinceImpact / burstDuration;

    // At low momentum: primary/off. At high momentum: primary/secondary
    float secondaryMix = momentum;

    for (int i = 0; i < N; i++) {
        if (phase) {
            leds[i].r = pc.r * fade;
            leds[i].g = pc.g * fade;
            leds[i].b = pc.b * fade;
        } else {
            leds[i].r = sc.r * secondaryMix * fade;
            leds[i].g = sc.g * secondaryMix * fade;
            leds[i].b = sc.b * secondaryMix * fade;
        }
    }
}

// ---- Rainbow Ripple: color wave radiating from impact point ----
static void renderRainbowRipple(RenderContext& ctx, RGBf* leds) {
    float momentum = ctx.node.momentum;
    const int N = ctx.node.ledCount;
    uint32_t timeSinceImpact = ctx.now - ctx.node.lastImpactTime;

    float speed = 0.2f + momentum * 0.5f;
    float width = 30.0f + momentum * 60.0f;
    float ripplePos = (float)timeSinceImpact * speed;

    for (int i = 0; i < N; i++) {
        float distFromOrigin = fminf((float)i, (float)(N - i));
        float distFromRipple = fabsf(distFromOrigin - fmodf(ripplePos, (float)(N / 2)));

        if (distFromRipple < width) {
            float t = distFromRipple / width;
            float hue = fmodf((float)i / N * 360.0f + (float)ctx.now * 0.1f, 360.0f);
            float brightness = (1.0f - t) * fmaxf(0.2f, 1.0f - (float)timeSinceImpact / ((float)ctx.node.config.decayMs * 2.0f));
            float r, g, b;
            hslToRgb(hue, 1.0f, 0.5f, r, g, b);
            leds[i].r = r * brightness;
            leds[i].g = g * brightness;
            leds[i].b = b * brightness;
        } else {
            leds[i] = {0, 0, 0};
        }
    }
}

// ---- Lightning: chaotic flickering bolts around the ring ----

static uint32_t lightningHash(uint32_t n) {
    n = ((n >> 16) ^ n) * 0x45d9f3bu;
    n = ((n >> 16) ^ n) * 0x45d9f3bu;
    return (n >> 16) ^ n;
}

static void renderLightning(RenderContext& ctx, RGBf* leds) {
    const RGB8& pc = ctx.node.config.primaryColor;
    float momentum = ctx.node.momentum;
    const int N = ctx.node.ledCount;

    for (int i = 0; i < N; i++) leds[i] = {0, 0, 0};

    if (ctx.node.lastImpactTime == 0) return;

    uint32_t timeSinceImpact = ctx.now - ctx.node.lastImpactTime;

    // Initial strike — bright white flash, 80ms
    if (timeSinceImpact < 80) {
        float flash = (1.0f - (float)timeSinceImpact / 80.0f) * ctx.node.lastImpactIntensity;
        for (int i = 0; i < N; i++) {
            leds[i].r = 255.0f * flash;
            leds[i].g = 255.0f * flash;
            leds[i].b = 255.0f * flash;
        }
        return;
    }

    // Aftershock crackling
    float fadeProgress = fminf(1.0f, (float)timeSinceImpact / (float)ctx.node.config.decayMs);
    float baseIntensity = (1.0f - fadeProgress) * ctx.node.lastImpactIntensity;
    if (baseIntensity <= 0.0f) return;

    int boltCount = 3 + (int)(momentum * 8.0f);
    uint32_t flickerInterval = (uint32_t)fmaxf(20.0f, 60.0f - momentum * 40.0f);
    uint32_t slot = ctx.now / flickerInterval;

    for (int bi = 0; bi < boltCount; bi++) {
        uint32_t h = lightningHash(slot * 131 + bi * 997);

        if (h % 5 < 2) continue;

        int pos = h % N;
        int boltLen = 2 + (int)(lightningHash(h + 7) % 5);
        float brightness = baseIntensity * (0.4f + (float)(lightningHash(h + 13) % 600) / 1000.0f);

        for (int j = 0; j < boltLen; j++) {
            int idx = (pos + j) % N;
            float edge = (j == 0 || j == boltLen - 1) ? 0.3f : 1.0f;
            float b = brightness * edge;
            leds[idx].r = fminf(255.0f, leds[idx].r + pc.r * b);
            leds[idx].g = fminf(255.0f, leds[idx].g + pc.g * b);
            leds[idx].b = fminf(255.0f, leds[idx].b + pc.b * b);
        }
    }
}

// ================================================================
//  Mode orchestrator
// ================================================================

typedef void (*ModeRenderer)(RenderContext&, RGBf*);

static ModeRenderer getActiveRenderer(ActiveMode mode) {
    switch (mode) {
        case ActiveMode::SPIN:           return renderSpin;
        case ActiveMode::STROBE:         return renderStrobe;
        case ActiveMode::RAINBOW_RIPPLE: return renderRainbowRipple;
        case ActiveMode::LIGHTNING:      return renderLightning;
    }
    return renderSpin;
}

void renderNode(RenderContext& ctx) {
    NodeRuntime& node = ctx.node;
    const int N = node.ledCount;

    if (node.state == NodeState::IDLE) {
        renderIdle(ctx, node.leds);
    } else {
        // Render active mode and idle to separate buffers, then blend
        static RGBf activeLeds[MAX_LEDS_PER_NODE];
        static RGBf idleLeds[MAX_LEDS_PER_NODE];

        ActiveMode activeMode = ctx.system.cycleModesEnabled ? ctx.system.cycleMode : node.config.activeMode;
        getActiveRenderer(activeMode)(ctx, activeLeds);
        renderIdle(ctx, idleLeds);

        float decay = getDecayFactor(node, ctx.now);
        for (int i = 0; i < N; i++) {
            node.leds[i].r = idleLeds[i].r + (activeLeds[i].r - idleLeds[i].r) * decay;
            node.leds[i].g = idleLeds[i].g + (activeLeds[i].g - idleLeds[i].g) * decay;
            node.leds[i].b = idleLeds[i].b + (activeLeds[i].b - idleLeds[i].b) * decay;
        }
    }

    // Apply brightness cap + cross-node boost
    float brightnessBoost = ctx.system.crossNodeEnabled
        ? 1.0f + ctx.activeCount * 0.15f
        : 1.0f;
    float brightness = ctx.system.maxBrightness * brightnessBoost;

    for (int i = 0; i < N; i++) {
        node.leds[i].r = fminf(255.0f, node.leds[i].r * brightness);
        node.leds[i].g = fminf(255.0f, node.leds[i].g * brightness);
        node.leds[i].b = fminf(255.0f, node.leds[i].b * brightness);
    }
}
