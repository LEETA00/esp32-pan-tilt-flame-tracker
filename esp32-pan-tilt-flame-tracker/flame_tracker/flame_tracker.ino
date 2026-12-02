#include <ESP32Servo.h>

// ---------- Pins ----------
const uint8_t PAN_PIN    = 18;
const uint8_t TILT_PIN   = 19;
const uint8_t BTN_A      = 32;   // increase angle
const uint8_t BTN_B      = 33;   // decrease angle
const uint8_t BTN_C      = 25;   // short: switch pan/tilt, long: auto mode on/off
const uint8_t LED_PIN    = 2;    // manual: on = tilt. auto: flashes on fire
const uint8_t BUZZER_PIN = 27;   // active buzzer
const uint8_t FLAME_LEFT_PIN  = 34;   // analog AO
const uint8_t FLAME_RIGHT_PIN = 35;   // analog AO

// ---------- Servo limits and manual speeds ----------
int PAN_MIN  = 0,  PAN_MAX  = 180;
int TILT_MIN = 30, TILT_MAX = 150;
const int  FINE_STEP  = 1;           // degrees for a tap
const int  FAST_STEP  = 4;           // degrees per repeat while holding
const unsigned long DEBOUNCE_MS   = 25;
const unsigned long HOLD_DELAY_MS = 300;
const unsigned long REPEAT_MS     = 20;
const unsigned long LONG_PRESS_MS = 1000;

// ---------- Flame tracking ----------
const bool INVERT_READING = true;    // true: the sensor reading falls when a flame is near
const int  DETECT_THRESHOLD = 800;   // flame strength (0-4095) needed to count as fire
const int  DEADBAND_PCT = 8;         // ignore tiny left/right differences
const int  TRACK_GAIN = 10;          // bigger = gentler pan steering
const int  MAX_TRACK_STEP = 3;       // max pan degrees per update
const unsigned long TRACK_INTERVAL_MS = 40;
const int  LOST_CYCLES = 15;         // updates without flame before it counts as lost
const int  PAN_DIRECTION = 1;        // set to -1 if the head pans away from the flame

// Tilt (two sensors can't see up/down, so tilt feels for the strongest signal)
const bool TILT_HILL_CLIMB = true;   // false = tilt stays where you left it
const unsigned long TILT_PROBE_MS = 200;
const int  TILT_PROBE_STEP = 1;
const int  TILT_NOISE = 40;          // ignore signal changes smaller than this

// Search when no flame is seen
const bool SEARCH_SWEEP = true;
const unsigned long SEARCH_DELAY_MS    = 2000;
const unsigned long SEARCH_INTERVAL_MS = 60;
const int  SEARCH_STEP = 1;          // pan degrees per search update
const int  TILT_SEARCH_STEP = 10;    // tilt degrees each time pan reaches an end
const bool DEBUG_SENSORS = true;     // print sensor readings twice a second

// ---------- Servos ----------
Servo panServo, tiltServo;
int panAngle  = 90;
int tiltAngle = 90;
bool tiltMode = false;     // manual mode axis: false = pan, true = tilt
bool autoMode = false;

// ---------- Button debouncing ----------
struct Btn {
  uint8_t pin;
  bool stable;
  bool lastRaw;
  unsigned long changedAt;
};
Btn btnA = {BTN_A, false, false, 0};
Btn btnB = {BTN_B, false, false, 0};
Btn btnC = {BTN_C, false, false, 0};

bool updateButton(Btn &b) {
  bool raw = (digitalRead(b.pin) == LOW);
  if (raw != b.lastRaw) {
    b.lastRaw = raw;
    b.changedAt = millis();
  }
  if (millis() - b.changedAt >= DEBOUNCE_MS) {
    b.stable = raw;
  }
  return b.stable;
}

// ---------- State ----------
int holdDir = 0;
unsigned long pressStart = 0;
unsigned long lastStep = 0;

bool flameDetected = false;
int  flameLostCount = 0;
unsigned long lastSeen = 0;
unsigned long lastTrack = 0;
unsigned long lastSearch = 0;
unsigned long lastAlarmToggle = 0;
unsigned long lastDebug = 0;
unsigned long lastTiltProbe = 0;
bool alarmOn = false;
int  searchDir = 1;
int  tiltSearchDir = 1;
int  tiltProbeDir = 1;
int  lastTotal = 0;

// ---------- Helpers ----------
void printAngles() {
  Serial.print("Mode: ");
  Serial.print(autoMode ? "AUTO" : (tiltMode ? "MANUAL-TILT" : "MANUAL-PAN"));
  Serial.print(" | Pan: ");
  Serial.print(panAngle);
  Serial.print(" | Tilt: ");
  Serial.println(tiltAngle);
}

