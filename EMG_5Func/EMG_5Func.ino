/*
  EMG_5Func | Arduino Leonardo | 3 channels -> 5 mouse actions
  Based on EMG_UpDown (5 s rest + 3 trials per gesture, D2 -> GND = LIVE)
  5-gesture calibration (3 trials each):
    1) A0 forearm        -> CLICK (short squeeze, one click per squeeze)
    2) A1 biceps         -> UP    (hold = keep moving, relax = stop)
    3) A2 trapezius      -> DOWN
    4) A0 + A1 together  -> LEFT  (measured combo threshold, anti-crosstalk)
    5) A1 + A2 together  -> RIGHT (measured combo threshold, anti-crosstalk)
  Inputs: TP6 smoothed envelopes only (0-5 V). Never plug electrodes into the board.

  Serial Monitor 115200 (keep it open; closing it stops the mouse):
    C = calibrate all 5 gestures (D2 must be OPEN)
    V = show / hide live values (works before & after calibration)
    1 / 2 / 3 / 4 = cursor speed (0.5x / 1.0x default / 1.5x / 2.0x)
    X = stop and clear calibration
  Mouse ON  : after calibration, wire D2 to GND.
  Mouse OFF : unplug D2 from GND, send X, or close Serial Monitor.
*/
#include <Mouse.h>

const byte PINS[3] = {A0, A1, A2};
const byte ENABLE_PIN = 2;

// Single-muscle threshold: T = rest + ALPHA * (active - rest)
// False triggers -> bigger. Hard to trigger -> smaller.
const float ALPHA[3]    = {0.25f, 0.15f, 0.25f}; // A0, A1, A2
// Combo threshold fraction on measured 1+2 (LEFT) and 2+3 (RIGHT) peaks:
// Too easy to misfire LEFT/RIGHT -> bigger (e.g. 0.45). Too hard -> smaller (e.g. 0.30).
const float COMBO_ALPHA = 0.35f;

const int MIN_SPAN = 5;               // active must be at least this many counts above rest
const int TRIALS   = 3;               // 3 trials for each of the 5 gestures

const unsigned long ON_MS         = 60;  // steady time to start UP / DOWN / LEFT / RIGHT
const unsigned long OFF_MS        = 80;  // steady drop time to stop moving
const unsigned long RELAX_MS      = 100; // all relaxed time after CLICK / LEFT / RIGHT
const unsigned long CLICK_MIN_MS  = 50;  // minimum A0 squeeze to count as click
const unsigned long CLICK_WAIT_MS = 200; // wait for A1 to join LEFT before firing click
const unsigned long STEP_MS       = 10;  // one mouse step every 10 ms
const int MIN_STEP = 1;                  // pixels per step just above threshold
const int MAX_STEP = 6;                  // pixels per step at full squeeze

const byte M_NONE  = 0b000;
const byte M_CLICK = 0b100;
const byte M_UP    = 0b010;
const byte M_DOWN  = 0b001;
const byte M_LEFT  = 0b110;
const byte M_RIGHT = 0b011;
const byte M_INVAL = 0b111;

enum Action { ACT_NONE, ACT_CLICK_WAIT, ACT_UP, ACT_DOWN, ACT_LEFT, ACT_RIGHT, ACT_WAIT_RELAX };
Action act = ACT_NONE;

float restVal[3], activeVal[3], thresh[3];
float leftActive[2], leftT[2];        // index 0 = A0, index 1 = A1
float rightActive[2], rightT[2];      // index 0 = A1, index 1 = A2
float leak[3][3];                     // leak[gesture][ch]: median crosstalk during single gesture

bool calibrated = false;
bool live = false;
bool showValues = false;
bool greeted = false;

// 10-sample (~20 ms) moving average per channel to smooth brief ADC spikes
const byte AVG_N = 10;
int ring[3][AVG_N];
long ringSum[3] = {0, 0, 0};
byte ringIdx = 0;
int val[3] = {0, 0, 0};

byte candidate = M_NONE;
unsigned long candidateAt = 0, clickStart = 0, leaveAt = 0, relaxAt = 0;
unsigned long lastSample = 0, lastStep = 0, lastPrint = 0;
bool clickHeld = false;
float speedMul = 1.0f;
float carry = 0.0f;

