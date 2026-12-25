# Roadmap

## Done

- Research, and an armv7 toolchain on current Xcode
- Playback engine with drift correction and 10-band EQ (host-tested)
- Root shell over USB (E5)
- Bluetooth chip runs under our own code and returns to iOS (E6)
- Bluetooth music from a phone through the headphone jack (E7)
- On/off switch, approved pairing, auto-reconnect, track info, cover art, media controls (E8, E9)
- Cassette deck app, and a package that uninstalls cleanly (E10)
- Licence check and an audit of all files and history, before going public
- Another approved device can take over while one is connected (E12)

## Next, in order

1. Try by hand: taking over from a phone (E12), EarPods button, EQ by ear, saving presets, pulling out the headphones.
2. Check that iOS's own Bluetooth still pairs after the receiver was used.
3. Long tests: one hour locked, range, delay, battery use on and idle.
4. Drift correction with a Mac as the source: it hit its limit at the start (E9).
5. A ready-made download, once the long tests pass.

## Later

- Adjustable delay, two sources connected at once, microphone, AAC, more themes, click-wheel mode

## Parked

- AirPlay (E4): needs Wi-Fi, which this project avoids.
- USB audio: the 5c's interface has no endpoints (E1).

## Blocked

- Nothing at the moment.