void beep(int times) {
  for (int i = 0; i < times; i++) {
    digitalWrite(BUZZER_PIN, HIGH);
    delay(80);
    digitalWrite(BUZZER_PIN, LOW);
    delay(80);
  }
}

int signOf(int v) { return v >= 0 ? 1 : -1; }

int readOneFlame(uint8_t pin) {
  long sum = 0;
  for (int n = 0; n < 8; n++) sum += analogRead(pin);
  int avg = sum / 8;
  return INVERT_READING ? (4095 - avg) : avg;   // larger = stronger flame
}

void debugSensors(unsigned long now) {
  if (!DEBUG_SENSORS || now - lastDebug < 500) return;
  lastDebug = now;
  Serial.print("Flame L:");
  Serial.print(readOneFlame(FLAME_LEFT_PIN));
  Serial.print(" R:");
  Serial.print(readOneFlame(FLAME_RIGHT_PIN));
  Serial.print(" | ");
  Serial.println(autoMode ? (flameDetected ? "FIRE" : "searching") : "manual");
}

// ---------- Manual control ----------
void moveStep(int direction, int step) {
  if (tiltMode) {
    tiltAngle = constrain(tiltAngle + direction * step, TILT_MIN, TILT_MAX);
    tiltServo.write(tiltAngle);
  } else {
    panAngle = constrain(panAngle + direction * step, PAN_MIN, PAN_MAX);
    panServo.write(panAngle);
  }
  printAngles();
}

void toggleAxis() {
  tiltMode = !tiltMode;
  digitalWrite(LED_PIN, tiltMode ? HIGH : LOW);
  printAngles();
}

void manualControl(bool a, bool b) {
  int dir = 0;
  if (a && !b) dir = +1;
  else if (b && !a) dir = -1;

  if (dir == 0) {
    holdDir = 0;
    return;
  }

  unsigned long now = millis();

  if (dir != holdDir) {
    holdDir = dir;
    pressStart = now;
    lastStep = now;
    moveStep(dir, FINE_STEP);
    return;
  }

  if (now - pressStart >= HOLD_DELAY_MS && now - lastStep >= REPEAT_MS) {
    moveStep(dir, FAST_STEP);
    lastStep = now;
  }
}

// ---------- Auto mode ----------
void toggleAuto() {
  autoMode = !autoMode;
  holdDir = 0;
  alarmOn = false;
  flameDetected = false;
  flameLostCount = 0;
  lastSeen = millis();
  digitalWrite(BUZZER_PIN, LOW);
  digitalWrite(LED_PIN, (!autoMode && tiltMode) ? HIGH : LOW);
  beep(autoMode ? 2 : 1);
  Serial.println(autoMode ? "AUTO mode ON: tracking flames" : "MANUAL mode");
  printAngles();
}

void updateAlarm(unsigned long now) {
  if (autoMode && flameDetected) {
    if (now - lastAlarmToggle >= 150) {
      lastAlarmToggle = now;
      alarmOn = !alarmOn;
      digitalWrite(BUZZER_PIN, alarmOn ? HIGH : LOW);
      digitalWrite(LED_PIN, alarmOn ? HIGH : LOW);
    }
  } else if (alarmOn) {
    alarmOn = false;
    digitalWrite(BUZZER_PIN, LOW);
    digitalWrite(LED_PIN, (!autoMode && tiltMode) ? HIGH : LOW);
  }
}

