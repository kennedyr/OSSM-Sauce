#include <Arduino.h>

#include "types/defines.h"

#include "Configuration.h"
#include "Homing.h"
#include "MotorMovement.h"

// Raise to decrease, or lower to increase sensitivity of sensorless homing
float powerAvgRangeMultiplier = POWER_AVG_RANGE_MULTIPLIER;

namespace {
  const int outliersSampleSize = OUTLIERS_SAMPLE_SIZE;
  const int powerSampleSize = POWER_SAMPLE_SIZE;
  const int deltaSampleLength = DELTA_SAMPLE_LENGTH;
  static_assert(DELTA_SAMPLE_LENGTH >= OUTLIERS_SAMPLE_SIZE,
    "DELTA_SAMPLE_LENGTH must be at least OUTLIERS_SAMPLE_SIZE");

  float powerAvgRange;
  float powerEMAFast;
  float powerEMASlow;
  float powerEMASlowSmooth;
  float powerEMASlowDoubleSmooth;
  bool powerSpikeTriggered;

  float getPowerReading() {
    float sum = 0;
    for (int i = 0; i < powerSampleSize; i++)
      sum += analogRead(POWER_SENSOR_PIN);
    float sampleAverage = sum / powerSampleSize;

    powerEMAFast = ((sampleAverage - powerEMAFast) * 0.1) + powerEMAFast;

    powerEMASlow = ((sampleAverage - powerEMASlow) * 0.02) + powerEMASlow;
    powerEMASlowSmooth = ((powerEMASlow - powerEMASlowSmooth) * 0.02) + powerEMASlowSmooth;
    powerEMASlowDoubleSmooth = ((powerEMASlowSmooth - powerEMASlowDoubleSmooth) * 0.01) + powerEMASlowDoubleSmooth;

    if (powerEMAFast > powerEMASlowDoubleSmooth + powerAvgRange) {
      powerSpikeTriggered = true;
    }

    return powerEMAFast - powerEMASlowDoubleSmooth;
  }

  void sensorlessHomingTask() {
    float lowestSamples[outliersSampleSize];
    float highestSamples[outliersSampleSize];

    // Root mean square could be a better way to determine averages
    Serial.println("");
    Serial.println("Scanning power consumption variance...");
    Serial.println("");

    powerEMAFast = 0;
    powerEMASlow = 0;
    powerEMASlowSmooth = 0;
    powerEMASlowDoubleSmooth = 0;

    // Relax motor
    digitalWrite(MOTOR_ENABLE_PIN, HIGH);
    delay(600);
    digitalWrite(MOTOR_ENABLE_PIN, LOW);
    delay(100);

    stepper->setAcceleration(180000);
    stepper->setSpeedInUs(1900);

    // Stabilize EMA
    for (int i = 0; i < 1200; i++) {
      getPowerReading();
    }

    // Keep only the lowest and highest samples needed for the range estimate.
    for (int i = 0; i < deltaSampleLength; i++) {
      float sample = getPowerReading();
      if (i < outliersSampleSize) {
        lowestSamples[i] = sample;
        highestSamples[i] = sample;
        continue;
      }

      int lowestMaxIndex = 0;
      int highestMinIndex = 0;
      for (int j = 1; j < outliersSampleSize; j++) {
        if (lowestSamples[j] > lowestSamples[lowestMaxIndex])
          lowestMaxIndex = j;
        if (highestSamples[j] < highestSamples[highestMinIndex])
          highestMinIndex = j;
      }

      if (sample < lowestSamples[lowestMaxIndex])
        lowestSamples[lowestMaxIndex] = sample;
      if (sample > highestSamples[highestMinIndex])
        highestSamples[highestMinIndex] = sample;
    }

    float outliersAvgLow = 0;
    for (int i = 0; i < outliersSampleSize; i++) {
      outliersAvgLow += lowestSamples[i];
    }
    outliersAvgLow = outliersAvgLow / outliersSampleSize;

    float outliersAvgHigh = 0;
    for (int i = 0; i < outliersSampleSize; i++) {
      outliersAvgHigh += highestSamples[i];
    }
    outliersAvgHigh = outliersAvgHigh / outliersSampleSize;

    // Get average range of samples
    powerAvgRange = outliersAvgHigh - outliersAvgLow;
    powerAvgRange *= powerAvgRangeMultiplier;

    Serial.println("");
    Serial.println("Beginning sensorless homing...");
    Serial.print("powerAvgRangeMultiplier: ");
    Serial.println(powerAvgRangeMultiplier);

    stepper->setAutoEnable(true);

    // Find physical maximum limit
    powerEMAFast = powerEMASlowDoubleSmooth;
    powerSpikeTriggered = false;
    int limitPhysicalMax;

    stepper->runForward();
    while (!powerSpikeTriggered) {
      getPowerReading();
    }
    stepper->forceStop();
    stepper->move(-50);
    limitPhysicalMax = stepper->getCurrentPosition();

    delay(300);

    // Find physical minimum limit
    powerEMAFast = powerEMASlowDoubleSmooth;
    powerSpikeTriggered = false;
    int limitPhysicalMin;

    stepper->runBackward();
    while (!powerSpikeTriggered) {
      getPowerReading();
    }
    stepper->forceStop();
    stepper->move(50);
    limitPhysicalMin = stepper->getCurrentPosition();

    delay(200);

    // Lock motor movement
    stepper->setAutoEnable(false);
    digitalWrite(MOTOR_ENABLE_PIN, LOW);

    // Set hard limits
    float hardLimitBuffer = abs(limitPhysicalMax - limitPhysicalMin) * 0.06;

    if (enablePreferences && preferences.getBool("motor_reversed", false)) {
      rangeLimitHardMin = limitPhysicalMax - hardLimitBuffer;
      rangeLimitHardMax = limitPhysicalMin + hardLimitBuffer;
    } else {
      rangeLimitHardMin = limitPhysicalMin + hardLimitBuffer;
      rangeLimitHardMax = limitPhysicalMax - hardLimitBuffer;
    }

    rangeLimitUserMin = rangeLimitHardMin;
    rangeLimitUserMax = rangeLimitHardMax;

    stepper->moveTo(rangeLimitHardMin);

    Serial.println("");
    Serial.print("MINIMUM RANGE LIMIT: ");
    Serial.println(rangeLimitHardMin);
    Serial.print("MAXIMUM RANGE LIMIT: ");
    Serial.println(rangeLimitHardMax);
    Serial.println("");
    Serial.println("TOTAL RANGE: ");
    Serial.println(abs(rangeLimitHardMax - rangeLimitHardMin));
    Serial.println("");
  }
}

void sensorlessHoming() {
  Serial.println("sensorless homing");
  sensorlessHomingTask();
}