#include "mesh.h"
#include "config.h"
#include <WiFi.h>
#include <esp_now.h>
#include <esp_wifi.h>
#include <string.h>

#define MESH_MAX_NODES   8
#define ANNOUNCE_MS      200    // ms between presence announcements
#define SEARCH_MS        1500   // listen this long at boot before claiming master
#define MASTER_TIMEOUT   2000   // member re-elects if no master heard in this long
#define PEER_STALE_MS    1500   // drop a node not heard from in this long

#define CONFIG_SHARE_MS  1000   // node re-broadcasts its config this often

enum : uint8_t { MSG_ANNOUNCE = 1, MSG_CONFIG = 2, MSG_SETCONFIG = 3, MSG_SETSYS = 4, MSG_TRIGGER = 5, MSG_RIPPLE = 6 };
enum Role : uint8_t { ROLE_SEARCHING = 0, ROLE_MASTER = 1, ROLE_MEMBER = 2 };

struct __attribute__((packed)) Announce {
    uint8_t type;       // MSG_ANNOUNCE
    uint8_t mac[6];     // sender identity
    uint8_t role;       // Role
    uint8_t state;      // NodeState
    float   momentum;
    float   lastIntensity;   // most recent impact intensity
    uint32_t lastImpactMs;   // sender millis() of that impact (change = new hit)
    uint32_t senderMillis;   // sender's millis() at send — members align to the master's
};

// Config-bearing messages embed POD structs — left naturally aligned (all
// boards run identical firmware, so the layout matches on both ends).
struct ConfigMsg {
    uint8_t type;       // MSG_CONFIG  (node -> all: "here's my config")
    uint8_t mac[6];
    NodeConfig config;
};
struct SetConfigMsg {
    uint8_t type;       // MSG_SETCONFIG  (hub -> node: "set your config")
    uint8_t targetMac[6];
    NodeConfig config;
};
struct SetSysMsg {
    uint8_t type;       // MSG_SETSYS  (hub -> all: "set system config")
    SystemConfig system;
};
struct __attribute__((packed)) TriggerMsg {
    uint8_t type;       // MSG_TRIGGER  (hub -> node: "jump now")
    uint8_t targetMac[6];
    float intensity;
};
struct __attribute__((packed)) RippleMsg {
    uint8_t type;       // MSG_RIPPLE  (any node -> all: "I was jumped, ripple")
    float intensity;
};

struct NodeInfo {
    bool present;
    uint8_t mac[6];
    uint32_t lastSeen;
    uint8_t role;
    uint8_t state;
    float momentum;
    float lastIntensity;
    uint32_t lastImpactMs;
    bool hasConfig;
    NodeConfig config;
};

static const uint8_t BCAST[6] = {0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF};
static uint8_t selfMac[6];
static NodeInfo roster[MESH_MAX_NODES];
static uint8_t selfSlot = 0;

static uint8_t myRole = ROLE_SEARCHING;
static int32_t meshTimeOffset = 0;   // local millis() + this ≈ the master's clock (members)
static uint32_t bootTime = 0;
static uint32_t lastAnnounce = 0;
static uint8_t localState = (uint8_t)NodeState::IDLE;
static float localMomentum = 0.0f;
static float localIntensity = 0.0f;
static uint32_t localImpactMs = 0;
static uint32_t lastConfigShare = 0;

// Config/system pushed to this node from the hub, applied in the main loop.
static bool pendingConfig = false;
static NodeConfig pendingConfigVal;
static bool pendingSys = false;
static SystemConfig pendingSysVal;
static bool pendingImpact = false;
static float pendingImpactVal = 0.0f;
static bool pendingRipple = false;
static float pendingRippleVal = 0.0f;

// ---- roster helpers ----

static int findSlot(const uint8_t* mac) {
    for (uint8_t i = 0; i < MESH_MAX_NODES; i++)
        if (roster[i].present && memcmp(roster[i].mac, mac, 6) == 0) return (int)i;
    return -1;
}

static int upsert(const uint8_t* mac) {
    int s = findSlot(mac);
    if (s >= 0) return s;
    for (uint8_t i = 0; i < MESH_MAX_NODES; i++) {
        if (!roster[i].present) {
            roster[i].present = true;
            memcpy(roster[i].mac, mac, 6);
            roster[i].role = ROLE_SEARCHING;
            roster[i].state = (uint8_t)NodeState::IDLE;
            roster[i].momentum = 0.0f;
            return (int)i;
        }
    }
    return -1;
}

