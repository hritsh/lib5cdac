# Roadmap

## Done

- Research, and an armv7 toolchain on current Xcode
- Playback engine with drift correction (host-tested)
- PCM over USB to the phone's speaker
- Root shell over USB (E5)
- Bluetooth chip runs under our own code and returns to iOS (E6)
- Bluetooth music from a phone through the headphone jack (E7)

## Next, in order

Bluetooth is the goal: the receiver must work without Wi-Fi.

1. On/off control on the phone, so no computer is needed.
2. Stability: tune the drift loop after a restart; one hour locked; range; battery use.
3. Only be discoverable when asked. Today anyone nearby can pair while it runs.
4. Reversible package with a clean uninstall. `/` is nearly full, so install under `/var`.
5. EarPods buttons, track names, battery and codec status, EQ, latency setting.
6. Original cassette-style UI.

## Parked

- AirPlay (E4): stalls at SETUP. Fallback only if Bluetooth proves impossible.

## Blocked

- Nothing at the moment.
