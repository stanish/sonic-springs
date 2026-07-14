#pragma once
#include "config.h"

// Start WiFi AP, mount LittleFS, launch HTTP + WebSocket servers.
// Pointers are stored — the objects must outlive the server.
void webSetup(NodeRuntime& node, SystemConfig& system);

// Send state snapshot to all connected clients
void webBroadcastState();

// Notify clients of a sensor impact
void webSendSensor(float intensity, float momentum);

// Send periodic heartbeat (call from loop at HEARTBEAT_INTERVAL)
void webSendHeartbeat();

// Cleanup stale WebSocket connections (call from loop)
void webLoop();

// Returns true if a WebSocket message changed config since last check
bool webConsumeConfigDirty();
