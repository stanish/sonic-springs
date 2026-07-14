#include "engine.h"
#include <math.h>

// ---- Momentum ----

static void decayMomentum(NodeRuntime& node, uint32_t dt) {
    node.momentum = fmaxf(0.0f, node.momentum - MOMENTUM_DECAY_RATE * dt);
}

void applyImpact(NodeRuntime& node, float intensity, uint32_t now) {
    uint32_t timeSinceLast = now - node.lastImpactTime;
    if (timeSinceLast < node.config.debounceMs) return;

    node.momentum = fminf(MOMENTUM_MAX, node.momentum + node.system->momentumGain * intensity);
    node.lastImpactTime = now;
    node.lastImpactIntensity = intensity;
    node.state = NodeState::ACTIVE;
}

// ---- State Machine ----

void updateNodeState(NodeRuntime& node, uint32_t now, uint32_t dt) {
    decayMomentum(node, dt);

    if (node.state == NodeState::IDLE) return;

    uint32_t timeSinceImpact = now - node.lastImpactTime;

    if (timeSinceImpact > node.config.decayMs) {
        node.state = NodeState::DECAYING;
    }
    if (timeSinceImpact > node.system->idleTimeoutMs) {
        node.state = NodeState::IDLE;
        node.momentum = 0;
    }
}

// ---- Decay Factor ----

float getDecayFactor(const NodeRuntime& node, uint32_t now) {
    if (node.state == NodeState::IDLE) return 0.0f;
    if (node.lastImpactTime == 0) return 0.0f;

    uint32_t timeSinceImpact = now - node.lastImpactTime;
    if (timeSinceImpact == 0) return 1.0f;

    // Hold active mode at 100% until 1s before idle timeout, then crossfade
    const uint32_t fadeMs = 1000;
    uint32_t fadeStart = node.system->idleTimeoutMs - fadeMs;
    if (timeSinceImpact <= fadeStart) return 1.0f;
    return fmaxf(0.0f, 1.0f - (float)(timeSinceImpact - fadeStart) / (float)fadeMs);
}
