#include <Arduino.h>
#include <FastLED.h>
#include "config.h"
#include "sensor.h"
#include "engine.h"
#include "modes.h"
#include "web_server.h"
#include "nvs_store.h"
#include "mesh.h"

// ---- Hardware ----
CRGB fastleds[MAX_LEDS_PER_NODE];
Sensor sensor;

// ---- State ----
SystemConfig systemConfig;
NodeRuntime node;
uint32_t lastFrameTime = 0;
uint32_t lastHeartbeat = 0;

// ---- Demo Mode ----
bool demoMode = false;

// Set true once this node becomes the hub and brings up the AP + web server.
static bool webStarted = false;

// ---- Boot progress bar ----
// A green fill that chases staged boot milestones (calibrated → mesh role
// resolved → ready), with a brighter leading "head", then a brighter ready-flash.
// It owns the strip until the node is usable, so you can see when it's ready.
static bool     bootComplete   = false;
static float    bootFill       = 0.0f;   // animated fill, 0..1
static uint32_t bootFlashStart = 0;
static uint32_t renderStart    = 0;      // soft-start origin (set on first loop)
#define BOOT_FLASH_MS 280
static void drawBootBar(float fill);     // defined below; used in setup() too

#define DEMO_IMPACT_INTERVAL_MS  2500
#define DEMO_MODE_DURATION_MS    10000
#define DEMO_IDLE_DURATION_MS    8000

static const ActiveMode demoModeOrder[] = {
    ActiveMode::SPIN,
    ActiveMode::STROBE,
    ActiveMode::RAINBOW_RIPPLE,
    ActiveMode::LIGHTNING,
};
static const uint8_t DEMO_MODE_COUNT = sizeof(demoModeOrder) / sizeof(demoModeOrder[0]);

static const char* modeNames[] = {
    "Spin", "Strobe", "Rainbow Ripple", "Lightning"
};

uint32_t demoStartTime = 0;
uint32_t demoLastImpact = 0;
uint8_t demoImpactCount = 0;

void demoUpdate(uint32_t now) {
    uint32_t elapsed = now - demoStartTime;
    uint32_t totalCycleDuration = (DEMO_MODE_COUNT * DEMO_MODE_DURATION_MS) + DEMO_IDLE_DURATION_MS;
    uint32_t cyclePos = elapsed % totalCycleDuration;

    if (cyclePos >= DEMO_MODE_COUNT * DEMO_MODE_DURATION_MS) {
        return;
    }

    uint8_t modeIndex = cyclePos / DEMO_MODE_DURATION_MS;
    ActiveMode targetMode = demoModeOrder[modeIndex];

    if (node.config.activeMode != targetMode) {
        node.config.activeMode = targetMode;
        demoImpactCount = 0;
        Serial.printf("DEMO: switching to %s\n", modeNames[modeIndex]);
    }

    if (now - demoLastImpact >= DEMO_IMPACT_INTERVAL_MS) {
        demoImpactCount++;
        float intensity = (demoImpactCount % 2 == 0) ? 0.9f : 0.5f + (demoImpactCount * 0.05f);
        intensity = fminf(intensity, 1.0f);

        applyImpact(node, intensity, now);
        if (systemConfig.crossNodeEnabled) meshBroadcastRipple(intensity);
        if (webStarted) webSendSensor(intensity, node.momentum);
        demoLastImpact = now;
        Serial.printf("DEMO: LAND  intensity=%.2f  momentum=%.2f  mode=%s\n",
            intensity, node.momentum, modeNames[modeIndex]);
    }
}