void resetFilter() {
  for (byte i = 0; i < 3; i++) {
    int v = analogRead(PINS[i]);
    ringSum[i] = (long)v * AVG_N;
    for (byte k = 0; k < AVG_N; k++) ring[i][k] = v;
    val[i] = v;
  }
  ringIdx = 0;
}

void updateReadings() {
  for (byte i = 0; i < 3; i++) {
    int raw = analogRead(PINS[i]);
    ringSum[i] -= ring[i][ringIdx];
    ring[i][ringIdx] = raw;
    ringSum[i] += raw;
    val[i] = (int)((ringSum[i] + AVG_N / 2) / AVG_N);
  }
  if (++ringIdx >= AVG_N) ringIdx = 0;
}

float medianOf(float a[], int n) {
  for (int i = 0; i < n; i++)
    for (int j = i + 1; j < n; j++)
      if (a[j] < a[i]) { float tmp = a[i]; a[i] = a[j]; a[j] = tmp; }
  return a[n / 2];
}

void countdown() {
  for (int i = 3; i > 0; i--) {
    Serial.println(i);
    delay(1000);
  }
}

void measureRest() {
  Serial.println(F("[0/5] Relax ALL 3 muscles for 5 s"));
  countdown();
  Serial.println(F("RELAX..."));
  long sum[3] = {0, 0, 0};
  for (int k = 0; k < 250; k++) {          // 250 x 20 ms = 5 s
    for (byte i = 0; i < 3; i++) sum[i] += analogRead(PINS[i]);
    delay(20);
  }
  for (byte i = 0; i < 3; i++) restVal[i] = sum[i] / 250.0f;
}

// Measure one isolated muscle (ch = 0, 1, or 2) and record crosstalk on the other two
void measureSingle(byte ch, const __FlashStringHelper* name) {
  float peaks[3][TRIALS];
  for (int t = 0; t < TRIALS; t++) {
    Serial.print(name);
    Serial.print(F("  trial "));
    Serial.print(t + 1);
    Serial.print('/');
    Serial.println(TRIALS);
    countdown();
    Serial.println(F("GO! squeeze 2 s"));
    digitalWrite(LED_BUILTIN, HIGH);
    float bestMain = -1.0f;
    float atBest[3] = {0, 0, 0};
    for (int b = 0; b < 20; b++) {         // 20 blocks x 100 ms = 2 s
      long s[3] = {0, 0, 0};
      for (int k = 0; k < 50; k++) {
        for (byte i = 0; i < 3; i++) s[i] += analogRead(PINS[i]);
        delay(2);
      }
      float m[3] = {s[0] / 50.0f, s[1] / 50.0f, s[2] / 50.0f};
      if (m[ch] > bestMain) {
        bestMain = m[ch];
        for (byte i = 0; i < 3; i++) atBest[i] = m[i];
      }
    }
    digitalWrite(LED_BUILTIN, LOW);
    Serial.print(F("RELAX  peak=")); Serial.println(bestMain);
    for (byte i = 0; i < 3; i++) peaks[i][t] = atBest[i];
    delay(1500);
  }
  activeVal[ch] = medianOf(peaks[ch], TRIALS);
  for (byte i = 0; i < 3; i++) leak[ch][i] = medianOf(peaks[i], TRIALS);
}

