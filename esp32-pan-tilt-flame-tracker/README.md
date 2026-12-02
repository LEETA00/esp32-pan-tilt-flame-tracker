# ESP32 Pan-Tilt Flame Tracker

An ESP32 pan-tilt head built from two hobby servos. It can be steered by hand with three buttons, or switched to **auto mode**, where two infrared flame sensors steer it toward a flame and sound a buzzer.

![Demo: the head turning to follow a small flame](media/demo.gif)

Full demo video: [media/demo.mp4](media/demo.mp4)

| Front view | Side view |
|---|---|
| ![Front view of the pan-tilt head with two flame sensors on a wooden divider](images/project-front.jpg) | ![Side view showing the breadboard, ESP32, buzzer, buttons and servos](images/project-side.jpg) |

## Features
- Pan and tilt control with two SG90-style servos
- Manual mode: tap a button for a 1° step, hold for fast movement
- Button C switches between pan and tilt
- Auto mode: two analog IR flame sensors steer pan toward the flame
- Tilt in auto mode feels for the strongest signal, because two side-by-side sensors can't see up or down
- Search sweep when no flame is seen, which scans pan and steps tilt at each end
- Buzzer and LED alarm when a flame is detected
- Serial Monitor readout of sensor values and servo angles

## Repository layout
```
esp32-pan-tilt-flame-tracker/
├── README.md
├── LICENSE
├── flame_tracker/flame_tracker.ino   # main sketch (manual + auto mode)
├── servo_test/servo_test.ino         # simple sweep to check a servo works
├── images/                           # project photos
└── media/                            # demo GIF and video
```

## Parts
- ESP32 dev board (ESP32 Dev Module)
- 2 × hobby servos (SG90 or MG90S) and a pan-tilt bracket
- 2 × analog IR flame sensor modules (LM393 type with an AO pin)
- 3 × tactile buttons
- 1 × active buzzer
- Breadboard and jumper wires
- A thin opaque divider between the two sensors (I used a wooden stick)
- Optional: a 470 to 1000 µF capacitor across the servo power

## Wiring

| Part | ESP32 pin |
|---|---|
| Pan servo signal | GPIO 18 |
| Tilt servo signal | GPIO 19 |
| Button A (increase angle) | GPIO 32 to GND |
| Button B (decrease angle) | GPIO 33 to GND |
| Button C (switch axis, auto mode) | GPIO 25 to GND |
| Left flame sensor, AO | GPIO 34 |
| Right flame sensor, AO | GPIO 35 |
| Buzzer + | GPIO 27 |
| LED | GPIO 2 (onboard LED) |
| Flame sensors, VCC | 3V3 |
| Servos, red | 5 V |
| All grounds | GND (joined together) |

Notes:
- Power the flame sensors from **3.3 V**, so their analog output never goes above what the ESP32 can read.
- Both servos run from the ESP32's 5 V pin in this build. With more or bigger servos, use an external 5 V supply and join its GND to the ESP32's GND.
- Tactile buttons have four legs, and each pair on the same side is joined inside. Wire the two legs you use on opposite sides of the button.

## How it works
Each flame sensor picks up infrared light from a flame. With a divider between them, each sensor mostly sees one side:

- **Left stronger:** the flame is to the left, so pan turns left.
- **Right stronger:** the flame is to the right, so pan turns right.
- **About equal:** the flame is straight ahead, so the head holds still.

For tilt, the code adds both readings together and nudges tilt by 1°. If the total gets stronger it keeps going that way, and if it gets weaker it reverses, so tilt settles on the strongest position.

## Controls

| Action | Result |
|---|---|
| Tap A or B | Move the active axis 1° |
| Hold A or B | Fast movement |
| Short press C | Switch between pan and tilt (LED on = tilt) |
| Hold C for 1 second | Turn auto mode on or off (2 beeps = on, 1 beep = off) |
| Hold A and B together for 1 second | Same as holding C |

## Setup
1. Install the [Arduino IDE](https://www.arduino.cc/en/software).
2. In Boards Manager, install **esp32 by Espressif Systems**, then select **ESP32 Dev Module**.
3. In Library Manager, install **ESP32Servo** by Kevin Harrington.
4. Upload `servo_test/servo_test.ino` first to check that a servo moves.
5. Upload `flame_tracker/flame_tracker.ino`.
6. Open the Serial Monitor at **115200** baud.

## Calibration
1. With no flame, note the `Flame L` and `Flame R` values. They should be low (under about 300). If they are near 4000 and fall when a flame is near, set `INVERT_READING` to `false`.
2. Hold a small flame 30 to 50 cm in front of the sensors. Set `DETECT_THRESHOLD` between your no-flame maximum and your flame reading.
3. Move the flame left and right. The sensor on that side should show the higher number.
4. Turn on auto mode. If the head pans away from the flame, set `PAN_DIRECTION` to `-1`.
5. When it tracks well, set `DEBUG_SENSORS` to `false`.

## Tuning

| Problem | Change |
|---|---|
| Pan hunts back and forth | Raise `DEADBAND_PCT` or `TRACK_GAIN` |
| Follows too slowly | Lower `TRACK_GAIN` or raise `MAX_TRACK_STEP` |
| Tilt wanders | Raise `TILT_NOISE`, or set `TILT_HILL_CLIMB` to `false` |
| False detections | Raise `DETECT_THRESHOLD` |
| Doesn't see a distant flame | Lower `DETECT_THRESHOLD` |
| Don't want the idle sweep | Set `SEARCH_SWEEP` to `false` |

## Safety
- IR flame sensors react to **sunlight and incandescent bulbs** as well as flames. Test indoors, away from windows.
- This is a hobby project. It is **not a fire alarm** and must not be relied on to protect a home. Keep a proper smoke alarm in place.
- Only test with a small, controlled flame, such as a candle, on a non-flammable surface. Keep something nearby to put it out.
- Never leave it running unattended.

## Ideas for next steps
- Add a third flame sensor above the pair for direct tilt steering
- Add a relay and small fan or water spritzer
- Add Wi-Fi control or a web dashboard on the ESP32

## License
MIT. See [LICENSE](LICENSE).
