# Roadmap

## Done

- Research, and an armv7 toolchain on current Xcode
- Playback engine with drift correction (host-tested)
- PCM over USB to the phone's speaker

## Next, in order

1. AirPlay: find why SETUP gets no reply, then play from a real Mac.
2. Jack output with headphones plugged in; one hour locked; disconnect and reconnect.
3. Bluetooth, read-only: a root probe that opens the UART control and closes it.
4. Bluetooth: bring up the chip with `BlueTool`, read its address, hand it back to iOS.
5. Bluetooth: BTstack A2DP sink feeding the engine.
6. AVRCP, EarPods buttons, battery and codec status, EQ.
7. Original cassette-style UI. Only after a wireless input works reliably.

## Blocked

- Steps 3–5 need a root shell. The phone has no SSH server. Installing OpenSSH uses space on
  `/` (about 53 MB free), so it needs the owner's go-ahead, and default passwords must change.
- Step 2 needs someone to plug in headphones.
