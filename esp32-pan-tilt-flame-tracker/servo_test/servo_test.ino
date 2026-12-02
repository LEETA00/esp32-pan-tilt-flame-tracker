#include <ESP32Servo.h>

const uint8_t SERVO_PIN = 18;   // change to 19 to test the tilt servo
Servo myServo;

void setup() {
  Serial.begin(115200);
  ESP32PWM::allocateTimer(0);
  myServo.setPeriodHertz(50);
  myServo.attach(SERVO_PIN, 500, 2400);
  Serial.println("Servo test started");
}

void loop() {
  // Left to right
  for (int angle = 0; angle <= 180; angle++) {
    myServo.write(angle);
    delay(15);
  }
  delay(500);

  // Right to left
  for (int angle = 180; angle >= 0; angle--) {
    myServo.write(angle);
    delay(15);
  }
  delay(500);
}
