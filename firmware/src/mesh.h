#pragma once
#include <Arduino.h>
#include "config.h"   // NodeState

// Resilient ESP-NOW mesh. All boards run identical firmware. Every node
// announces itself continuously; the first node up becomes master (hosts the
// Wi-Fi AP + web UI), others join as members. Boards can join the running mesh
// at any time, and members re-elect a new master if the current one goes silent.
// Node IDs are MAC-sorted (stable), independent of who is master.

void meshSetup();                // init Wi-Fi (AP_STA, fixed channel) + ESP-NOW (call in setup)
void meshLoop(uint32_t now);     // run election + announce (call every loop)
void meshSetLocalState(NodeState state, float momentum, float lastIntensity, uint32_t lastImpactMs);  // feed local runtime state

uint8_t meshNodeId();      // this node's MAC-sorted ID (0-based)
uint8_t meshNodeCount();   // active nodes in the mesh (including self)
bool    meshIsHub();       // true if this node is the current master/hub
bool    meshRoleResolved();// true once the election has settled (master or member)
uint32_t meshNow();        // mesh-synced clock (aligned to the master) for idle animations

// Mesh-wide view for cross-node coordination (stale peers drop out):
uint8_t meshActiveCount(uint32_t now);                               // # of non-idle nodes
uint8_t meshIdleNodeIds(uint32_t now, uint8_t* out, uint8_t maxOut); // fills idle node IDs, returns count

// --- Config sharing + hub aggregation ---
// Each node broadcasts its config (rate-limited); call every loop.
void meshShareConfig(const NodeConfig& cfg, uint32_t now);

// Hub -> node config push (by node id) and hub -> all system push.
void meshSendConfig(uint8_t targetId, const NodeConfig& cfg, uint32_t now);
void meshSendSystem(const SystemConfig& sys);

// Apply config/system pushed from the hub (poll in loop; true if one was pending).
bool meshTakeConfig(NodeConfig& out);
bool meshTakeSystem(SystemConfig& out);

// Look up a node's last-known config by id (for the hub to edit + re-push).
bool meshGetConfig(uint8_t id, NodeConfig& out);

// Hub -> node manual impact (Tune-tab jump); node applies it via meshTakeImpact.
void meshSendTrigger(uint8_t targetId, float intensity, uint32_t now);
bool meshTakeImpact(float& out);

// Cross-node ripple: a node broadcasts when it's jumped; peers echo it scaled.
void meshBroadcastRipple(float intensity);
bool meshTakeRipple(float& out);

// Snapshot of every mesh node for the hub's web UI.
struct MeshNodeSnapshot {
    uint8_t id;
    bool isHub;
    uint8_t state;     // NodeState
    float momentum;
    float lastIntensity;
    uint32_t lastImpactMs;
    bool hasConfig;
    NodeConfig config;
};
uint8_t meshSnapshot(uint32_t now, MeshNodeSnapshot* out, uint8_t maxOut);