// Measure a two-muscle combo (chA + chB) simultaneously
void measureCombo(byte chA, byte chB, const __FlashStringHelper* name, float outPeak[2]) {
  float pA[TRIALS], pB[TRIALS];
  float spanA = max(activeVal[chA] - restVal[chA], 1.0f);
  float spanB = max(activeVal[chB] - restVal[chB], 1.0f);

  for (int t = 0; t < TRIALS; t++) {
    Serial.print(name);
    Serial.print(F("  trial "));
    Serial.print(t + 1);
    Serial.print('/');
    Serial.println(TRIALS);
    countdown();
    Serial.println(F("GO! squeeze BOTH 2 s"));
    digitalWrite(LED_BUILTIN, HIGH);
    float bestJoint = -999.0f;
    float bestA = 0.0f, bestB = 0.0f;
    for (int b = 0; b < 20; b++) {         // 20 blocks x 100 ms = 2 s
      long sA = 0, sB = 0;
      for (int k = 0; k < 50; k++) {
        sA += analogRead(PINS[chA]);
        sB += analogRead(PINS[chB]);
        delay(2);
      }
      float mA = sA / 50.0f;
      float mB = sB / 50.0f;
      // Pick the 100 ms block where BOTH muscles are strongest together
      float joint = min((mA - restVal[chA]) / spanA, (mB - restVal[chB]) / spanB);
      if (joint > bestJoint) {
        bestJoint = joint;
        bestA = mA;
        bestB = mB;
      }
    }
    digitalWrite(LED_BUILTIN, LOW);
    Serial.print(F("RELAX  peaks=(")); Serial.print(bestA);
    Serial.print(','); Serial.print(bestB); Serial.println(')');
    pA[t] = bestA;
    pB[t] = bestB;
    delay(1500);
  }
  outPeak[0] = medianOf(pA, TRIALS);
  outPeak[1] = medianOf(pB, TRIALS);
}

// Compute a combo threshold using measured combo peak AND crosstalk guard
float calcComboThreshold(byte ch, float comboPeak, float crosstalkPeak) {
  float tBase = restVal[ch] + COMBO_ALPHA * (comboPeak - restVal[ch]);
  float tGuard = tBase;
  if (comboPeak > crosstalkPeak + 4.0f) {
    float mid = 0.5f * (crosstalkPeak + comboPeak);
    if (mid > tGuard) tGuard = mid;
  }
  float tCap = restVal[ch] + 0.60f * (comboPeak - restVal[ch]);
  if (tGuard > tCap) tGuard = tCap;
  if (tGuard < thresh[ch]) tGuard = thresh[ch];
  return tGuard;
}

void calibrate() {
  calibrated = false;
  live = false;
  act = ACT_NONE;
  candidate = M_NONE;
  carry = 0.0f;

  measureRest();
  measureSingle(0, F("[1/5] 1: A0 FOREARM (CLICK)"));
  measureSingle(1, F("[2/5] 2: A1 BICEPS (UP)"));
  measureSingle(2, F("[3/5] 3: A2 TRAPEZIUS (DOWN)"));
  measureCombo(0, 1, F("[4/5] 1+2: A0+A1 TOGETHER (LEFT)"), leftActive);
  measureCombo(1, 2, F("[5/5] 2+3: A1+A2 TOGETHER (RIGHT)"), rightActive);

  bool ok = true;
  for (byte i = 0; i < 3; i++) {
    thresh[i] = restVal[i] + ALPHA[i] * (activeVal[i] - restVal[i]);
    Serial.print(i + 1); Serial.print(F(") A")); Serial.print(i);
    Serial.print(F(" rest="));   Serial.print(restVal[i]);
    Serial.print(F(" active=")); Serial.print(activeVal[i]);
    Serial.print(F(" T="));      Serial.println(thresh[i]);
    if (activeVal[i] < restVal[i] + MIN_SPAN) ok = false;
  }

  leftT[0]  = calcComboThreshold(0, leftActive[0],  leak[1][0]);
  leftT[1]  = calcComboThreshold(1, leftActive[1],  leak[0][1]);
  rightT[0] = calcComboThreshold(1, rightActive[0], leak[2][1]);
  rightT[1] = calcComboThreshold(2, rightActive[1], leak[1][2]);

  Serial.print(F("4) LEFT  1+2 peak=(")); Serial.print(leftActive[0]);
  Serial.print(','); Serial.print(leftActive[1]);
  Serial.print(F(") leftT=(")); Serial.print(leftT[0]);
  Serial.print(','); Serial.print(leftT[1]); Serial.println(')');

  Serial.print(F("5) RIGHT 2+3 peak=(")); Serial.print(rightActive[0]);
  Serial.print(','); Serial.print(rightActive[1]);
  Serial.print(F(") rightT=(")); Serial.print(rightT[0]);
  Serial.print(','); Serial.print(rightT[1]); Serial.println(')');

  if (leftActive[0] < restVal[0] + MIN_SPAN || leftActive[1] < restVal[1] + MIN_SPAN) {
    Serial.println(F("WEAK signal on 4) LEFT (A0+A1)."));
    ok = false;
  }
  if (rightActive[0] < restVal[1] + MIN_SPAN || rightActive[1] < restVal[2] + MIN_SPAN) {
    Serial.println(F("WEAK signal on 5) RIGHT (A1+A2)."));
    ok = false;
  }

  if (!ok) {
    Serial.println(F("Calibration failed (weak signal). Check electrodes/TP6, then send C again."));
    return;
  }

  resetFilter();
  calibrated = true;
  act = ACT_WAIT_RELAX;
  relaxAt = millis();
  Serial.println(F("DONE. TEST mode (mouse off). Wire D2 to GND for LIVE."));
}