// Number of active (present, non-stale) MACs strictly less than `mac` — the
// node's MAC-sorted ID.
static uint8_t idOf(const uint8_t* mac, uint32_t now) {
    uint8_t rank = 0;
    for (uint8_t i = 0; i < MESH_MAX_NODES; i++) {
        if (!roster[i].present) continue;
        if (i != selfSlot && now - roster[i].lastSeen > PEER_STALE_MS) continue;
        if (memcmp(roster[i].mac, mac, 6) < 0) rank++;
    }
    return rank;
}

static void onRecv(const uint8_t* /*mac*/, const uint8_t* data, int len) {
    if (len < 1) return;
    switch (data[0]) {
        case MSG_ANNOUNCE:
            if (len >= (int)sizeof(Announce)) {
                const Announce* a = (const Announce*)data;
                int s = upsert(a->mac);
                if (s < 0) return;
                roster[s].lastSeen = millis();
                roster[s].role = a->role;
                roster[s].state = a->state;
                roster[s].momentum = a->momentum;
                roster[s].lastIntensity = a->lastIntensity;
                roster[s].lastImpactMs = a->lastImpactMs;
                // Align our clock to the master's so idle animations stay in step.
                if (a->role == ROLE_MASTER) meshTimeOffset = (int32_t)(a->senderMillis - millis());
            }
            break;
        case MSG_CONFIG:
            if (len >= (int)sizeof(ConfigMsg)) {
                const ConfigMsg* m = (const ConfigMsg*)data;
                int s = upsert(m->mac);
                if (s < 0) return;
                roster[s].lastSeen = millis();
                roster[s].config = m->config;
                roster[s].hasConfig = true;
            }
            break;
        case MSG_SETCONFIG:
            if (len >= (int)sizeof(SetConfigMsg)) {
                const SetConfigMsg* m = (const SetConfigMsg*)data;
                if (memcmp(m->targetMac, selfMac, 6) == 0) {
                    pendingConfigVal = m->config;
                    pendingConfig = true;
                }
            }
            break;
        case MSG_SETSYS:
            if (len >= (int)sizeof(SetSysMsg)) {
                pendingSysVal = ((const SetSysMsg*)data)->system;
                pendingSys = true;
            }
            break;
        case MSG_TRIGGER:
            if (len >= (int)sizeof(TriggerMsg)) {
                const TriggerMsg* m = (const TriggerMsg*)data;
                if (memcmp(m->targetMac, selfMac, 6) == 0) {
                    pendingImpactVal = m->intensity;
                    pendingImpact = true;
                }
            }
            break;
        case MSG_RIPPLE:
            if (len >= (int)sizeof(RippleMsg)) {
                pendingRippleVal = ((const RippleMsg*)data)->intensity;
                pendingRipple = true;
            }
            break;
    }
}

// ---- public API ----

void meshSetup() {
    WiFi.mode(WIFI_AP_STA);
    esp_wifi_set_channel(WIFI_CHANNEL, WIFI_SECOND_CHAN_NONE);
    WiFi.macAddress(selfMac);

    if (esp_now_init() != ESP_OK) {
        Serial.println("Mesh: ESP-NOW init failed");
        return;
    }
    esp_now_register_recv_cb(onRecv);

    esp_now_peer_info_t peer = {};
    memcpy(peer.peer_addr, BCAST, 6);
    peer.channel = WIFI_CHANNEL;
    peer.ifidx = WIFI_IF_STA;
    peer.encrypt = false;
    esp_now_add_peer(&peer);

    selfSlot = upsert(selfMac);
    roster[selfSlot].lastSeen = millis();
    bootTime = millis();
    Serial.printf("Mesh: %02X:%02X:%02X:%02X:%02X:%02X searching for master...\n",
        selfMac[0], selfMac[1], selfMac[2], selfMac[3], selfMac[4], selfMac[5]);
}

void meshSetLocalState(NodeState state, float momentum, float lastIntensity, uint32_t lastImpactMs) {
    localState = (uint8_t)state;
    localMomentum = momentum;
    localIntensity = lastIntensity;
    localImpactMs = lastImpactMs;
}

