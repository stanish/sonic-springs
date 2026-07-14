#include "nvs_store.h"
#include <Preferences.h>

static Preferences prefs;
static bool dirty = false;
static uint32_t dirtyTime = 0;

void nvsLoad(NodeConfig& nc, SystemConfig& sc) {
    prefs.begin(NVS_NAMESPACE, true);

    nc.sensitivityThreshold = prefs.getFloat("nc_sens", nc.sensitivityThreshold);
    nc.debounceMs = prefs.getUInt("nc_dbnc", nc.debounceMs);
    nc.activeMode = (ActiveMode)prefs.getUChar("nc_mode", (uint8_t)nc.activeMode);
    nc.primaryColor.r = prefs.getUChar("nc_pc_r", nc.primaryColor.r);
    nc.primaryColor.g = prefs.getUChar("nc_pc_g", nc.primaryColor.g);
    nc.primaryColor.b = prefs.getUChar("nc_pc_b", nc.primaryColor.b);
    nc.secondaryColor.r = prefs.getUChar("nc_sc_r", nc.secondaryColor.r);
    nc.secondaryColor.g = prefs.getUChar("nc_sc_g", nc.secondaryColor.g);
    nc.secondaryColor.b = prefs.getUChar("nc_sc_b", nc.secondaryColor.b);
    nc.decayMs = prefs.getUInt("nc_decay", nc.decayMs);
    nc.trampolineDiameter = prefs.getFloat("nc_diam", nc.trampolineDiameter);

    sc.maxBrightness = prefs.getFloat("sc_brt", sc.maxBrightness);
    sc.idleTimeoutMs = prefs.getUInt("sc_idle_t", sc.idleTimeoutMs);
    sc.crossNodeEnabled = prefs.getBool("sc_cross", sc.crossNodeEnabled);
    sc.idleProfile = (IdleProfile)prefs.getUChar("sc_idle_p", (uint8_t)sc.idleProfile);
    for (uint8_t i = 0; i < NUM_IDLE_PROFILES; i++) {
        char key[8];
        snprintf(key, sizeof(key), "ic%u_r", i); sc.idleColors[i].r = prefs.getUChar(key, sc.idleColors[i].r);
        snprintf(key, sizeof(key), "ic%u_g", i); sc.idleColors[i].g = prefs.getUChar(key, sc.idleColors[i].g);
        snprintf(key, sizeof(key), "ic%u_b", i); sc.idleColors[i].b = prefs.getUChar(key, sc.idleColors[i].b);
    }
    sc.momentumGain = prefs.getFloat("sc_mgain", sc.momentumGain);
    sc.spinSpeedMax = prefs.getFloat("sc_spdmx", sc.spinSpeedMax);
    sc.spinCycleColors = prefs.getBool("sc_spincyc", sc.spinCycleColors);
    sc.cycleModesEnabled = prefs.getBool("sc_modecyc", sc.cycleModesEnabled);
    sc.cycleMode = (ActiveMode)prefs.getUChar("sc_cycmode", (uint8_t)sc.cycleMode);

    prefs.end();
    Serial.println("NVS: config loaded");
}

void nvsSave(const NodeConfig& nc, const SystemConfig& sc) {
    prefs.begin(NVS_NAMESPACE, false);

    prefs.putFloat("nc_sens", nc.sensitivityThreshold);
    prefs.putUInt("nc_dbnc", nc.debounceMs);
    prefs.putUChar("nc_mode", (uint8_t)nc.activeMode);
    prefs.putUChar("nc_pc_r", nc.primaryColor.r);
    prefs.putUChar("nc_pc_g", nc.primaryColor.g);
    prefs.putUChar("nc_pc_b", nc.primaryColor.b);
    prefs.putUChar("nc_sc_r", nc.secondaryColor.r);
    prefs.putUChar("nc_sc_g", nc.secondaryColor.g);
    prefs.putUChar("nc_sc_b", nc.secondaryColor.b);
    prefs.putUInt("nc_decay", nc.decayMs);
    prefs.putFloat("nc_diam", nc.trampolineDiameter);

    prefs.putFloat("sc_brt", sc.maxBrightness);
    prefs.putUInt("sc_idle_t", sc.idleTimeoutMs);
    prefs.putBool("sc_cross", sc.crossNodeEnabled);
    prefs.putUChar("sc_idle_p", (uint8_t)sc.idleProfile);
    for (uint8_t i = 0; i < NUM_IDLE_PROFILES; i++) {
        char key[8];
        snprintf(key, sizeof(key), "ic%u_r", i); prefs.putUChar(key, sc.idleColors[i].r);
        snprintf(key, sizeof(key), "ic%u_g", i); prefs.putUChar(key, sc.idleColors[i].g);
        snprintf(key, sizeof(key), "ic%u_b", i); prefs.putUChar(key, sc.idleColors[i].b);
    }
    prefs.putFloat("sc_mgain", sc.momentumGain);
    prefs.putFloat("sc_spdmx", sc.spinSpeedMax);
    prefs.putBool("sc_spincyc", sc.spinCycleColors);
    prefs.putBool("sc_modecyc", sc.cycleModesEnabled);
    prefs.putUChar("sc_cycmode", (uint8_t)sc.cycleMode);

    prefs.end();
    Serial.println("NVS: config saved");
}

void nvsMarkDirty() {
    dirty = true;
    dirtyTime = millis();
}

void nvsLoop(const NodeConfig& nc, const SystemConfig& sc) {
    if (!dirty) return;
    if (millis() - dirtyTime < NVS_SAVE_DELAY_MS) return;

    dirty = false;
    nvsSave(nc, sc);
}
