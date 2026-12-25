# PocketReceiver

Turns an old jailbroken iPhone into a wireless receiver for wired headphones.
Target: iPhone 5c (A6, 32-bit), iOS 10.3.3.

**Status: early, not usable as a receiver yet.**

| Input | State on the iPhone 5c |
|---|---|
| PCM from a computer over USB | Plays through the speaker, no underruns in a short test |
| AirPlay 1 over Wi-Fi | Phone is discoverable; playback does not work yet |
| Bluetooth A2DP | Researched only. Needs root; nothing has run on the phone |

Headphone jack output, locked-screen playback and reconnecting are untested.

- [BUILD.md](BUILD.md): build and install
- [RESEARCH.md](RESEARCH.md): how each route could work, with sources
- [FINDINGS.md](FINDINGS.md): what is proven, untested or disproven
- [TESTING.md](TESTING.md): experiment log
- [ROADMAP.md](ROADMAP.md): done, blocked, next
- [CHANGELOG.md](CHANGELOG.md): history

## Licence

Our code is MIT. Dependencies are fetched at build time and keep their own licences:
AirFloat is BSD-2-Clause; BTstack is free for **non-commercial use only**, so a build that
includes it is too. No Apple binaries or SDK files are in this repository.
