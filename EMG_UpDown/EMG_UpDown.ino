/*
  EMG_UpDown | Arduino Leonardo | only 2 channels
  A1 = biceps     -> mouse UP   (keep squeezing = keep moving, relax = stop)
  A2 = trapezius  -> mouse DOWN
  Inputs: TP6 smoothed envelopes only (0-5 V). Never plug electrodes into the board.

  Serial Monitor 115200 (keep it open):
    C = calibrate (D2 must be OPEN)
    V = show / hide live values
    X = stop and clear calibration
  Mouse ON  : after calibration, wire D2 to GND.
  Mouse OFF : unplug D2 from GND, send X, or close Serial Monitor.
*/
#include <Mouse.h>

const byte UP_PIN = A1;
const byte DOWN_PIN = A2;
const byte ENABLE_PIN = 2;

// threshold = rest + ALPHA * (active - rest)
const float ALPHA_UP   = 0.15f;   // A1. False triggers -> bigger. Hard to trigger -> smaller.
const float ALPHA_DOWN = 0.25f;   // A2
const int   MIN_SPAN   = 5;       // active must be at least this many counts above rest
const int   TRIALS     = 3;       // squeezes per muscle during calibration

const unsigned long ON_MS   = 40; // above threshold this long -> start moving
const unsigned long OFF_MS  = 80; // below threshold this long -> stop
const unsigned long STEP_MS = 10; // one mouse step every 10 ms
const int MIN_STEP = 1;           // pixels per step just above threshold
const int MAX_STEP = 6;           // pixels per step at full squeeze

float restUp, activeUp, tUp;
float restDown, activeDown, tDown;
bool calibrated = false;
bool live = false;
bool showValues = false;
bool greeted = false;

int upVal, downVal;
int moving = 0;      // 0 = stopped, 1 = up, 2 = down
int candidate = 0;
unsigned long candidateAt = 0, lastStep = 0, lastPrint = 0, lastSample = 0;

void countdown() {
  for (int i = 3; i > 0; i--) {
    Serial.println(i);
    delay(1000);
  }
}

void measureRest() {
  Serial.println(F("Relax BOTH muscles for 5 s"));
  countdown();
  Serial.println(F("RELAX..."));
  long sumUp = 0, sumDown = 0;
  for (int i = 0; i < 250; i++) {          // 250 x 20 ms = 5 s
    sumUp += analogRead(UP_PIN);
    sumDown += analogRead(DOWN_PIN);
    delay(20);
  }
  restUp = sumUp / 250.0;
  restDown = sumDown / 250.0;
}

float measureActive(byte pin, const __FlashStringHelper* name) {
  float peaks[TRIALS];
  for (int t = 0; t < TRIALS; t++) {
    Serial.print(name);
    Serial.print(F("  trial "));
    Serial.print(t + 1);
    Serial.print('/');
    Serial.println(TRIALS);
    countdown();
    Serial.println(F("GO! squeeze 2 s"));
    digitalWrite(LED_BUILTIN, HIGH);
    float peak = 0;
    for (int b = 0; b < 20; b++) {         // 20 blocks x 100 ms = 2 s
      long sum = 0;
      for (int k = 0; k < 50; k++) {
        sum += analogRead(pin);
        delay(2);
      }
      float mean = sum / 50.0;             // 100 ms average, not a single spike
      if (mean > peak) peak = mean;
    }
    digitalWrite(LED_BUILTIN, LOW);
    Serial.print(F("RELAX  peak="));
    Serial.println(peak);
    peaks[t] = peak;
    delay(2000);
  }
  // sort and take the middle one (median)
  for (int i = 0; i < TRIALS; i++)
    for (int j = i + 1; j < TRIALS; j++)
      if (peaks[j] < peaks[i]) { float tmp = peaks[i]; peaks[i] = peaks[j]; peaks[j] = tmp; }
  return peaks[TRIALS / 2];
}

void calibrate() {
  calibrated = false;
  moving = candidate = 0;
  measureRest();
  activeUp = measureActive(UP_PIN, F("A1 BICEPS (UP)"));
  activeDown = measureActive(DOWN_PIN, F("A2 TRAPEZIUS (DOWN)"));

  Serial.print(F("A1 rest=")); Serial.print(restUp);
  Serial.print(F(" active=")); Serial.println(activeUp);
  Serial.print(F("A2 rest=")); Serial.print(restDown);
  Serial.print(F(" active=")); Serial.println(activeDown);

  if (activeUp < restUp + MIN_SPAN || activeDown < restDown + MIN_SPAN) {
    Serial.println(F("WEAK signal. Check electrodes / TP6 wiring, then send C again."));
    return;
  }
  tUp = restUp + ALPHA_UP * (activeUp - restUp);
  tDown = restDown + ALPHA_DOWN * (activeDown - restDown);
  Serial.print(F("T_up=")); Serial.print(tUp);
  Serial.print(F("  T_down=")); Serial.println(tDown);
  calibrated = true;
  live = false;
  Serial.println(F("DONE. TEST mode (mouse off). Wire D2 to GND for LIVE."));
}

