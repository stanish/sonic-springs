#pragma once
#include "config.h"

// Start WiFi AP, mount LittleFS, launch HTTP + WebSocket servers.
// Pointers are stored — the objects must outlive the server.
void webSetup(NodeRuntime& node, SystemConfig& system);

// Full snapshot (live fields + every node's config + system config).
// Send on connect and periodically at a low rate — it's the expensive one.
void webBroadcastState();

// Live tick: just the fields that change frame to frame. Cheap; send at rate.
void webBroadcastLive();

// Connected WebSocket clients (diagnostics).
uint8_t webClientCount();

// Notify clients of a sensor impact
void webSendSensor(float intensity, float momentum);

// Send periodic heartbeat (call from loop at HEARTBEAT_INTERVAL)
void webSendHeartbeat();

// Cleanup stale WebSocket connections (call from loop)
void webLoop();

// Returns true if a WebSocket message changed config since last check
bool webConsumeConfigDirty();
