# Findings

Evidence levels are strict: "verified on hardware" means it ran on the iPhone 5c.
Experiment numbers refer to [TESTING.md](TESTING.md).

## Verified on hardware

- armv7 code built with Xcode 27 runs on iOS 10.3.3 when compiled with `-marm` (E2, E3).
- PCM received from a Mac over USB plays through the phone's audio output with no
  underruns. A microphone heard the tone (E3). Route was the built-in speaker.
- Installing and launching needs no root, no SSH and no space on `/` (E2).
- The 5c supports Interdevice Audio, but its host-to-phone audio interface has no
  endpoints (E1).
- The app is discoverable as an AirPlay 1 receiver from a Mac. **Playback does not work yet**;
  the session stops at SETUP (E4).
- **Our own code can run the 5c's Bluetooth chip** and hand it back to iOS (E6). `/dev/btwake`
  must stay open, or the chip sleeps and ignores commands.
- **The 5c works as a Bluetooth headphone receiver.** A Galaxy Z Flip 6 pairs, reconnects and
  streams SBC 44.1 kHz, heard through the speaker and the headphone jack with no lost
  packets in a short test (E7).
- A root daemon can play through the 5c's speaker without any app (E7).
- launchd can start our service from `/var` on demand, and iOS's Bluetooth daemons come back
  when it is switched off or killed (E8).
- Pairing can be approved or refused on the phone's screen (E9).
- The Flip sends track info and 200 x 200 cover art over Bluetooth, and obeys playback commands
  from the 5c, including iOS's own toggle command (E9).
- An approved device can take over from the connected one, also while music plays (E12). The chip
  holds both links for a moment.
- iOS 10 does not register an app that is a link, or whose executable is one (E10).
- OpenSSH does not start under the Socket jailbreak; Dropbear does (E5).
- The live IORegistry shows the Bluetooth serial client at 3 Mbaud (E0).

## Verified from source code or binaries

- `BTServer` 10.3.3 implements the A2DP source role and has no local audio sink.
- The kernel control `com.apple.uart.bluetooth` still exists in the 10.3.3 kernel, and
  `BlueTool` uses it with the same values BTstack's old port used.
- BTstack's old iOS port had no A2DP sink. Current BTstack has one but no iOS port.
- `BlueTool` 10.3.3 carries firmware for the 5c's BCM4334.
- AirSpeaker 1.4.5 contains a real `armv7s` slice.

## Strongly supported but untested

- `pr_engine` handles clock drift: correct in simulation up to 300 ppm, not yet measured
  against a real independent clock.

- An EarPods button press: the iOS command it should send works, but nobody has pressed one (E9).
- Low idle power: the code lets the chip sleep; the drain is not measured.

## Speculative

- HFP microphone forwarding.
- A custom USB Audio Class device from userspace.
- Turning Bluetooth off in Settings may be enough to free the chip, as InternalBlue does on
  newer phones, without unloading daemons.

## Disproven

- "A Mac can send track info over Bluetooth." On macOS 27.2.1 it receives the request, logs it and
  never answers. Its Bluetooth service imports MediaRemote's playback-state call but not the
  now-playing-info one (E11).
- "Interdevice Audio could make the phone a USB DAC." The needed interface is a stub (E1).
- "BTstack accesses the UART through netgraph." It is a kernel control socket.
- "Current Xcode cannot build armv7." It can, with three workarounds.

## Blocked

- Nothing at the moment.
