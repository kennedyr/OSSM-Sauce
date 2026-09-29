#ifndef MOTOR_MOVEMENT_H
#define MOTOR_MOVEMENT_H

#include "FastAccelStepper.h"
#include "types/Direction.h"
#include "types/LoopPhase.h"
#include "types/MovementMode.h"
#include "types/StrokeCommand.h"
#include "types/Vibration.h"

#define motorDirectionPin 27
#define motorEnablePin 26
#define motorStepPin 14
#define motorStopPin 19
#define limitSwitchPin 12
#define powerSensorPin 36

extern FastAccelStepper* stepper;
extern int rangeLimitHardMin;
extern int rangeLimitHardMax;
extern int rangeLimitUserMin;
extern int rangeLimitUserMax;
extern uint32_t globalSpeedLimitHz;
extern uint32_t globalAcceleration;
extern int homingTargetPosition;
extern uint32_t homingSpeedHz;
extern LoopPhase activeLoopPhase;
extern MovementMode movementMode;
extern Vibration vibration;

void initializeMotor();
uint32_t getMoveBaseSpeedHz(StrokeCommand stroke, uint32_t moveDuration, bool useFullUserRange = false);
void processSafeAccel();
void processStroke(StrokeCommand* stroke, uint32_t elapsedTimeMs);

#endif
