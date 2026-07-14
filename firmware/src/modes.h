#pragma once
#include "config.h"

struct RenderContext {
    NodeRuntime& node;
    const SystemConfig& system;
    uint32_t now;
    uint8_t activeCount;
    const uint8_t* idleNodeIds;
    uint8_t idleNodeCount;
};

// Render a single frame for this node.
// Writes to node.leds[], blending active mode with idle based on decay factor,
// then applies brightness cap and cross-node boost.
void renderNode(RenderContext& ctx);