void setup() {
    Serial.begin(115200);
    delay(500);
    Serial.println("\n=== Sonic Springs ===");
    Serial.println("Initializing...");

    // ---- Init config with defaults, then load saved config from NVS ----
    node.config = defaultNodeConfig();
    systemConfig = defaultSystemConfig();
    nvsLoad(node.config, systemConfig);

    node.ledCount = ledsForDiameter(node.config.trampolineDiameter);
    Serial.printf("Trampoline: %.0f\" → %d LEDs\n", node.config.trampolineDiameter, node.ledCount);

    // ---- LED strip ----
    FastLED.addLeds<WS2812B, PIN_LED_DATA, GRB>(fastleds, node.ledCount);
    FastLED.setBrightness(255);
    FastLED.clear();
    FastLED.show();
    Serial.printf("LEDs: %d on GPIO %d\n", node.ledCount, PIN_LED_DATA);

    // ---- MPU6050 ----
    if (!sensor.begin(PIN_I2C_SDA, PIN_I2C_SCL)) {
        Serial.println("MPU6050 not found — entering DEMO MODE");
        demoMode = true;
    } else {
        Serial.println("MPU6050 connected.");
        Serial.println("Calibrating — keep trampoline still...");
        bootFill = 0.15f;
        drawBootBar(bootFill);   // green bar stays visible through the ~1s calibration
        sensor.calibrate();
        // Don't clear — the boot bar in loop() continues from here.
        Serial.println("Calibration complete.");
    }

    // ---- Mesh: init ESP-NOW. Election runs continuously in loop(); the AP +
    //      web server start there once this node becomes the master/hub. ----
    meshSetup();

    // ---- Init node runtime ----
    node.id = meshNodeId();
    node.system = &systemConfig;
    node.state = NodeState::IDLE;
    node.momentum = 0;
    node.lastImpactTime = 0;
    node.lastImpactIntensity = 0;
    memset(node.leds, 0, sizeof(node.leds));

    lastFrameTime = millis();
    lastHeartbeat = millis();

    if (demoMode) {
        demoStartTime = millis();
        demoLastImpact = 0;
        Serial.println("DEMO: cycling all modes");
    } else {
        Serial.println("Ready — jump to begin!");
    }

    Serial.printf("Config: sensitivity=%.2f debounce=%dms decay=%dms mode=%d\n",
        node.config.sensitivityThreshold,
        node.config.debounceMs,
        node.config.decayMs,
        (int)node.config.activeMode);
    Serial.printf("System: brightness=%.0f%% idle_timeout=%ds idle_profile=%d\n",
        systemConfig.maxBrightness * 100,
        systemConfig.idleTimeoutMs / 1000,
        (int)systemConfig.idleProfile);
}

// Draw the boot bar: a continuous green fill with a brighter leading head.
static void drawBootBar(float fill) {
    int lit = (int)(fill * node.ledCount + 0.5f);
    if (lit > node.ledCount) lit = node.ledCount;
    for (int i = 0; i < node.ledCount; i++) {
        if (i == lit - 1)      fastleds[i] = CRGB(60, 255, 110);  // bright green head
        else if (i < lit)      fastleds[i] = CRGB(0, 110, 30);    // green body
        else                   fastleds[i] = CRGB::Black;
    }
    FastLED.show();
}

// Advance the boot bar toward the current milestone; flash green when ready.
// Sets bootComplete once the flash finishes, handing the strip back to normal.
static void updateBootProgress(uint32_t now) {
    float target;
    if (!meshRoleResolved())             target = 0.55f;  // calibrated; mesh searching
    else if (meshIsHub() && !webStarted) target = 0.80f;  // became master; AP coming up
    else                                 target = 1.00f;  // ready: member joined / hub web up

    bootFill += (target - bootFill) * 0.18f;  // ease toward target

    if (target >= 1.0f && bootFill > 0.985f) {
        if (bootFlashStart == 0) bootFlashStart = now;
        if (now - bootFlashStart < BOOT_FLASH_MS) {
            for (int i = 0; i < node.ledCount; i++) fastleds[i] = CRGB(0, 200, 60);
            FastLED.show();
        } else {
            bootComplete = true;  // normal rendering resumes next loop
        }
    } else {
        drawBootBar(bootFill);
    }
}

