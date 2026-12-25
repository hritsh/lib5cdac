# Changelog

Record every meaningful experiment, failure and fix here. Details go in TESTING.md.

## 2026-12-25

- Research on Bluetooth, AirPlay and USB routes.
- Interdevice Audio tested as a USB DAC: does not work, reverted (E1).
- armv7 builds with Xcode 27. Launch crash traced to lost Thumb bits; fixed with `-marm` (E2).
- Playback engine: ring buffer, resampler, drift loop, host tests.
- PCM over USB plays on the phone's speaker (E3). Fixed the peak meter and backpressure limit.
- AirPlay through AirFloat: patched the `CSeq` reply and a 32-bit time overflow. The phone is
  discoverable, but SETUP fails and nothing plays yet (E4).
