#include <Arduino.h>
#include "Homing.h"
#include "Configuration.h"
#include "MotorMovement.h"

float powerAvgRangeMultiplier = 1.5; // Raise to decrease, or lower to increase sensitivity of sensorless homing

namespace {
  const int outliersSampleSize = 10;
  const int powerSampleSize = 10;
  const int deltaSampleLength = 5000;

  float powerAvgRange;
  float powerEMAFast;
  float powerEMASlow;
  float powerEMASlowSmooth;
  float powerEMASlowDoubleSmooth;
  bool powerSpikeTriggered;

  float getPowerReading() {
    float sum = 0;
    for (int i = 0; i < powerSampleSize; i++)
      sum += analogRead(powerSensorPin);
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
    float deltaArray[deltaSampleLength];

    // Root mean square could be a better way to determine averages
    Serial.println("");
    Serial.println("Scanning power consumption variance...");
    Serial.println("");

    powerEMAFast = 0;
    powerEMASlow = 0;
    powerEMASlowSmooth = 0;
    powerEMASlowDoubleSmooth = 0;

    // Relax motor
    digitalWrite(motorEnablePin, HIGH);
    delay(600);
    digitalWrite(motorEnablePin, LOW);
    delay(100);

    stepper->setAcceleration(180000);
    stepper->setSpeedInUs(1900);

    // Stabilize EMA
    for (int i = 0; i < 1200; i++) {
      getPowerReading();
    }

    // Take samples
    for (int i = 0; i < deltaSampleLength; i++) {
      deltaArray[i] = getPowerReading();
    }

    // Bubble sort samples ascending
    for (int i = 0; i < deltaSampleLength - 1; i++) {
      for (int j = 0; j < deltaSampleLength - i - 1; j++) {
        if (deltaArray[j] > deltaArray[j + 1]) {
          float temp = deltaArray[j];
          deltaArray[j] = deltaArray[j + 1];
          deltaArray[j + 1] = temp;
        }
      }
    }

    // Get average of lowest 10 samples
    float outliersAvgLow = 0;
    for (int i = 0; i < outliersSampleSize; i++) {
      outliersAvgLow += deltaArray[i];
    }
    outliersAvgLow = outliersAvgLow / outliersSampleSize;

    // Get average of highest 10 samples
    float outliersAvgHigh = 0;
    for (int i = 1; i < outliersSampleSize; i++) {
      outliersAvgHigh += deltaArray[deltaSampleLength - i];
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
    digitalWrite(motorEnablePin, LOW);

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
  sensorlessHomingTask();
}