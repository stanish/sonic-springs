#include "web_server.h"
#include "engine.h"
#include "mesh.h"
#include <Arduino.h>
#include <WiFi.h>
#include <esp_wifi.h>
#include <ESPAsyncWebServer.h>
#include <ArduinoJson.h>
#include <LittleFS.h>
#include <math.h>

static AsyncWebServer server(80);
static AsyncWebSocket ws("/ws");

static NodeRuntime* nodePtr = nullptr;
static SystemConfig* sysPtr = nullptr;
static bool configDirty = false;

// ---- String ↔ Enum helpers ----

static const char* modeToStr(ActiveMode m) {
    switch (m) {
        case ActiveMode::SPIN:           return "spin";
        case ActiveMode::STROBE:         return "strobe";
        case ActiveMode::RAINBOW_RIPPLE: return "rainbow-ripple";
        case ActiveMode::LIGHTNING:      return "lightning";
    }
    return "spin";
}

static ActiveMode strToMode(const char* s) {
    if (strcmp(s, "strobe") == 0)         return ActiveMode::STROBE;
    if (strcmp(s, "rainbow-ripple") == 0) return ActiveMode::RAINBOW_RIPPLE;
    if (strcmp(s, "lightning") == 0)      return ActiveMode::LIGHTNING;
    return ActiveMode::SPIN;
}

static const char* profileToStr(IdleProfile p) {
    switch (p) {
        case IdleProfile::OFF:     return "off";
        case IdleProfile::BREATHE: return "breathe";
        case IdleProfile::GLOW:    return "glow";
        case IdleProfile::ORBIT:   return "orbit";
        case IdleProfile::TRAVEL:  return "travel";
    }
    return "breathe";
}

static IdleProfile strToProfile(const char* s) {
    if (strcmp(s, "off") == 0)     return IdleProfile::OFF;
    if (strcmp(s, "glow") == 0)    return IdleProfile::GLOW;
    if (strcmp(s, "orbit") == 0)   return IdleProfile::ORBIT;
    if (strcmp(s, "travel") == 0)  return IdleProfile::TRAVEL;
    return IdleProfile::BREATHE;
}

static const char* stateToStr(NodeState s) {
    switch (s) {
        case NodeState::IDLE:     return "idle";
        case NodeState::ACTIVE:   return "active";
        case NodeState::DECAYING: return "decaying";
    }
    return "idle";
}

// ---- JSON builders ----

// One reused serialize buffer. Building a fresh String per broadcast churned
// the heap badly enough to fragment it over a few hours, at which point the
// server could no longer allocate for new connections — the AP stayed up but
// pages stopped loading.
static char wsBuf[2560];

static void wsSendAll(JsonDocument& doc) {
    size_t n = serializeJson(doc, wsBuf, sizeof(wsBuf));
    if (n > 0 && n < sizeof(wsBuf)) ws.textAll(wsBuf, n);
}

// Live tick: only the fields that actually change frame to frame. Broadcast at
// rate. Deliberately excludes config + system — those are events, not state,
// and shipping them 10x/sec was the bulk of the churn.
static void buildLiveJson(JsonDocument& doc) {
    doc["type"] = "live";
    JsonArray nodes = doc["nodes"].to<JsonArray>();
    MeshNodeSnapshot snap[8];
    uint8_t cnt = meshSnapshot(millis(), snap, 8);
    for (uint8_t i = 0; i < cnt; i++) {
        JsonObject n = nodes.add<JsonObject>();
        n["id"] = snap[i].id;
        n["isHub"] = snap[i].isHub;
        n["state"] = stateToStr((NodeState)snap[i].state);
        n["momentum"] = snap[i].momentum;
        n["lastIntensity"] = snap[i].lastIntensity;
        n["lastImpactMs"] = snap[i].lastImpactMs;
    }
}

