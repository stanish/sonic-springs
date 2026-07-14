#pragma once
#include "config.h"

// Process a landing impact: update momentum, mark node active.
// Ignores impacts within the debounce window.
void applyImpact(NodeRuntime& node, float intensity, uint32_t now);

// Advance the state machine: decay momentum, transition active→decaying→idle.
void updateNodeState(NodeRuntime& node, uint32_t now, uint32_t dt);

float getDecayFactor(const NodeRuntime& node, uint32_t now);
