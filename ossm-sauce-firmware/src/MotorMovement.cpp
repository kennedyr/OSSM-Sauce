#include <Arduino.h>

#include "types/defines.h"
#include "types/Direction.h"

#include "Configuration.h"
#include "MotorMovement.h"

FastAccelStepperEngine engine = FastAccelStepperEngine();
FastAccelStepper* stepper = NULL;

int rangeLimitHardMin;
int rangeLimitHardMax;

int rangeLimitUserMin;
int rangeLimitUserMax;

uint32_t globalSpeedLimitHz = 20000;
uint32_t globalAcceleration = 20000;
bool applyAcceleration;

MovementMode movementMode;

LoopPhase activeLoopPhase;

int32_t previousStrokePosition;
Direction movementDirection;

int homingTargetPosition;
uint32_t homingSpeedHz = 1000;

Vibration vibration;

void initializeMotor() {
  Serial.println("initialize Motor");
  engine.init();
  stepper = engine.stepperConnectToPin(MOTOR_STEP_PIN);

  Serial.println("stepper=" + String((unsigned int)stepper));
  Serial.println("engine=" + String((unsigned int)&engine));

  if (stepper) {
    stepper->setDirectionPin(MOTOR_DIRECTION_PIN);
    stepper->setEnablePin(MOTOR_ENABLE_PIN);
  } else {
    Serial.println("Stepper Not initialized!");
    delay(1000);
  }

  Serial.println("    F_CPU=" + String(F_CPU) + " Hz");
  Serial.println("    TICKS_PER_S=" + String(TICKS_PER_S));
}

double exponentEasing(double weight, EaseType easing, int exponent) {
  switch (easing) {
    case EaseType::EASE_IN:
      return pow(weight, exponent);
    case EaseType::EASE_OUT:
      return pow(weight - 1, exponent);
    case EaseType::EASE_IN_OUT:
      return pow((1 - abs(2 * weight - 1)), exponent);
    case EaseType::EASE_OUT_IN:
      return pow((1 - abs(2 * weight - 1)) - 1, exponent);
    default:
      return 0;
  }
}

double interpolate(double weight, TransType transType, EaseType easeType) {
  switch (transType) {
    case TransType::TRANS_LINEAR:
      return 1;

    case TransType::TRANS_SINE:
      switch (easeType) {
        case EaseType::EASE_IN:
          return 1 - cos(weight * PI * 0.5);
        case EaseType::EASE_OUT:
          return 1 - sin(weight * PI * 0.5);
        case EaseType::EASE_IN_OUT:
          return 1 - cos((1 - abs(2 * weight - 1)) * PI * 0.5);
        case EaseType::EASE_OUT_IN:
          return 1 - sin((1 - abs(2 * weight - 1)) * PI * 0.5);
      }

    case TransType::TRANS_CIRC:
      switch (easeType) {
        case EaseType::EASE_IN:
          return 1 - sqrt(1 - pow(weight, 2));
        case EaseType::EASE_OUT:
          return 1 - sqrt(1 - pow(weight - 1, 2));
        case EaseType::EASE_IN_OUT:
          return 1 - sqrt(1 - pow((1 - abs(2 * weight - 1)), 2));
        case EaseType::EASE_OUT_IN:
          return 1 - sqrt(1 - pow((1 - abs(2 * weight - 1)) - 1, 2));
      }

    case TransType::TRANS_EXPO:
      switch (easeType) {
        case EaseType::EASE_IN:
          return pow(2, 10 * (weight - 1));
        case EaseType::EASE_OUT:
          return pow(2, -10 * weight);
        case EaseType::EASE_IN_OUT:
          return pow(2, 10 * ((1 - abs(2 * weight - 1)) - 1));
        case EaseType::EASE_OUT_IN:
          return pow(2, -10 * (1 - abs(2 * weight - 1)));
      }

    case TransType::TRANS_QUAD:
      return exponentEasing(weight, easeType, 2);
    case TransType::TRANS_CUBIC:
      return abs(exponentEasing(weight, easeType, 3));
    case TransType::TRANS_QUART:
      return exponentEasing(weight, easeType, 4);
    case TransType::TRANS_QUINT:
      return abs(exponentEasing(weight, easeType, 5));

    default:
      return 0;
  }
}

// Amplify base move speed to match traversal time with linear move
uint32_t getMoveBaseSpeedHz(StrokeCommand stroke, uint32_t moveDuration, bool useFullUserRange) {
  int moveDelta;
  if (useFullUserRange)
    moveDelta = rangeLimitUserMax - rangeLimitUserMin;
  else
    moveDelta = stroke.targetPosition - stepper->getCurrentPosition();
  float linearMoveSpeed = abs(moveDelta) / (moveDuration * 0.001);
  switch (stroke.transType) {
    case TRANS_SINE:
      return round(linearMoveSpeed * 2.73);
    case TRANS_CIRC:
      return round(linearMoveSpeed * 4.46);
    case TRANS_EXPO:
      return round(linearMoveSpeed * 6.9);
    case TRANS_QUAD:
      return round(linearMoveSpeed * 2.98);
    case TRANS_CUBIC:
      return round(linearMoveSpeed * 3.9);
    case TRANS_QUART:
      return round(linearMoveSpeed * 4.85);
    case TRANS_QUINT:
      return round(linearMoveSpeed * 5.79);
    default:
      return round(linearMoveSpeed);
  }
}

void processSafeAccel() {
  int32_t currentPosition = stepper->getCurrentPosition();
  if (currentPosition < previousStrokePosition) {
    if (movementDirection == Direction::OUT)
      applyAcceleration = true;
    movementDirection = Direction::IN;
  } else if (currentPosition > previousStrokePosition) {
    if (movementDirection == IN)
      applyAcceleration = true;
    movementDirection = Direction::OUT;
  }
  previousStrokePosition = currentPosition;
  if (applyAcceleration) {
    applyAcceleration = false;
    if (stepper->getAcceleration() == globalAcceleration)
      return;
    stepper->forceStop();
    stepper->setAcceleration(globalAcceleration);
    stepper->applySpeedAcceleration();
  }
}

void processStroke(StrokeCommand* stroke, uint32_t elapsedTimeMs) {
  double percentage = elapsedTimeMs * stroke->durationReciprocal;
  double accelerationCurve = interpolate(percentage, stroke->transType, stroke->easeType);
  uint32_t moveSpeedHz = round(stroke->baseSpeedHz * max(accelerationCurve, 0.01));
  stepper->setSpeedInHz(min(moveSpeedHz, globalSpeedLimitHz));
  stepper->moveTo(stroke->targetPosition);
  processSafeAccel();
}