float normLevel(byte i) {
  float span = activeVal[i] - restVal[i];
  if (span < 1.0f) span = 1.0f;
  return (val[i] - restVal[i]) / span;
}

float strengthRange(int v, float t, float a) {
  float span = a - t;
  if (span < 1.0f) span = 1.0f;
  return constrain((v - t) / span, 0.0f, 1.0f);
}

byte strongerOfTwo(byte a, byte b) {
  return (normLevel(a) >= normLevel(b)) ? (4 >> a) : (4 >> b);
}

byte strongestOfThree() {
  byte best = 0;
  float bestVal = normLevel(0);
  for (byte i = 1; i < 3; i++) {
    float v = normLevel(i);
    if (v > bestVal) { bestVal = v; best = i; }
  }
  return (4 >> best);
}

byte resolveMask(byte rawOn) {
  if (rawOn == M_NONE || rawOn == M_CLICK || rawOn == M_UP || rawOn == M_DOWN) {
    return rawOn;
  }
  bool isLeft  = (val[0] >= leftT[0]  && val[1] >= leftT[1]);
  bool isRight = (val[1] >= rightT[0] && val[2] >= rightT[1]);

  if (rawOn == M_LEFT) {
    if (act == ACT_LEFT) return M_LEFT; // already moving LEFT -> keep with normal T
    return isLeft ? M_LEFT : strongerOfTwo(0, 1);
  }
  if (rawOn == M_RIGHT) {
    if (act == ACT_RIGHT) return M_RIGHT;
    return isRight ? M_RIGHT : strongerOfTwo(1, 2);
  }
  if (rawOn == M_INVAL) { // 0b111: all 3 above single T
    if (act == ACT_LEFT  && val[2] < rightT[1]) return M_LEFT;
    if (act == ACT_RIGHT && val[0] < leftT[0])  return M_RIGHT;
    if (isLeft && isRight) return M_INVAL;
    if (isLeft)  return M_LEFT;
    if (isRight) return M_RIGHT;
    if (val[0] >= leftT[0] && val[2] >= rightT[1]) return M_INVAL;
    return strongestOfThree();
  }
  // 0b101: A0 + A2
  if (val[0] >= leftT[0] && val[2] >= rightT[1]) return M_INVAL;
  return strongerOfTwo(0, 2);
}

void fireClick(unsigned long now) {
  if (live && digitalRead(ENABLE_PIN) == LOW) Mouse.click(MOUSE_LEFT);
  Serial.println(F("CLICK"));
  act = ACT_WAIT_RELAX;
  relaxAt = now;
  candidate = M_NONE;
}

void enterRelax(unsigned long now, const __FlashStringHelper* msg) {
  if (msg) Serial.println(msg);
  act = ACT_WAIT_RELAX;
  relaxAt = now;
  candidate = M_NONE;
  carry = 0.0f;
}

void startMove(byte m, unsigned long now) {
  carry = 0.0f;
  leaveAt = now;
  candidate = m;
  if (m == M_UP)    { act = ACT_UP;    Serial.println(F("UP")); }
  if (m == M_DOWN)  { act = ACT_DOWN;  Serial.println(F("DOWN")); }
  if (m == M_LEFT)  { act = ACT_LEFT;  Serial.println(F("LEFT")); }
  if (m == M_RIGHT) { act = ACT_RIGHT; Serial.println(F("RIGHT")); }
}