// Full state: live fields plus every node's config and the system config. Sent
// on connect and periodically at a low rate — enough to pick up config drift
// from the mesh without paying for it on every tick.
static void buildStateJson(JsonDocument& doc) {
    doc["type"] = "state";

    // All mesh nodes (the hub aggregates everyone's state + config).
    JsonArray nodes = doc["nodes"].to<JsonArray>();
    MeshNodeSnapshot snap[8];
    uint8_t cnt = meshSnapshot(millis(), snap, 8);
    for (uint8_t i = 0; i < cnt; i++) {
        const NodeConfig& c = snap[i].config;
        JsonObject n = nodes.add<JsonObject>();
        n["id"] = snap[i].id;
        n["isHub"] = snap[i].isHub;
        n["state"] = stateToStr((NodeState)snap[i].state);
        n["momentum"] = snap[i].momentum;
        n["lastIntensity"] = snap[i].lastIntensity;
        n["lastImpactMs"] = snap[i].lastImpactMs;

        JsonObject nc = n["config"].to<JsonObject>();
        nc["sensitivityThreshold"] = c.sensitivityThreshold;
        nc["debounceMs"] = c.debounceMs;
        nc["activeMode"] = modeToStr(c.activeMode);
        nc["decayMs"] = c.decayMs;
        nc["trampolineDiameter"] = c.trampolineDiameter;
        JsonObject pc = nc["primaryColor"].to<JsonObject>();
        pc["r"] = c.primaryColor.r; pc["g"] = c.primaryColor.g; pc["b"] = c.primaryColor.b;
        JsonObject scc = nc["secondaryColor"].to<JsonObject>();
        scc["r"] = c.secondaryColor.r; scc["g"] = c.secondaryColor.g; scc["b"] = c.secondaryColor.b;
    }

    JsonObject sys = doc["system"].to<JsonObject>();
    sys["maxBrightness"] = sysPtr->maxBrightness;
    sys["idleTimeoutMs"] = sysPtr->idleTimeoutMs;
    sys["crossNodeEnabled"] = sysPtr->crossNodeEnabled;
    sys["idleProfile"] = profileToStr(sysPtr->idleProfile);
    sys["momentumGain"] = sysPtr->momentumGain;
    sys["spinSpeedMax"] = sysPtr->spinSpeedMax;
    sys["spinCycleColors"] = sysPtr->spinCycleColors;
    sys["cycleModesEnabled"] = sysPtr->cycleModesEnabled;
    sys["cycleMode"] = modeToStr(sysPtr->cycleMode);

    JsonObject ics = sys["idleColors"].to<JsonObject>();
    for (uint8_t i = 0; i < NUM_IDLE_PROFILES; i++) {
        JsonObject c = ics[profileToStr((IdleProfile)i)].to<JsonObject>();
        c["r"] = sysPtr->idleColors[i].r;
        c["g"] = sysPtr->idleColors[i].g;
        c["b"] = sysPtr->idleColors[i].b;
    }
}

// ---- Incoming message handler ----

static void handleMessage(uint8_t* data, size_t len) {
    JsonDocument doc;
    DeserializationError err = deserializeJson(doc, data, len);
    if (err) {
        Serial.printf("WS JSON error: %s\n", err.c_str());
        return;
    }

    const char* type = doc["type"];
    if (!type) return;

    if (strcmp(type, "node_config") == 0) {
        JsonObject cfg = doc["config"];
        if (cfg.isNull()) return;

        // Which node is being edited? Default to the hub's own node.
        uint8_t targetId = doc["nodeId"] | meshNodeId();
        bool isSelf = (targetId == meshNodeId());

        // Start from the target's current config, apply the partial edit, route it.
        NodeConfig nc;
        if (isSelf || !meshGetConfig(targetId, nc)) nc = nodePtr->config;

        if (cfg["sensitivityThreshold"].is<float>())  nc.sensitivityThreshold = cfg["sensitivityThreshold"];
        if (cfg["debounceMs"].is<unsigned int>())      nc.debounceMs = cfg["debounceMs"];
        if (cfg["decayMs"].is<unsigned int>())         nc.decayMs = cfg["decayMs"];
        if (cfg["trampolineDiameter"].is<float>())     nc.trampolineDiameter = cfg["trampolineDiameter"];
        if (cfg["activeMode"].is<const char*>())       nc.activeMode = strToMode(cfg["activeMode"]);
        JsonObject pc = cfg["primaryColor"];
        if (!pc.isNull()) {
            if (pc["r"].is<int>()) nc.primaryColor.r = pc["r"];
            if (pc["g"].is<int>()) nc.primaryColor.g = pc["g"];
            if (pc["b"].is<int>()) nc.primaryColor.b = pc["b"];
        }
        JsonObject sc = cfg["secondaryColor"];
        if (!sc.isNull()) {
            if (sc["r"].is<int>()) nc.secondaryColor.r = sc["r"];
            if (sc["g"].is<int>()) nc.secondaryColor.g = sc["g"];
            if (sc["b"].is<int>()) nc.secondaryColor.b = sc["b"];
        }

        if (isSelf) {
            nodePtr->config = nc;
            nodePtr->ledCount = ledsForDiameter(nc.trampolineDiameter);
            configDirty = true;
        } else {
            meshSendConfig(targetId, nc, millis());  // push to the member
        }
        Serial.printf("WS: node %d config updated\n", targetId);

    } else if (strcmp(type, "system_config") == 0) {
        JsonObject cfg = doc["config"];
        if (cfg.isNull()) return;

        SystemConfig& sc = *sysPtr;
        if (cfg["maxBrightness"].is<float>())
            sc.maxBrightness = cfg["maxBrightness"];
        if (cfg["idleTimeoutMs"].is<unsigned int>())
            sc.idleTimeoutMs = cfg["idleTimeoutMs"];
        if (cfg["crossNodeEnabled"].is<bool>())
            sc.crossNodeEnabled = cfg["crossNodeEnabled"];
        if (cfg["momentumGain"].is<float>())
            sc.momentumGain = cfg["momentumGain"];
        if (cfg["spinSpeedMax"].is<float>())
            sc.spinSpeedMax = cfg["spinSpeedMax"];
        if (cfg["spinCycleColors"].is<bool>())
            sc.spinCycleColors = cfg["spinCycleColors"];
        if (cfg["cycleModesEnabled"].is<bool>())
            sc.cycleModesEnabled = cfg["cycleModesEnabled"];
        if (cfg["cycleMode"].is<const char*>())
            sc.cycleMode = strToMode(cfg["cycleMode"]);
        if (cfg["idleProfile"].is<const char*>())
            sc.idleProfile = strToProfile(cfg["idleProfile"]);

        JsonObject ics = cfg["idleColors"];
        if (!ics.isNull()) {
            for (uint8_t i = 0; i < NUM_IDLE_PROFILES; i++) {
                JsonObject c = ics[profileToStr((IdleProfile)i)];
                if (c.isNull()) continue;
                if (c["r"].is<int>()) sc.idleColors[i].r = c["r"];
                if (c["g"].is<int>()) sc.idleColors[i].g = c["g"];
                if (c["b"].is<int>()) sc.idleColors[i].b = c["b"];
            }
        }

        configDirty = true;
        meshSendSystem(*sysPtr);  // system config is global — push to every node
        Serial.println("WS: system config updated");

    } else if (strcmp(type, "trigger") == 0) {
        // Manual impact from the panel (Tune tab). Route to the target node:
        // the hub jumps itself; otherwise push the impact to the member.
        uint8_t targetId = doc["nodeId"] | meshNodeId();
        float intensity = doc["intensity"].is<float>() ? (float)doc["intensity"] : 0.6f;
        intensity = fminf(fmaxf(intensity, 0.0f), 1.0f);
        if (targetId == meshNodeId()) {
            applyImpact(*nodePtr, intensity, millis());
            if (sysPtr->crossNodeEnabled) meshBroadcastRipple(intensity);
        } else {
            meshSendTrigger(targetId, intensity, millis());
        }
        webSendSensor(intensity, nodePtr->momentum);
        Serial.printf("WS: trigger impact intensity=%.2f\n", intensity);
    }
}

