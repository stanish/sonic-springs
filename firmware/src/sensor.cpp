#include "sensor.h"
#include <Arduino.h>
#include <Wire.h>
#include <math.h>

bool Sensor::begin(uint8_t sda, uint8_t scl) {
    Wire.begin(sda, scl);
    Wire.setClock(400000);  // 400 kHz I2C

    // Wake up MPU6050 (clear sleep bit in PWR_MGMT_1)
    Wire.beginTransmission(MPU6050_ADDR);
    Wire.write(0x6B);
    Wire.write(0x00);
    uint8_t err = Wire.endTransmission();
    if (err != 0) {
        // Diagnostic: scan the bus so a wiring/address problem is visible in the log.
        Serial.print("I2C scan: ");
        bool any = false;
        for (uint8_t a = 1; a < 127; a++) {
            Wire.beginTransmission(a);
            if (Wire.endTransmission() == 0) { Serial.printf("0x%02X ", a); any = true; }
        }
        Serial.println(any ? "" : "(nothing responding — check SDA/SCL on GPIO 8/9)");
        return false;
    }

    // Set accelerometer range to +/-4g
    // Gives good resolution for both idle (1g) and hard landings (up to ~4g)
    Wire.beginTransmission(MPU6050_ADDR);
    Wire.write(0x1C);       // ACCEL_CONFIG register
    Wire.write(0x08);       // AFS_SEL = 1 → +/-4g
    Wire.endTransmission();

    // Set low-pass filter to 44Hz bandwidth
    // Smooths out high-frequency vibration noise from the trampoline frame
    Wire.beginTransmission(MPU6050_ADDR);
    Wire.write(0x1A);       // CONFIG register (DLPF)
    Wire.write(0x03);       // DLPF_CFG = 3 → 44Hz accel bandwidth
    Wire.endTransmission();

    return true;
}

void Sensor::calibrate() {
    // Average many samples to find the gravity vector.
    // The sensor can be mounted in any orientation — this captures
    // whichever direction gravity is pulling and uses it as "down."

    Vec3 sum = {0, 0, 0};
    for (int i = 0; i < CALIBRATION_SAMPLES; i++) {
        Vec3 raw = readRaw();
        sum.x += raw.x;
        sum.y += raw.y;
        sum.z += raw.z;
        delay(10);
    }

    sum.x /= CALIBRATION_SAMPLES;
    sum.y /= CALIBRATION_SAMPLES;
    sum.z /= CALIBRATION_SAMPLES;

    // Capture the actual rest magnitude as the baseline. The sensor won't read
    // exactly 1.0g at rest (scale/bias tolerance), so subtracting a hardcoded
    // 1.0 in detectLanding() leaves a constant offset that reads as a perpetual
    // landing. Using the measured rest projection cancels that offset out.
    restG = sqrtf(sum.x * sum.x + sum.y * sum.y + sum.z * sum.z);
    gravity = normalize(sum);
    Serial.printf("Calibration: restG=%.3f gravity=(%.2f,%.2f,%.2f)\n",
        restG, gravity.x, gravity.y, gravity.z);
}

float Sensor::detectLanding(float threshold, uint32_t now) {
    Vec3 accel = readRaw();

    // Project acceleration onto the gravity vector and express the spike as a
    // fraction above the measured rest baseline. This is scale-independent:
    // whatever the sensor reads at rest maps to ratio 0, so any constant
    // scale/bias error cancels out.
    // Standing still: ~0 ratio
    // Landing impact: positive ratio (spike in gravity direction)
    // Launch/airborne: negative ratio
    float verticalG = dot(accel, gravity);
    float ratio = (restG > 0.001f) ? (verticalG / restG - 1.0f) : 0.0f;

    if (ratio > threshold) {
        // Impact interrupts the idle window — discard the rolling baseline so
        // recalibration only ever averages genuinely quiet data.
        baselineSum = {0, 0, 0};
        baselineCount = 0;
        return fminf(ratio / MAX_EXCESS_RATIO, 1.0f);
    }

    // Quiet sample: extend the idle window. The first sample of a new window
    // stamps its start time so maybeRecalibrate() can measure the 30s of quiet.
    if (baselineCount == 0) baselineStartMs = now;
    baselineSum.x += accel.x;
    baselineSum.y += accel.y;
    baselineSum.z += accel.z;
    baselineCount++;

    return -1.0f;
}

bool Sensor::maybeRecalibrate(uint32_t now, uint32_t idleMs) {
    if (baselineCount < MIN_BASELINE_SAMPLES) return false;
    if (now - baselineStartMs < idleMs) return false;

    Vec3 avg = {
        baselineSum.x / baselineCount,
        baselineSum.y / baselineCount,
        baselineSum.z / baselineCount,
    };
    restG = sqrtf(avg.x * avg.x + avg.y * avg.y + avg.z * avg.z);
    gravity = normalize(avg);
    Serial.printf("Auto-recalibrated (idle %us): restG=%.3f gravity=(%.2f,%.2f,%.2f)\n",
        idleMs / 1000, restG, gravity.x, gravity.y, gravity.z);

    // Start a fresh window so it re-trims again after the next 30s of quiet.
    baselineSum = {0, 0, 0};
    baselineCount = 0;
    return true;
}

Vec3 Sensor::readRaw() {
    Wire.beginTransmission(MPU6050_ADDR);
    Wire.write(0x3B);       // ACCEL_XOUT_H
    Wire.endTransmission(false);
    Wire.requestFrom((uint8_t)MPU6050_ADDR, (uint8_t)6, (uint8_t)true);

    int16_t ax = (Wire.read() << 8) | Wire.read();
    int16_t ay = (Wire.read() << 8) | Wire.read();
    int16_t az = (Wire.read() << 8) | Wire.read();

    // Convert to g-units at +/-4g range (8192 LSB per g)
    const float scale = 1.0f / 8192.0f;
    return {ax * scale, ay * scale, az * scale};
}

float Sensor::dot(const Vec3& a, const Vec3& b) {
    return a.x * b.x + a.y * b.y + a.z * b.z;
}

Vec3 Sensor::normalize(const Vec3& v) {
    float len = sqrtf(v.x * v.x + v.y * v.y + v.z * v.z);
    if (len < 0.001f) return {0, 0, 1};
    return {v.x / len, v.y / len, v.z / len};
}