byte currentMoveMask() {
  if (act == ACT_UP)    return M_UP;
  if (act == ACT_DOWN)  return M_DOWN;
  if (act == ACT_LEFT)  return M_LEFT;
  if (act == ACT_RIGHT) return M_RIGHT;
  return M_NONE;
}

void stepCursor() {
  float s = 0.0f;
  if (act == ACT_UP)    s = strengthRange(val[1], thresh[1], activeVal[1]);
  if (act == ACT_DOWN)  s = strengthRange(val[2], thresh[2], activeVal[2]);
  if (act == ACT_LEFT)  s = 0.5f * (strengthRange(val[0], thresh[0], leftActive[0])
                                  + strengthRange(val[1], thresh[1], leftActive[1]));
  if (act == ACT_RIGHT) s = 0.5f * (strengthRange(val[1], thresh[1], rightActive[0])
                                  + strengthRange(val[2], thresh[2], rightActive[1]));

  carry += (MIN_STEP + s * (MAX_STEP - MIN_STEP)) * speedMul;
  int step = (int)carry;
  carry -= step;
  if (step <= 0) return;

  int dx = (act == ACT_LEFT) ? -step : (act == ACT_RIGHT ? step : 0);
  int dy = (act == ACT_UP)   ? -step : (act == ACT_DOWN  ? step : 0);
  if (live && digitalRead(ENABLE_PIN) == LOW) Mouse.move(dx, dy, 0);
}

void stopAll(const __FlashStringHelper* msg) {
  calibrated = false;
  live = false;
  act = ACT_NONE;
  candidate = M_NONE;
  carry = 0.0f;
  Serial.println(msg);
}

void printActionName() {
  switch (act) {
    case ACT_NONE:       Serial.print(F("READY")); break;
    case ACT_CLICK_WAIT: Serial.print(F("CLK? ")); break;
    case ACT_UP:         Serial.print(F("UP   ")); break;
    case ACT_DOWN:       Serial.print(F("DOWN ")); break;
    case ACT_LEFT:       Serial.print(F("LEFT ")); break;
    case ACT_RIGHT:      Serial.print(F("RIGHT")); break;
    case ACT_WAIT_RELAX: Serial.print(F("RELAX")); break;
  }
}

void setup() {
  pinMode(ENABLE_PIN, INPUT_PULLUP);
  pinMode(LED_BUILTIN, OUTPUT);
  Serial.begin(115200);
  Mouse.begin();
  resetFilter();
}

