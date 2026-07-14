#pragma once
#include "config.h"

struct Vec3 {
    float x, y, z;
};

class Sensor {
public:
    // Initialize I2C and wake up the MPU6050.
    // Returns false if the sensor is not found.
    bool begin(uint8_t sda, uint8_t scl);

    // Sample the gravity vector over ~1 second.
    // Call while the trampoline is still — don't move it during calibration.
    void calibrate();

    // Check for a landing event. Also feeds the rolling idle-baseline accumulator
    // (an impact resets the window, a quiet sample extends it).
    // Returns intensity (0.0–1.0) if a landing is detected, or -1.0 if not.
    float detectLanding(float threshold, uint32_t now);

    // Re-trim the baseline (gravity direction + restG) from accumulated idle
    // samples once the trampoline has been quiet for idleMs — using the data
    // already collected, so it never blocks. Returns true if it recalibrated.
    bool maybeRecalibrate(uint32_t now, uint32_t idleMs);

private:
    Vec3 gravity = {0, 0, 1};  // Default Z-up direction, overwritten by calibrate()
    float restG = 1.0f;        // Measured |accel| at rest, captured in calibrate()

    // Rolling accumulator for idle auto-recalibration. Sums quiet samples since
    // the last impact; reset whenever an impact interrupts the idle window.
    Vec3 baselineSum = {0, 0, 0};
    uint32_t baselineCount = 0;
    uint32_t baselineStartMs = 0;

    Vec3 readRaw();
    static float dot(const Vec3& a, const Vec3& b);
    static Vec3 normalize(const Vec3& v);
};
