# Roadmap

## Done

- Research, and an armv7 toolchain on current Xcode
- Playback engine with drift correction (host-tested)
- PCM over USB to the phone's speaker

## Next, in order

Bluetooth is the goal: the receiver must work without Wi-Fi.

1. Root shell on the phone.
2. Read-only probe: open the Bluetooth UART control as root, then close it.
3. Bring up the chip with `BlueTool`, read its address, hand it back to iOS.
4. BTstack A2DP sink feeding the engine. Pair, connect, hear audio.
5. Jack output with headphones; one hour locked; disconnect and reconnect.
6. AVRCP, EarPods buttons, battery and codec status, EQ.
7. Original cassette-style UI. Only after Bluetooth audio works reliably.

## Parked

- AirPlay (E4): stalls at SETUP. Fallback only if Bluetooth proves impossible.

## Blocked

- Steps 2 onward need root. The phone has no SSH server. Installing OpenSSH uses space on `/`
  (about 53 MB free), and the default passwords must change straight away.
- Step 5 needs someone to plug in headphones.
