#include <Mouse.h>

// ---------- Parameters ----------
const int EMG_pin = A0;
float alpha = 0.4;
float beta = 0.2;

float V_rest;
float V_active;
float V_high;
float V_low;

bool ready = false;
bool mouseEnabled = false;
bool timing = false;

unsigned long startTime = 0;
unsigned long lastSample = 0;

// ---------- Read EMG ----------
float readEMG() {
  return analogRead(EMG_pin) * (5000.0 / 1024.0);
}

// ---------- Calculate Median ----------
float median(float data[], int n) {
  for (int i = 0; i < n - 1; i++) {
    for (int j = i + 1; j < n; j++) {
      if (data[i] > data[j]) {
        float temp = data[i];
        data[i] = data[j];
        data[j] = temp;
      }
    }
  }

  if (n % 2 == 0) {
    return (data[n / 2 - 1] + data[n / 2]) / 2.0;
  }
  return data[n / 2];
}

// ---------- Resting Calibration ----------
float calibrateRest() {
  float data[100];
  Serial.println("Relax for 10 seconds");

  for (int i = 0; i < 100; i++) {
    data[i] = readEMG();
    delay(100);
  }

  return median(data, 100);
}

// ---------- Active Calibration ----------
float calibrateActive() {
  float peaks[5];

  for (int i = 0; i < 5; i++) {
    Serial.println("Relax");
    delay(3000);

    Serial.println("Contract now");
    digitalWrite(LED_BUILTIN, HIGH);

    float peak = 0;
    unsigned long t = millis();

    while (millis() - t < 2000) {
      float voltage = readEMG();
      if (voltage > peak) {
        peak = voltage;
      }
      delay(2);
    }

    digitalWrite(LED_BUILTIN, LOW);
    peaks[i] = peak;

    Serial.print("Peak: ");
    Serial.println(peak);
  }

  Serial.println("Relax now");
  return median(peaks, 5);
}

// ---------- Setup ----------
void setup() {
  Serial.begin(115200);
  pinMode(LED_BUILTIN, OUTPUT);
  Mouse.begin();

  while (!Serial) {
    // Wait for Serial Monitor
  }

  Serial.println("Starting calibration");
  delay(3000);

  V_rest = calibrateRest();
  V_active = calibrateActive();

  if (V_active <= V_rest + 20) {
    Serial.println("Calibration failed. Reset board.");
    while (true) {
      // Stop if calibration is invalid
    }
  }

  V_high = V_rest + alpha * (V_active - V_rest);
  V_low = V_rest + beta * (V_active - V_rest);

  Serial.print("Rest Voltage: ");
  Serial.println(V_rest);
  Serial.print("Active Voltage: ");
  Serial.println(V_active);
  Serial.print("High Threshold: ");
  Serial.println(V_high);
  Serial.print("Low Threshold: ");
  Serial.println(V_low);
  Serial.println("Calibration complete");
  Serial.println("Test mode");
  Serial.println("Send m to enable mouse");
  Serial.println("Send x to disable mouse");
}

// ---------- Main Loop ----------
void loop() {
  // Mouse enable / disable
  if (Serial.available()) {
    char command = Serial.read();

    if (command == 'm') {
      mouseEnabled = true;
      ready = false;
      timing = false;
      Serial.println("Mouse enabled");
    }

    if (command == 'x') {
      mouseEnabled = false;
      ready = false;
      timing = false;
      Serial.println("Mouse disabled");
    }
  }

  // Target sampling rate = 500 Hz
  if (micros() - lastSample < 2000) {
    return;
  }
  lastSample = micros();

  float voltage = readEMG();

  // ---------- Detect contraction ----------
  if (ready) {
    if (voltage >= V_high) {
      if (!timing) {
        startTime = millis();
        timing = true;
      }

      if (millis() - startTime >= 50) {
        if (mouseEnabled) {
          Mouse.click(MOUSE_LEFT);
        }
        Serial.println("Click");
        digitalWrite(LED_BUILTIN, HIGH);
        ready = false;
        timing = false;
      }
    } else {
      timing = false;
    }
  }
  // ---------- Detect relaxation ----------
  else {
    if (voltage <= V_low) {
      if (!timing) {
        startTime = millis();
        timing = true;
      }

      if (millis() - startTime >= 100) {
        ready = true;
        timing = false;
        digitalWrite(LED_BUILTIN, LOW);
        Serial.println("Ready");
      }
    } else {
      timing = false;
    }
  }
}