void meshLoop(uint32_t now) {
    // Keep our own roster slot fresh.
    roster[selfSlot].lastSeen = now;
    roster[selfSlot].role = myRole;
    roster[selfSlot].state = localState;
    roster[selfSlot].momentum = localMomentum;
    roster[selfSlot].lastIntensity = localIntensity;
    roster[selfSlot].lastImpactMs = localImpactMs;

    // Prune stale peers (never ourselves).
    for (uint8_t i = 0; i < MESH_MAX_NODES; i++) {
        if (i == selfSlot || !roster[i].present) continue;
        if (now - roster[i].lastSeen > PEER_STALE_MS) roster[i].present = false;
    }

    // Survey the mesh: is there another (live) master, and what's the lowest MAC?
    bool otherMaster = false;
    uint8_t otherMasterMac[6];
    uint8_t lowest[6];
    memcpy(lowest, selfMac, 6);
    uint32_t masterLastSeen = 0;
    for (uint8_t i = 0; i < MESH_MAX_NODES; i++) {
        if (!roster[i].present) continue;
        if (i != selfSlot && now - roster[i].lastSeen > PEER_STALE_MS) continue;
        if (memcmp(roster[i].mac, lowest, 6) < 0) memcpy(lowest, roster[i].mac, 6);
        if (i != selfSlot && roster[i].role == ROLE_MASTER) {
            if (!otherMaster || memcmp(roster[i].mac, otherMasterMac, 6) < 0)
                memcpy(otherMasterMac, roster[i].mac, 6);
            otherMaster = true;
            if (roster[i].lastSeen > masterLastSeen) masterLastSeen = roster[i].lastSeen;
        }
    }

    // Election state machine.
    switch (myRole) {
        case ROLE_SEARCHING:
            if (otherMaster) {
                myRole = ROLE_MEMBER;
                Serial.println("Mesh: joined as MEMBER");
            } else if (now - bootTime >= SEARCH_MS && memcmp(selfMac, lowest, 6) == 0) {
                myRole = ROLE_MASTER;
                Serial.println("Mesh: no master found — becoming MASTER (HUB)");
            }
            break;
        case ROLE_MASTER:
            // Two masters: the higher MAC steps down via clean restart (rare).
            if (otherMaster && memcmp(otherMasterMac, selfMac, 6) < 0) {
                Serial.println("Mesh: master conflict — restarting to re-elect");
                delay(50);
                esp_restart();
            }
            break;
        case ROLE_MEMBER:
            if (!otherMaster) {
                myRole = ROLE_SEARCHING;
                bootTime = now;
                Serial.println("Mesh: master lost — re-electing");
            }
            break;
    }

    // Broadcast presence.
    if (now - lastAnnounce >= ANNOUNCE_MS) {
        lastAnnounce = now;
        Announce a;
        a.type = MSG_ANNOUNCE;
        memcpy(a.mac, selfMac, 6);
        a.role = myRole;
        a.state = localState;
        a.momentum = localMomentum;
        a.lastIntensity = localIntensity;
        a.lastImpactMs = localImpactMs;
        a.senderMillis = now;
        esp_now_send(BCAST, (const uint8_t*)&a, sizeof(a));
    }
}

uint8_t meshNodeId() { return idOf(selfMac, millis()); }

uint8_t meshNodeCount() {
    uint32_t now = millis();
    uint8_t n = 0;
    for (uint8_t i = 0; i < MESH_MAX_NODES; i++) {
        if (!roster[i].present) continue;
        if (i != selfSlot && now - roster[i].lastSeen > PEER_STALE_MS) continue;
        n++;
    }
    return n;
}

bool meshIsHub() { return myRole == ROLE_MASTER; }
bool meshRoleResolved() { return myRole != ROLE_SEARCHING; }

// Mesh-wide clock: the master is the reference; members add their tracked offset.
uint32_t meshNow() {
    return (myRole == ROLE_MASTER) ? millis() : (millis() + (uint32_t)meshTimeOffset);
}

uint8_t meshActiveCount(uint32_t now) {
    uint8_t count = 0;
    for (uint8_t i = 0; i < MESH_MAX_NODES; i++) {
        if (!roster[i].present) continue;
        if (i != selfSlot && now - roster[i].lastSeen > PEER_STALE_MS) continue;
        if (roster[i].state != (uint8_t)NodeState::IDLE) count++;
    }
    return count;
}

uint8_t meshIdleNodeIds(uint32_t now, uint8_t* out, uint8_t maxOut) {
    uint8_t n = 0;
    for (uint8_t i = 0; i < MESH_MAX_NODES && n < maxOut; i++) {
        if (!roster[i].present) continue;
        if (i != selfSlot && now - roster[i].lastSeen > PEER_STALE_MS) continue;
        if (roster[i].state == (uint8_t)NodeState::IDLE) out[n++] = idOf(roster[i].mac, now);
    }
    // Sort ascending by id so every node builds the SAME ordered list. Without
    // this, self is always roster slot 0, so idleNodeIds[0] is always this node
    // → every node claims travel slot 0 and they all light at once instead of
    // handing off in turn.
    for (uint8_t i = 1; i < n; i++) {
        uint8_t v = out[i];
        int8_t j = (int8_t)i - 1;
        while (j >= 0 && out[j] > v) { out[j + 1] = out[j]; j--; }
        out[j + 1] = v;
    }
    return n;
}

