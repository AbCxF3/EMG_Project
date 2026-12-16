/*
  Button Mouse Control

  Controls the mouse from five pushbuttons on an Arduino Leonardo, Micro or Due.
  Hardware:
  - five pushbuttons attached to D2, D3, D4, D5, D6
  - pushbuttons attached to +5V
  - 10 kilohm resistors attached to D2, D3, D4, D5, D6 and ground

  The mouse movement is always relative. This sketch reads four pushbuttons,
  and uses them to set the movement of the mouse.

  WARNING: When you use the Mouse.move() command, the Arduino takes over your
  mouse! Make sure you have control before you use the command.

  created 15 Mar 2012
  modified 27 Mar 2012
  by Tom Igoe

  This example code is in the public domain.

  http://www.arduino.cc/en/Tutorial/ButtonMouseControl
*/

// Modified for Regaining Control: direction buttons removed, click only.
// EMG input on A0 with threshold. AI assistance used for these modifications.

#include "Mouse.h"

// set pin number for the click button:
const int mouseButton = 6;

int responseDelay = 10;  // response delay of the mouse, in ms
int threshold = 500;

void setup() {
  // initialize the button's input:
  pinMode(mouseButton, INPUT);
  // initialize mouse control:
  Mouse.begin();
}

void loop() {
  // read the button:
  int clickState = digitalRead(mouseButton);
  int emgValue = analogRead(A0);

  // if the mouse button is pressed:
  if (clickState == HIGH && emgValue > threshold) {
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
