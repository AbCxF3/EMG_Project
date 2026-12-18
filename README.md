# EMC Project
EMG
Regaining Control | EMG mouse

UCL · MPHY0010 · Scenario 4 · Group 10
Bowen Xiao, Hoting Zeng and Michael Yang

This prototype lets a user move a pointer and click without gripping a mouse. An Arduino Leonardo reads three surface electromyography (EMG) signals. Individual muscle contractions control clicking and vertical movement. Paired contractions move the pointer horizontally.

Start with EMG_5Func.ino for all five actions. Open the switch between D2 and GND to pause mouse output without losing calibration.

Choose a sketch

Sketch

Inputs

Start calibration

Enable / stop mouse output

EMG_5Func.ino

A0, A1, A2

Send C with D2 open

Close the D2 switch to enable, open it to pause

EMG_UpDown.ino

A1, A2

Send C with D2 open

Same switch as the five-action sketch

EMGClickCalibration.ino

A0

Open Serial Monitor

Send lowercase m to enable and x to stop

The click-only sketch ignores D2. Closing Serial Monitor can leave clicking enabled. Reserve this version for simulated bench tests. To demonstrate clicking with a physical stop switch, calibrate the five-action sketch and activate A0 alone.

Safety checks

This is a supervised teaching prototype. Follow the UCL Safety Protocols for Regaining Control Scenario.

Bench test first. With nobody connected, simulate an EMG input and use NI myDAQ to check each smoothed output (TP6). Verify 0–5 V relative to the signal reference. Never feed electrodes, bipolar amplifier outputs or the ±12 V rails into an Arduino input.

Before participant tests, have lab staff check isolation across the power, measurement and USB connections. Unplug the laptop charger and disconnect mains-referenced test equipment. Use the approved battery-powered laptop setup to check the actual TP6 range with myDAQ before connecting the Arduino. Electrode offsets can shift the signal.

Fit the switch and colour-code the electrode connections in advance. Disconnect the participant at the in-line plug before changing any wiring. If they feel discomfort or any electrical sensation, disconnect immediately and seek help from lab staff.

Run the five-action mouse

Set up the Leonardo

Use an Arduino Leonardo, a USB data cable, the Arduino IDE with Arduino AVR Boards, and the Mouse library (Mouse.h).

Give each sketch its own folder matching the filename, e.g. EMG_5Func/EMG_5Func.ino. Each sketch defines its own setup() and loop().

Connect the verified TP6 outputs according to the table below. Connect Arduino GND to the approved signal reference. Fit a switch between D2 and GND and leave it open. The internal pull-up keeps D2 high until the switch closes.

Select Arduino Leonardo and its port. Verify and upload EMG_5Func.ino. Open Serial Monitor at 115200 baud and keep it open.

Send V. Check that each input rises above its resting value when activated separately. Send V again to hide the readings.

Calibrate in this order

Send C. After the countdown, relax all three muscles for 5 seconds. Repeat each gesture three times, holding for about 2 seconds while the built-in LED is on. Relax between trials. Allow about two minutes in total.

Order

Gesture

TP6 inputs

Expected action in TEST

1

Forearm alone

A0

CLICK once per contraction

2

Biceps alone

A1

UP while held

3

Trapezius alone

A2

DOWN while held

4

Forearm and biceps together

A0 + A1

LEFT while held

5

Biceps and trapezius together

A1 + A2

RIGHT while held

Keep D2 open throughout calibration. The sketch processes serial commands again when the sequence finishes.

Test, enable and stop

TEST — Wait for DONE. TEST mode and READY. Try each gesture. Check the printed action while the pointer stays still. Hold A0 for one second and check that CLICK appears only once. No USB click should occur.

LIVE — Relax, position the pointer over a blank test area and send 1 for the slowest speed. Close the switch and wait for LIVE followed by READY. Try a short movement. Open the switch and confirm that movement stops.

Finish — Open the switch and send X. Leave D2 open before reopening Serial Monitor. The two movement sketches pause when the serial connection drops, but reconnecting with D2 grounded can re-enable mouse output.

Command

Effect in EMG_5Func.ino

C

Recalibrate with D2 open

V

Toggle readings. For example, A0=84/60 means 84 ADC counts against a threshold of 60

1, 2, 3, 4

Set speed to 0.5×, 1× (default), 1.5× or 2×

X

Stop and clear calibration. Send C to start again

How gestures are recognised

Each channel passes through an INA129P amplifier (10×), a 20 Hz high-pass filter, a TL08x amplifier (about 40×) and a 400 Hz low-pass filter. Full-wave rectification and smoothing produce the TP6 envelope. The five-action sketch samples this envelope at about 500 Hz and averages 10 readings per channel.

The controller takes the median of three trial peaks and sets each threshold to rest + α × (active − rest). The values of α are 0.25 for A0, 0.15 for A1 and 0.25 for A2. Horizontal movement also uses paired trials and measurements of unwanted activity on other channels.

Why a click can feel delayed — A0 must stay active for at least 50 ms. A qualifying contraction clicks on release or at 200 ms, whichever comes first. This gives A1 time to join A0 for LEFT. Start both muscles together for leftward movement. After a click or horizontal movement, relax all channels for at least 100 ms and wait for READY.

Smaller tests

Up/down — Send C with D2 open. Relax for 5 seconds, then complete three biceps and three trapezius trials. Use V after calibration. If both channels trigger, the stronger contraction relative to its calibrated range determines the direction.

Click only — Follow 10 seconds of rest and five 2-second activation trials. In test mode, check for Ready and Click. The signal must stay above the high threshold for 50 ms and return below the low threshold for 100 ms to rearm. Send x before closing the monitor.

Troubleshooting

Symptom

What to check

WEAK or failed calibration

Movement sketches require a rise of at least 5 ADC counts on each required input. Check TP6 and repeat C. The click-only sketch requires a rise greater than 20 mV and a reset after failure.

CLIP

Open the switch, disconnect the participant and check gain and TP6 voltage with myDAQ. Correct the range before recalibrating. Software cannot protect an input from overvoltage.

Persistent RELAX or INVALID

Relax fully. Use V to identify channels above threshold. Check for unintended simultaneous activation.

Actions print but the mouse does nothing

Check for LIVE, a closed D2 switch and an open Serial Monitor. For click-only mode, check for Mouse enabled.

The Group 10 technical portfolio contains the schematic, filter measurements and electrode placement. The risk register lists proposed controls. See also Penn Bioengineering’s electrophysiological safety guidance.