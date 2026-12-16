/*
  Button Mouse Control (click test with a jumper wire)

  Based on the Arduino ButtonMouseControl example recommended by the teacher.
  The four direction buttons are removed; only the click button remains.
  Step 1: use a jumper wire as the button to test one mouse click.
  Step 2 (later): replace the jumper wire with the muscle (EMG) signal.

  Wiring for the test:
  - one end of the jumper wire to D6
  - 10 kilohm resistor from D6 to GND (keeps the pin LOW when not touching)
  - touch the other end of the jumper wire to 5V = button pressed = click
  - lift it off 5V = button released

  WARNING: the Leonardo takes over your mouse. Keep a second mouse/trackpad
  ready, and unplug the Leonardo if it clicks repeatedly.
*/

#include "Mouse.h"

// set pin number for the click button:
const int mouseButton = 6;

int responseDelay = 10;  // response delay of the mouse, in ms

void setup() {
  // initialize the button's input:
  pinMode(mouseButton, INPUT);
  // initialize mouse control:
  Mouse.begin();
}

void loop() {
  // read the button:
  int clickState = digitalRead(mouseButton);

  // if the mouse button is pressed:
  if (clickState == HIGH) {
    // if the mouse is not pressed, press it:
    if (!Mouse.isPressed(MOUSE_LEFT)) {
      Mouse.press(MOUSE_LEFT);
    }
  }
  // else the mouse button is not pressed:
  else {
    // if the mouse is pressed, release it:
    if (Mouse.isPressed(MOUSE_LEFT)) {
      Mouse.release(MOUSE_LEFT);
    }
  }

  // a delay so the mouse doesn't move too fast:
  delay(responseDelay);
}