void autoTrack(unsigned long now) {
  if (now - lastTrack < TRACK_INTERVAL_MS) return;
  lastTrack = now;

  int left  = readOneFlame(FLAME_LEFT_PIN);
  int right = readOneFlame(FLAME_RIGHT_PIN);
  int total = left + right;
  int strongest = max(left, right);
  bool seen = (strongest >= DETECT_THRESHOLD);

  if (seen) {
    if (!flameDetected) {
      lastTotal = total;                 // start tilt probing from a fresh reading
      lastTiltProbe = now;
    }
    flameDetected = true;
    flameLostCount = 0;
    lastSeen = now;

    // Pan: steer toward the stronger side
    int errX = (right - left) * 100 / total;   // -100..100, positive = flame to the right
    if (abs(errX) > DEADBAND_PCT) {
      int step = constrain(abs(errX) / TRACK_GAIN, 1, MAX_TRACK_STEP);
      panAngle = constrain(panAngle + PAN_DIRECTION * signOf(errX) * step, PAN_MIN, PAN_MAX);
      panServo.write(panAngle);
    }

    // Tilt: once pan is roughly centred, feel for the strongest signal
    if (TILT_HILL_CLIMB && abs(errX) <= DEADBAND_PCT * 2 && now - lastTiltProbe >= TILT_PROBE_MS) {
      lastTiltProbe = now;
      if (total < lastTotal - TILT_NOISE) {
        tiltProbeDir = -tiltProbeDir;    // last move made it weaker, so go back the other way
      }
      int next = tiltAngle + tiltProbeDir * TILT_PROBE_STEP;
      if (next >= TILT_MAX) { next = TILT_MAX; tiltProbeDir = -1; }
      if (next <= TILT_MIN) { next = TILT_MIN; tiltProbeDir = 1; }
      tiltAngle = next;
      tiltServo.write(tiltAngle);
      lastTotal = total;
    }
    return;
  }

  // No flame this cycle
  if (flameDetected) {
    flameLostCount++;
    if (flameLostCount >= LOST_CYCLES) {
      flameDetected = false;
      Serial.println("Flame lost");
    }
    return;                              // hold position while briefly lost
  }

  // Search: sweep pan, and step tilt at each end
  if (SEARCH_SWEEP && now - lastSeen >= SEARCH_DELAY_MS && now - lastSearch >= SEARCH_INTERVAL_MS) {
    lastSearch = now;
    panAngle += searchDir * SEARCH_STEP;
    bool atEnd = false;
    if (panAngle >= PAN_MAX) { panAngle = PAN_MAX; searchDir = -1; atEnd = true; }
    if (panAngle <= PAN_MIN) { panAngle = PAN_MIN; searchDir = 1;  atEnd = true; }
    panServo.write(panAngle);

    if (atEnd) {
      tiltAngle += tiltSearchDir * TILT_SEARCH_STEP;
      if (tiltAngle >= TILT_MAX) { tiltAngle = TILT_MAX; tiltSearchDir = -1; }
      if (tiltAngle <= TILT_MIN) { tiltAngle = TILT_MIN; tiltSearchDir = 1; }
      tiltServo.write(tiltAngle);
    }
  }
}

// ---------- Mode buttons ----------
void handleModeButtons(bool a, bool b, bool c, unsigned long now) {
  static bool cPrev = false, cLong = false;
  static unsigned long cStart = 0;
  static unsigned long abStart = 0;
  static bool abFired = false;

  // Button C: short press = switch axis (manual), long press = auto on/off
  if (c && !cPrev) { cStart = now; cLong = false; }
  if (c && !cLong && now - cStart >= LONG_PRESS_MS) {
    cLong = true;
    toggleAuto();
  }
  if (!c && cPrev && !cLong && !autoMode) {
    toggleAxis();
  }
  cPrev = c;

  // Backup: hold A and B together for 1 second = auto on/off
  if (a && b) {
    if (abStart == 0) abStart = now;
    if (!abFired && now - abStart >= LONG_PRESS_MS) {
      abFired = true;
      toggleAuto();
    }
  } else {
    abStart = 0;
    abFired = false;
  }
}

void setup() {
  Serial.begin(115200);
  pinMode(BTN_A, INPUT_PULLUP);
  pinMode(BTN_B, INPUT_PULLUP);
  pinMode(BTN_C, INPUT_PULLUP);
  pinMode(LED_PIN, OUTPUT);
  pinMode(BUZZER_PIN, OUTPUT);
  digitalWrite(LED_PIN, LOW);
  digitalWrite(BUZZER_PIN, LOW);
  pinMode(FLAME_LEFT_PIN, INPUT);
  pinMode(FLAME_RIGHT_PIN, INPUT);

  ESP32PWM::allocateTimer(0);
  ESP32PWM::allocateTimer(1);
  panServo.setPeriodHertz(50);
  tiltServo.setPeriodHertz(50);
  panServo.attach(PAN_PIN, 500, 2400);
  tiltServo.attach(TILT_PIN, 500, 2400);
  panServo.write(panAngle);
  tiltServo.write(tiltAngle);
  delay(500);

  Serial.println("Ready. A/B move, C switches axis. Hold C (or A+B) for 1 s to toggle AUTO flame tracking.");
  printAngles();
}

void loop() {
  unsigned long now = millis();
  bool a = updateButton(btnA);
  bool b = updateButton(btnB);
  bool c = updateButton(btnC);

  handleModeButtons(a, b, c, now);
  debugSensors(now);

  if (autoMode) {
    autoTrack(now);
    updateAlarm(now);
  } else {
    manualControl(a, b);
  }
}