void loop() {
  if (!Serial.dtr()) {
    live = false;
    act = ACT_NONE;
    candidate = M_NONE;
    greeted = false;
    return;
  }
  if (!greeted) {
    greeted = true;
    Serial.println(F("EMG_5Func: 1=A0(CLK) 2=A1(UP) 3=A2(DN) 1+2=LEFT 2+3=RIGHT"));
    Serial.println(F("Keep D2 open and send C to calibrate (5 gestures x 3). Wire D2 to GND for LIVE."));
  }

  unsigned long now = millis();

  if (Serial.available()) {
    char c = Serial.read();
    if (c == 'x' || c == 'X') stopAll(F("STOP. Send C to calibrate."));
    else if (c == 'v' || c == 'V') showValues = !showValues;
    else if (c >= '1' && c <= '4') {
      speedMul = (c - '0') * 0.5f;
      Serial.print(F("Speed = ")); Serial.print(speedMul); Serial.println('x');
    }
    else if (c == 'c' || c == 'C') {
      if (digitalRead(ENABLE_PIN) == LOW) Serial.println(F("Unplug D2 from GND first, then send C."));
      else calibrate();
    }
  }

  if (now - lastSample < 2) return;        // ~500 Hz sampling
  lastSample = now;
  updateReadings();

  // Diagnostics work even before calibration
  if (showValues && now - lastPrint >= 100) {
    lastPrint = now;
    if (!calibrated) {
      Serial.print(F("RAW  A0=")); Serial.print(val[0]);
      Serial.print(F("  A1="));    Serial.print(val[1]);
      Serial.print(F("  A2="));    Serial.println(val[2]);
    } else {
      Serial.print(F("A0=")); Serial.print(val[0]); Serial.print('/'); Serial.print((int)thresh[0]);
      Serial.print(F("  A1=")); Serial.print(val[1]); Serial.print('/'); Serial.print((int)thresh[1]);
      Serial.print(F("  A2=")); Serial.print(val[2]); Serial.print('/'); Serial.print((int)thresh[2]);
      Serial.print(F("  "));
      printActionName();
      Serial.println(live ? F("  LIVE") : F("  TEST"));
    }
  }

  if (!calibrated) return;

  for (byte i = 0; i < 3; i++) {
    if (val[i] >= 1023) {
      Serial.print(F("CLIP A")); Serial.println(i);
      stopAll(F("Check gain, then send C again."));
      return;
    }
  }

  // D2 to GND = LIVE, D2 open = TEST (same as EMG_UpDown)
  bool d2 = digitalRead(ENABLE_PIN) == LOW;
  if (d2 != live) {
    live = d2;
    enterRelax(now, live ? F("LIVE (mouse on)") : F("TEST (mouse off)"));
  }

  byte rawOn = (val[0] >= thresh[0] ? 4 : 0)
             | (val[1] >= thresh[1] ? 2 : 0)
             | (val[2] >= thresh[2] ? 1 : 0);
  byte want = resolveMask(rawOn);

  if (act == ACT_WAIT_RELAX) {
    if (rawOn != M_NONE) relaxAt = now;
    else if (now - relaxAt >= RELAX_MS) {
      act = ACT_NONE;
      candidate = M_NONE;
      Serial.println(F("READY"));
    }
    return;
  }

  if (act == ACT_CLICK_WAIT) {
    if (want == M_INVAL) { enterRelax(now, F("INVALID")); return; }
    if (want == M_LEFT) {
      act = ACT_NONE;
      candidate = M_LEFT;
      candidateAt = now;
      return;
    }
    if (want == M_UP || want == M_DOWN || want == M_RIGHT) {
      act = ACT_NONE;
      candidate = want;
      candidateAt = now;
      return;
    }
    if (want == M_CLICK) {
      if (now - clickStart >= CLICK_MIN_MS) clickHeld = true;
      if (now - clickStart >= CLICK_WAIT_MS) fireClick(now);
      return;
    }
    // want == M_NONE (released A0)
    if (clickHeld) fireClick(now);
    else { act = ACT_NONE; candidate = M_NONE; }
    return;
  }

  if (act == ACT_NONE) {
    if (want == M_INVAL) { enterRelax(now, F("INVALID")); return; }
    if (want == M_CLICK) {
      act = ACT_CLICK_WAIT;
      clickStart = now;
      clickHeld = false;
      candidate = M_NONE;
      return;
    }
    if (want != candidate) { candidate = want; candidateAt = now; }
    if (candidate != M_NONE && now - candidateAt >= ON_MS) {
      startMove(candidate, now);
    }
    return;
  }

  // Currently moving: UP, DOWN, LEFT, or RIGHT
  byte cur = currentMoveMask();
  if (act == ACT_LEFT || act == ACT_RIGHT) {
    if (want == cur) {
      leaveAt = now;
      if (now - lastStep >= STEP_MS) { lastStep = now; stepCursor(); }
    } else if (now - leaveAt >= OFF_MS) {
      enterRelax(now, F("STOP"));
    }
    return;
  }

  // ACT_UP or ACT_DOWN
  if (want == cur) {
    candidate = cur;
    candidateAt = now;
    if (now - lastStep >= STEP_MS) { lastStep = now; stepCursor(); }
    return;
  }
  if (want != candidate) { candidate = want; candidateAt = now; }
  if (candidate == M_INVAL) { enterRelax(now, F("INVALID")); return; }
  if (candidate == M_NONE && now - candidateAt >= OFF_MS) {
    act = ACT_NONE;
    candidate = M_NONE;
    carry = 0.0f;
    Serial.println(F("STOP"));
    return;
  }
  if (candidate == M_CLICK && now - candidateAt >= OFF_MS) {
    enterRelax(now, F("STOP"));
    return;
  }
  if ((candidate == M_LEFT || candidate == M_RIGHT) && now - candidateAt >= 30) {
    startMove(candidate, now);
    return;
  }
  if ((candidate == M_UP || candidate == M_DOWN) && now - candidateAt >= ON_MS) {
    startMove(candidate, now);
  }
}
