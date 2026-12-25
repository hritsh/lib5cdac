# lib5cdac

Turns an old jailbroken iPhone into a Bluetooth receiver for wired headphones, with a cassette
deck on the screen. Target: iPhone 5c (A6, 32-bit), iOS 10.3.3.

**Status: works on the iPhone 5c.** Your phone or computer sees it as "iPhone 5c DAC". Tested
with a Galaxy Z Flip 6 and a Mac, in short sessions only.

- Receives Bluetooth A2DP (SBC, 44.1 kHz) and plays it through the headphone jack or speaker
- Power switch in the app; nothing runs while it is off
- New devices can pair only after you tap PAIR NEW, and only if you allow them on the phone
- Reconnects to known devices by itself
- Track name, artist, position and cover art, when the source sends them
- Previous, play, pause and next in the app. It also registers for iOS's media controls, so the
  lock screen and an EarPods button should work (the physical button is not tested yet)
- 10-band EQ with presets you can save, plus curves for Koss Porta Pro and EarPods
- Level meters, codec, bitrate and battery display

While it is on, iOS's own Bluetooth is off. It comes back when you switch off, and after a crash
or a reboot.

Not tested: long sessions, playback with the screen locked, range, delay, battery life.

## Use

1. Open lib5cdac and turn on the power switch.
2. Tap SOURCES / PAIR, then PAIR NEW. The phone is visible for two minutes.
3. Choose "iPhone 5c DAC" on your other device, check that the codes match, and tap ALLOW.

## Install and remove

There is no public package yet. [BUILD.md](BUILD.md) explains how to build and install both
parts, a small service and the app, and how to remove them.

## More

- [RESEARCH.md](RESEARCH.md): how each route could work, with sources
- [FINDINGS.md](FINDINGS.md): what is proven, untested or disproven
- [TESTING.md](TESTING.md): experiment log
- [ROADMAP.md](ROADMAP.md): done and next
- [CHANGELOG.md](CHANGELOG.md): history

## Licence

Our code is MIT. Dependencies are fetched at build time and keep their own licences. **BTstack is
free for non-commercial use only, so a built receiver is too.** The Porta Pro and EarPods curves
come from [AutoEq](https://github.com/jaakkopasanen/AutoEq) by Jaakko Pasanen (MIT), based on
measurements by oratory1990 and Rtings. No Apple binaries, artwork or SDK files are in this
repository.
