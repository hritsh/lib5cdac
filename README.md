<div align="center">

<img src="docs/images/icon.png" width="96" alt="lib5cdac icon: a cassette tape">

# lib5cdac

**Turns an old jailbroken iPhone 5c into a Bluetooth receiver for wired headphones.**

![Device: iPhone 5c](https://img.shields.io/badge/device-iPhone%205c-e8622a)
![iOS 10.3.3](https://img.shields.io/badge/iOS-10.3.3%20jailbroken-333)
![C and Objective-C](https://img.shields.io/badge/code-C%20%2F%20Objective--C-555)
![Code licence: MIT](https://img.shields.io/badge/our%20code-MIT-3a7)

<img src="docs/images/deck.png" width="190" alt="The deck: a cassette with cover art and track name, level meters and playback keys">
&nbsp;
<img src="docs/images/equaliser.png" width="190" alt="The equaliser: ten faders under a green LCD">
&nbsp;
<img src="docs/images/sources.png" width="190" alt="The sources screen, visible to other devices, with one known phone">
&nbsp;
<img src="docs/images/pairing.png" width="190" alt="A pairing request showing a six-digit code with Refuse and Allow buttons">

</div>

Your phone or computer sees it as "iPhone 5c DAC". Music arrives over Bluetooth and plays
through the 5c's headphone jack. No Wi-Fi or computer is needed once it is installed.

iOS can send Bluetooth audio but cannot receive it. So lib5cdac takes over the Bluetooth chip
while it is on, runs its own Bluetooth stack, and gives the chip back when you switch it off.

## Features

- Bluetooth A2DP audio (SBC, 44.1 kHz) to the headphone jack or speaker
- Track name, artist, position and cover art, when the source sends them. Macs do not: macOS
  shares only "playing" or "paused" over Bluetooth
- Previous, play, pause and next, from the app
- 10-band equaliser with presets you can save, plus curves for Koss Porta Pro and EarPods
- New devices can pair only when you ask, and only if you allow them on the phone
- Reconnects to known devices by itself
- Switching like wireless earbuds: connect from another approved device and it takes over
- Level meters, codec, bitrate and battery display
- Shell colours: tap the name at the top to change them
- Nothing runs while it is off

## Status

It works on one iPhone 5c with iOS 10.3.3 and the Socket jailbreak, with a Galaxy Z Flip 6 and a
Mac as sources, in short sessions. No other device has been tried.

**Not tested yet:** long sessions, playback with the screen locked, range, delay, battery life,
and an EarPods button press. iOS accepts lib5cdac as the playing app and its toggle command
works, so the button should too.

While it is on, iOS's own Bluetooth is off. It returns when you switch off, after a crash, or
after a reboot.

## Use

1. Open lib5cdac and turn on the power switch.
2. Tap SOURCES / PAIR, then PAIR NEW. The phone is visible for two minutes.
3. Choose "iPhone 5c DAC" on your other device, check that the codes match, and tap ALLOW.

## Install

There are no ready-made downloads; you build it on a Mac. [BUILD.md](BUILD.md) covers building,
installing and removing it.

## How it works

```mermaid
flowchart LR
  S[Phone or computer] -- Bluetooth --> C[5c Bluetooth chip]
  subgraph phone [iPhone 5c]
    C --> D["5cdacd service<br>Bluetooth, EQ, clock correction"]
    D --> J[Headphone jack]
    D <--> A[lib5cdac app]
  end
```

| Document | Contents |
|---|---|
| [BUILD.md](BUILD.md) | Build, install, remove, debug |
| [RESEARCH.md](RESEARCH.md) | How each route could work, with sources |
| [FINDINGS.md](FINDINGS.md) | What is proven, untested or disproven |
| [TESTING.md](TESTING.md) | Every experiment, including the failures |
| [ROADMAP.md](ROADMAP.md) | Done and next |
| [CHANGELOG.md](CHANGELOG.md) | History |

## Licence

Our code is [MIT](LICENSE). The build downloads
[BTstack](https://github.com/bluekitchen/btstack), which is free for **non-commercial use only**,
so a built receiver is too. Other credits are in [NOTICE.md](NOTICE.md). The cover art in the
screenshot belongs to its owner.

This project is not affiliated with Apple. It needs a jailbroken phone and replaces its Bluetooth
software while running: use it at your own risk.
