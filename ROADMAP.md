# Roadmap

## Done

- Research, and an armv7 toolchain on current Xcode
- Playback engine with drift correction (host-tested)
- PCM over USB to the phone's speaker
- Root shell over USB (E5)
- Bluetooth chip runs under our own code and returns to iOS (E6)

## Next, in order

Bluetooth is the goal: the receiver must work without Wi-Fi.

1. BTstack A2DP sink feeding the engine. Pair, connect, hear audio.
2. Jack output with headphones; one hour locked; disconnect and reconnect.
3. AVRCP, EarPods buttons, battery and codec status, EQ.
4. Original cassette-style UI. Only after Bluetooth audio works reliably.

## Parked

- AirPlay (E4): stalls at SETUP. Fallback only if Bluetooth proves impossible.

## Blocked

- Step 2 needs someone to plug in headphones.