float strength(int v, float t, float a) {
  float s = (v - t) / (a - t);
  return constrain(s, 0.0f, 1.0f);
}

void stopAll(const __FlashStringHelper* msg) {
  calibrated = false;
  live = false;
  moving = candidate = 0;
  Serial.println(msg);
}

void setup() {
  pinMode(ENABLE_PIN, INPUT_PULLUP);
  pinMode(LED_BUILTIN, OUTPUT);
  Serial.begin(115200);
  Mouse.begin();
}

void loop() {
  // Serial Monitor closed -> no mouse output
  if (!Serial.dtr()) {
    live = false;
    moving = candidate = 0;
    greeted = false;
    return;
  }
  if (!greeted) {
    greeted = true;
    Serial.println(F("EMG_UpDown: A1 = UP, A2 = DOWN. Keep D2 open and send C."));
  }

  if (Serial.available()) {
    char c = Serial.read();
    if (c == 'x' || c == 'X') stopAll(F("STOP. Send C to calibrate."));
    if (c == 'v' || c == 'V') showValues = !showValues;
    if (c == 'c' || c == 'C') {
      if (digitalRead(ENABLE_PIN) == LOW) Serial.println(F("Unplug D2 from GND first, then send C."));
      else calibrate();
    }
  }
  if (!calibrated) return;

  unsigned long now = millis();
  if (now - lastSample < 2) return;        // about 500 samples per second
  lastSample = now;
  upVal = analogRead(UP_PIN);
  downVal = analogRead(DOWN_PIN);
  if (upVal >= 1023 || downVal >= 1023) {
    stopAll(F("CLIP: input reached 5 V. Check gain. Send C again."));
    return;
  }

  // D2 to GND = LIVE, D2 open = TEST
  bool d2 = digitalRead(ENABLE_PIN) == LOW;
  if (d2 != live) {
    live = d2;
    moving = candidate = 0;
    Serial.println(live ? F("LIVE (mouse on)") : F("TEST (mouse off)"));
  }

  // Which muscle wins right now?
  bool upOn = upVal >= tUp;
  bool downOn = downVal >= tDown;
  int want = 0;
  if (upOn && downOn) {
    // both above threshold (crosstalk): the one squeezed harder wins
    float sUp = (upVal - restUp) / (activeUp - restUp);
    float sDown = (downVal - restDown) / (activeDown - restDown);
    want = (sUp >= sDown) ? 1 : 2;
  } else if (upOn) {
    want = 1;
  } else if (downOn) {
    want = 2;
  }

  // Change direction only after it has been steady for ON_MS / OFF_MS
  if (want != candidate) {
    candidate = want;
    candidateAt = now;
  }
  if (candidate != moving) {
    unsigned long need = (candidate == 0) ? OFF_MS : ON_MS;
    if (now - candidateAt >= need) {
      moving = candidate;
      if (moving == 1) Serial.println(F("UP"));
      if (moving == 2) Serial.println(F("DOWN"));
      if (moving == 0) Serial.println(F("STOP"));
    }
  }

  // Keep moving while the muscle stays above threshold
  if (moving != 0 && now - lastStep >= STEP_MS) {
    lastStep = now;
    bool stillOn = (moving == 1) ? upOn : downOn;
    if (stillOn) {
      float s = (moving == 1) ? strength(upVal, tUp, activeUp)
                              : strength(downVal, tDown, activeDown);
      int step = MIN_STEP + (int)(s * (MAX_STEP - MIN_STEP) + 0.5f);
      int dy = (moving == 1) ? -step : step;   // negative = up on screen
      if (live) Mouse.move(0, dy, 0);
    }
  }

  // V: live values every 100 ms
  if (showValues && now - lastPrint >= 100) {
    lastPrint = now;
    Serial.print(F("A1=")); Serial.print(upVal);
    Serial.print(F("/T")); Serial.print((int)tUp);
    Serial.print(F("  A2=")); Serial.print(downVal);
    Serial.print(F("/T")); Serial.print((int)tDown);
    Serial.print(moving == 1 ? F("  UP") : moving == 2 ? F("  DOWN") : F("  --"));
    Serial.println(live ? F("  LIVE") : F("  TEST"));
  }
}
