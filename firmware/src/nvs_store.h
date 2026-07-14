#pragma once
#include "config.h"

void nvsLoad(NodeConfig& nodeConfig, SystemConfig& systemConfig);
void nvsSave(const NodeConfig& nodeConfig, const SystemConfig& systemConfig);

// Call from loop() — writes to NVS after NVS_SAVE_DELAY_MS of no changes
void nvsMarkDirty();
void nvsLoop(const NodeConfig& nodeConfig, const SystemConfig& systemConfig);