// ---- WebSocket event handler ----

static void onWsEvent(AsyncWebSocket* server, AsyncWebSocketClient* client,
                       AwsEventType type, void* arg, uint8_t* data, size_t len) {
    if (type == WS_EVT_CONNECT) {
        Serial.printf("WS client %u connected\n", client->id());
        JsonDocument doc;
        buildStateJson(doc);
        size_t n = serializeJson(doc, wsBuf, sizeof(wsBuf));
        if (n > 0 && n < sizeof(wsBuf)) client->text(wsBuf, n);

    } else if (type == WS_EVT_DISCONNECT) {
        Serial.printf("WS client %u disconnected\n", client->id());

    } else if (type == WS_EVT_DATA) {
        AwsFrameInfo* info = (AwsFrameInfo*)arg;
        if (info->final && info->index == 0 && info->len == len && info->opcode == WS_TEXT) {
            handleMessage(data, len);
        }
    }
}

// ---- Public API ----

void webSetup(NodeRuntime& node, SystemConfig& system) {
    nodePtr = &node;
    sysPtr = &system;

    // Mesh already set WIFI_AP_STA on the fixed channel; just bring up the AP
    // (hub only) and re-assert the channel so ESP-NOW peers stay reachable.
    WiFi.softAP(WIFI_SSID, WIFI_PASSWORD, WIFI_CHANNEL);
    esp_wifi_set_channel(WIFI_CHANNEL, WIFI_SECOND_CHAN_NONE);
    delay(100);
    Serial.printf("WiFi AP: %s  IP: %s\n", WIFI_SSID, WiFi.softAPIP().toString().c_str());

    if (!LittleFS.begin(true)) {
        Serial.println("LittleFS mount failed");
    } else {
        Serial.println("LittleFS mounted");
    }

    ws.onEvent(onWsEvent);
    server.addHandler(&ws);

    // no-cache: the browser must revalidate each load, so a UI re-upload always
    // shows up instead of serving a stale cached bundle.
    server.serveStatic("/", LittleFS, "/").setDefaultFile("index.html").setCacheControl("no-cache");

    server.begin();
    Serial.println("Web server started on port 80");
}

void webLoop() {
    ws.cleanupClients();
}

void webBroadcastState() {
    if (ws.count() == 0) return;
    JsonDocument doc;
    buildStateJson(doc);
    wsSendAll(doc);
}

void webBroadcastLive() {
    if (ws.count() == 0) return;
    JsonDocument doc;
    buildLiveJson(doc);
    wsSendAll(doc);
}

void webSendSensor(float intensity, float momentum) {
    if (ws.count() == 0) return;
    JsonDocument doc;
    doc["type"] = "sensor";
    doc["intensity"] = intensity;
    doc["momentum"] = momentum;
    wsSendAll(doc);
}

void webSendHeartbeat() {
    if (ws.count() == 0) return;
    JsonDocument doc;
    doc["type"] = "heartbeat";
    doc["uptime"] = millis();
    doc["heap"] = ESP.getFreeHeap();
    doc["rssi"] = WiFi.softAPgetStationNum();
    wsSendAll(doc);
}

uint8_t webClientCount() { return ws.count(); }

bool webConsumeConfigDirty() {
    if (!configDirty) return false;
    configDirty = false;
    return true;
}
