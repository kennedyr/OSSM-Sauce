#pragma once

// Motor Control
#define MOTOR_DIRECTION_PIN 27
#define MOTOR_ENABLE_PIN 26
#define MOTOR_STEP_PIN 14
#define MOTOR_STOP_PIN 19
#define LIMIT_SWITCH_PIN 12
#define POWER_SENSOR_PIN 36

// RGB LED configuration
#define LED_PIN 25
#define NUM_LEDS 1
#define LED_TYPE WS2812B
#define COLOR_ORDER GRB
#define LED_BRIGHTNESS 25

// Sensorless Homing Configuration 
#define POWER_AVG_RANGE_MULTIPLIER 1.5
#define OUTLIERS_SAMPLE_SIZE 10
#define POWER_SAMPLE_SIZE 10
#define DELTA_SAMPLE_LENGTH 5000
