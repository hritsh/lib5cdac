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
- Added an L16 decoder to AirFloat. SETUP still fails (E4).
- Decision: Bluetooth first. The receiver must work away from Wi-Fi. AirPlay is parked and is
  only a fallback if Bluetooth proves impossible.
- Wrote `5cdacd`, the Bluetooth daemon: kernel-control UART, chip hand-over with automatic
  restore, A2DP sink on BTstack. It compiles for armv7.
- PCM server: live sources skip backpressure so the drift loop can follow their clock.
- OpenSSH does not start under the Socket jailbreak; Dropbear does. Now USB only, keys only (E5).
- **First hardware success for Bluetooth:** the chip runs under our code and returns to iOS.
  It needed `/dev/btwake` held open (E6).
- A Galaxy Z Flip 6 pairs and streams to the 5c with no lost packets, but nothing was audible
  yet. Fixed pairing confirmation and an app freeze in logging (E7).
- The daemon plays audio itself, because iOS can shut an idle app down. Confirmed with a test
  tone and a microphone (E7).
- **Bluetooth music plays from a Galaxy Z Flip 6 through the 5c's headphone jack (E7).**
- Project renamed from PocketReceiver to lib5cdac. The daemon is now `5cdacd`.
- 10-band EQ that lowers the level to make room for boosts. Steadier drift correction.
- `5cdacd` now starts on demand, has an on/off switch, gives Bluetooth back after a crash, and
  restarts (E8). One early restart test failed without explanation.
- Pairing only on request, approved on the phone. The device is called "iPhone 5c DAC" (E9).
- Track info, cover art, playback controls and iOS media controls (E9).
- New cassette deck app with EQ presets, meters and a source list. The old test app is gone (E10).
- Package 0.2.1: service as a .deb, app as an .ipa. The app could not be linked into
  `/Applications` (E10).
- Battery: the chip may sleep when idle, audio output rests after 5 s of silence, and the app
  disconnects off screen. The effect on battery life is not measured.
- README with screenshots, and NOTICE.md for third-party licences.
- Audited all files and the full history: no credentials, addresses, logs or Apple files found.
  The repository is public.
- Macs do not send track info over Bluetooth; confirmed with a capture and the Mac's log (E11).
- Removed the parked AirPlay and USB test code.
- 0.2.2: another approved device can take over while one is connected (E12).