void meshShareConfig(const NodeConfig& cfg, uint32_t now) {
    roster[selfSlot].config = cfg;
    roster[selfSlot].hasConfig = true;
    if (now - lastConfigShare < CONFIG_SHARE_MS) return;
    lastConfigShare = now;
    ConfigMsg m;
    m.type = MSG_CONFIG;
    memcpy(m.mac, selfMac, 6);
    m.config = cfg;
    esp_now_send(BCAST, (const uint8_t*)&m, sizeof(m));
}

void meshSendConfig(uint8_t targetId, const NodeConfig& cfg, uint32_t now) {
    for (uint8_t i = 0; i < MESH_MAX_NODES; i++) {
        if (!roster[i].present) continue;
        if (i != selfSlot && now - roster[i].lastSeen > PEER_STALE_MS) continue;
        if (idOf(roster[i].mac, now) != targetId) continue;
        SetConfigMsg m;
        m.type = MSG_SETCONFIG;
        memcpy(m.targetMac, roster[i].mac, 6);
        m.config = cfg;
        esp_now_send(BCAST, (const uint8_t*)&m, sizeof(m));
        return;
    }
}

void meshSendSystem(const SystemConfig& sys) {
    SetSysMsg m;
    m.type = MSG_SETSYS;
    m.system = sys;
    esp_now_send(BCAST, (const uint8_t*)&m, sizeof(m));
}

void meshSendTrigger(uint8_t targetId, float intensity, uint32_t now) {
    for (uint8_t i = 0; i < MESH_MAX_NODES; i++) {
        if (!roster[i].present) continue;
        if (i != selfSlot && now - roster[i].lastSeen > PEER_STALE_MS) continue;
        if (idOf(roster[i].mac, now) != targetId) continue;
        TriggerMsg m;
        m.type = MSG_TRIGGER;
        memcpy(m.targetMac, roster[i].mac, 6);
        m.intensity = intensity;
        esp_now_send(BCAST, (const uint8_t*)&m, sizeof(m));
        return;
    }
}

bool meshTakeImpact(float& out) {
    if (!pendingImpact) return false;
    out = pendingImpactVal;
    pendingImpact = false;
    return true;
}

void meshBroadcastRipple(float intensity) {
    RippleMsg m;
    m.type = MSG_RIPPLE;
    m.intensity = intensity;
    esp_now_send(BCAST, (const uint8_t*)&m, sizeof(m));
}

bool meshTakeRipple(float& out) {
    if (!pendingRipple) return false;
    out = pendingRippleVal;
    pendingRipple = false;
    return true;
}

bool meshTakeConfig(NodeConfig& out) {
    if (!pendingConfig) return false;
    out = pendingConfigVal;
    pendingConfig = false;
    return true;
}

bool meshTakeSystem(SystemConfig& out) {
    if (!pendingSys) return false;
    out = pendingSysVal;
    pendingSys = false;
    return true;
}

bool meshGetConfig(uint8_t id, NodeConfig& out) {
    uint32_t now = millis();
    for (uint8_t i = 0; i < MESH_MAX_NODES; i++) {
        if (!roster[i].present) continue;
        if (i != selfSlot && now - roster[i].lastSeen > PEER_STALE_MS) continue;
        if (idOf(roster[i].mac, now) == id && roster[i].hasConfig) {
            out = roster[i].config;
            return true;
        }
    }
    return false;
}

uint8_t meshSnapshot(uint32_t now, MeshNodeSnapshot* out, uint8_t maxOut) {
    uint8_t n = 0;
    for (uint8_t i = 0; i < MESH_MAX_NODES && n < maxOut; i++) {
        if (!roster[i].present) continue;
        if (i != selfSlot && now - roster[i].lastSeen > PEER_STALE_MS) continue;
        out[n].id = idOf(roster[i].mac, now);
        out[n].isHub = (roster[i].role == ROLE_MASTER);
        out[n].state = roster[i].state;
        out[n].momentum = roster[i].momentum;
        out[n].lastIntensity = roster[i].lastIntensity;
        out[n].lastImpactMs = roster[i].lastImpactMs;
        out[n].hasConfig = roster[i].hasConfig;
        out[n].config = roster[i].config;
        n++;
    }
    return n;
}