void loop() {
    uint32_t now = millis();
    uint32_t dt = now - lastFrameTime;

    // Frame rate limiting — target 60fps
    if (dt < FRAME_MS) return;
    lastFrameTime = now;

    // ---- Mesh: election + presence; bring up the AP/web server on becoming hub ----
    meshLoop(now);
    node.id = meshNodeId();
    if (meshIsHub() && !webStarted) {
        webSetup(node, systemConfig);
        webStarted = true;
    }

    // Soft-start origin — set on the very first loop so the brightness ramp runs
    // concurrently with the boot bar and is finished by the time it hands off.
    if (renderStart == 0) renderStart = now;

    // ---- Boot progress bar: owns the strip until the node is ready ----
    if (!bootComplete) {
        updateBootProgress(now);
        return;
    }

    // ---- Web server housekeeping (hub only) ----
    if (webStarted) {
        webLoop();
        if (webConsumeConfigDirty()) {
            node.ledCount = ledsForDiameter(node.config.trampolineDiameter);
            nvsMarkDirty();
        }
    }

    // ---- Mesh config sync: share ours, apply anything the hub pushed to us ----
    meshShareConfig(node.config, now);
    NodeConfig pushedCfg;
    if (meshTakeConfig(pushedCfg)) {
        node.config = pushedCfg;
        node.ledCount = ledsForDiameter(node.config.trampolineDiameter);
        nvsMarkDirty();
    }
    SystemConfig pushedSys;
    if (meshTakeSystem(pushedSys)) {
        systemConfig = pushedSys;
        nvsMarkDirty();
    }
    float pushedImpact;
    if (meshTakeImpact(pushedImpact)) {
        applyImpact(node, pushedImpact, now);
        if (systemConfig.crossNodeEnabled) meshBroadcastRipple(pushedImpact);
    }
    float ripple;
    if (meshTakeRipple(ripple)) {
        applyImpact(node, ripple * CROSS_NODE_RIPPLE_GAIN, now);  // echo, no re-broadcast
    }

    // ---- NVS debounced save ----
    nvsLoop(node.config, systemConfig);

    // ---- Sensor / Demo ----
    if (demoMode) {
        demoUpdate(now);
    } else {
        float intensity = sensor.detectLanding(node.config.sensitivityThreshold, now);
        if (intensity >= 0) {
            applyImpact(node, intensity, now);
            if (systemConfig.crossNodeEnabled) meshBroadcastRipple(intensity);
            if (webStarted) webSendSensor(intensity, node.momentum);
            Serial.printf("LAND  intensity=%.2f  momentum=%.2f\n", intensity, node.momentum);
        }
        // Re-trim the baseline from the trailing 30s of quiet (drift correction).
        sensor.maybeRecalibrate(now, IDLE_RECALIBRATION_MS);
    }

    // ---- Update state machine ----
    updateNodeState(node, now, dt);

    // ---- Auto-cycle modes (hub only): advance the active mode every 3 rests
    //      (active→idle transitions) and push the new mode to all nodes. ----
    static NodeState prevNodeState = NodeState::IDLE;
    static uint8_t cycleRestCount = 0;
    if (meshIsHub() && systemConfig.cycleModesEnabled &&
        prevNodeState != NodeState::IDLE && node.state == NodeState::IDLE) {
        if (++cycleRestCount % 3 == 0) {
            uint8_t idx = 0;
            for (uint8_t i = 0; i < DEMO_MODE_COUNT; i++)
                if (demoModeOrder[i] == systemConfig.cycleMode) { idx = i; break; }
            systemConfig.cycleMode = demoModeOrder[(idx + 1) % DEMO_MODE_COUNT];
            nvsMarkDirty();
            meshSendSystem(systemConfig);
        }
    }
    prevNodeState = node.state;

    // ---- Share state + gather the mesh-wide view for cross-node coordination ----
    meshSetLocalState(node.state, node.momentum, node.lastImpactIntensity, node.lastImpactTime);
    uint8_t idleList[8];
    uint8_t idleCount = meshIdleNodeIds(now, idleList, sizeof(idleList));
    uint8_t activeCount = meshActiveCount(now);

    RenderContext ctx = {
        .node = node,
        .system = systemConfig,
        .now = now,
        .activeCount = activeCount,
        .idleNodeIds = idleList,
        .idleNodeCount = idleCount,
    };
    renderNode(ctx);

    // ---- Push to LED strip ----
    for (int i = 0; i < node.ledCount; i++) {
        fastleds[i].r = (uint8_t)fminf(255.0f, fmaxf(0.0f, node.leds[i].r));
        fastleds[i].g = (uint8_t)fminf(255.0f, fmaxf(0.0f, node.leds[i].g));
        fastleds[i].b = (uint8_t)fminf(255.0f, fmaxf(0.0f, node.leds[i].b));
    }

    // Soft-start: ramp master brightness 0→255 over the first SOFT_START_MS so
    // the strip's current eases up instead of slamming the battery with inrush.
    // renderStart is set on the first loop (above), so this ramp overlaps the
    // boot bar and is already complete when normal rendering takes over.
    uint32_t softElapsed = now - renderStart;
    FastLED.setBrightness(softElapsed >= SOFT_START_MS ? 255
                                                       : (uint8_t)(255UL * softElapsed / SOFT_START_MS));
    FastLED.show();

    // ---- Live tick to the UI (hub only) — drives all node rings ----
    static uint32_t lastLiveBcast = 0;
    if (webStarted && now - lastLiveBcast >= 100) {
        lastLiveBcast = now;
        webBroadcastLive();
    }

    // ---- Full state (configs + system) at a low rate. Config changes are rare,
    //      so this only needs to be often enough to catch mesh config drift. ----
    static uint32_t lastStateBcast = 0;
    if (webStarted && now - lastStateBcast >= 2000) {
        lastStateBcast = now;
        webBroadcastState();
    }

    // ---- Periodic heartbeat (hub only) ----
    if (webStarted && now - lastHeartbeat >= HEARTBEAT_INTERVAL) {
        lastHeartbeat = now;
        webSendHeartbeat();
    }

    // ---- Heap telemetry. Fragmentation is `largest` collapsing while `free`
    //      still looks fine — that's what kills the web server over hours. ----
    static uint32_t lastHeapLog = 0;
    if (now - lastHeapLog >= 10000) {
        lastHeapLog = now;
        Serial.printf("HEAP free=%u largest=%u min=%u ws=%u hub=%d\n",
                      ESP.getFreeHeap(), ESP.getMaxAllocHeap(), ESP.getMinFreeHeap(),
                      webStarted ? webClientCount() : 0, meshIsHub() ? 1 : 0);
    }
}
