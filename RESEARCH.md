# Research

What each route to "old iPhone as a headphone receiver" involves, with sources.
Conclusions and their evidence level are in [FINDINGS.md](FINDINGS.md).
All sources accessed 2026-12-25 unless noted.

Target: iPhone 5c (`iPhone5,3`, N48AP, S5L8950X / A6, `armv7s`), iOS 10.3.3 (14G60), Socket jailbreak.

## Method

Apple's own 10.3.3 firmware was the main source. The restore image
(`iPhone_4.0_32bit_10.3.3_14G60_Restore.ipsw`, SHA-1 `db8a4d22bda6b9a88b429eb439b5721ceb4e9fd3`,
matching ipsw.me) has an unencrypted root filesystem and kernelcache on iOS 10. We
inspected `BTServer`, `BlueTool`, `idamd`, the shared cache, the N48 device tree and
`kernelcache.release.iphone5b` offline. No Apple file is redistributed here.

## 1. Bluetooth hardware

- The 5c has a Murata 339S0209 module based on the Broadcom **BCM4334**
  ([iFixit teardown](https://www.ifixit.com/Teardown/iPhone+5c+Teardown/17382)).
  `BlueTool` 10.3.3 contains patch RAM for `BCM4334B1 37.4 MHz Centennial` from
  Murata, TDK and USI.
- Controllers do not have an "A2DP sink role": HCI is symmetric and A2DP lives in the
  host stack. Any BR/EDR controller that carries ACL traffic can serve a sink.
- N48 device tree: the chip hangs off `uart3`, `transport-speed` = 3,000,000 baud,
  `transport-encoding` = 3 (H4), node name `bluetooth`. The live phone's IORegistry agrees.

## 2. Apple's own Bluetooth stack

- `BTServer` 10.3.3 registers A2DP **source** only. Log strings include
  "Failed to register as an A2DP source", "Advertising A2DP Source" and
  "Audio sink service not supported by device"; there is no registration of a local
  audio sink. "AudioSink" occurs only as a name for remote services. `WiAPSink` is
  wireless iAP (CarPlay), not audio.
- Apple states the same for apps: [developer forum 680223](https://developer.apple.com/forums/thread/680223).
- The stack *can* be extended. [Speaka](https://github.com/m9z2w4d8vw-blip/Speaka) adds an
  A2DP sink to `bluetoothd` on an iPhone 13 / iOS 17.0 by hooking fixed addresses in one
  exact arm64e build. Nothing transfers to an armv7s `BTServer` from 2017 except the idea.

## 3. BTstack

- [BTstack](https://github.com/bluekitchen/btstack) (checked at `8084741`, 2026-12-02) has a
  maintained A2DP sink, AVRCP, SBC decoder and
  [demo](https://github.com/bluekitchen/btstack/blob/master/example/a2dp_sink_demo.c).
- The `port/ios` link in old write-ups is dead. The port was archived on 2021-05-31
  (`34fd36da1`, "archive ios port") and later removed. Last content: `34fd36da1~1:port/ios`.
  It covered L2CAP, RFCOMM and SDP. It never had an A2DP sink.
- What the old port knew, and is still useful:
  1. Unload `com.apple.BTServer`, `.le` and `com.apple.BlueTool` with `launchctl`.
  2. Boot the chip with Apple's `BlueTool -F boot`, `-F init`, then a short script.
  3. Open the UART through a kernel socket named `com.apple.uart.bluetooth`.

### The "netgraph" socket is an XNU kernel control

The old port calls this `PF_NETGRAPH` with ioctl `0xC0644E03` "from reversing BTServer".
Those are public XNU constants: domain 32 is `PF_SYSTEM`, protocol 2 is
`SYSPROTO_CONTROL`, and `0xC0644E03` is `CTLIOCGINFO`. `0x402C7413` / `0x802C7414` are the
32-bit `TIOCGETA` / `TIOCSETA`, passed through `getsockopt` / `setsockopt` at level 2.
So the transport can be written from public headers (`sys/kern_control.h`, `sys/ttycom.h`).

### Does that path exist on 10.3.3? Yes

- Kernel: `AppleOnboardSerialBSDClient` registers both `com.apple.uart.%s` and
  `com.apple.uart.sk.%s`. The second one belongs to Skywalk channels.
- `BlueTool` 10.3.3 uses `com.apple.uart.bluetooth` with exactly those ioctl values.
- `BTServer` 10.3.3 opens `com.apple.uart.sk.bluetooth`. Its open routine compares the
  name: for `.sk.` it creates an `os_channel`, otherwise it runs the classic path with
  `c_cflag = 0x38B00`, the same value BTstack used.
- [InternalBlue](https://github.com/seemoo-lab/internalblue/blob/master/ios/ios-proxy.m)
  (TU Darmstadt) uses `com.apple.uart.bluetooth` on later UART iPhones (6 to 8) and only
  asks the user to turn Bluetooth off in Settings, without unloading any daemon.

### Closest prior art

[k7vinilstorage/Ipod-Bt-Reciver](https://github.com/k7vinilstorage/Ipod-Bt-Reciver)
(created 2026-11-03, v0.4.9 on 2026-12-01) targets the iPod touch 5, which has the same
BCM4334, on iOS 6 to 9.3.5 with BTstack plus the old port's chip bring-up. Its README says
it has "not been run on real hardware yet", while its commit log fixes bugs that read like
field reports (car head units, locked-screen dropouts, UART sync loss). Treat it as
plausible, not proven. It has no licence for its own code, so **nothing is copied from it**.
Problems it reports that we should design for:

- The kernel socket drops data when it is not drained; one lost byte breaks H4 framing.
- Launching a player from a daemon needs care when Music takes the audio session.
- Wi-Fi and Bluetooth share an antenna; Wi-Fi scans cause dropouts.

## 4. Wi-Fi: AirPlay 1 (RAOP)

| Project | Licence | Notes |
|---|---|---|
| [AirFloat](https://github.com/trenskow/AirFloat) `e15eb2a` (2018) | BSD-2-Clause | Made for iOS. ALAC through CoreAudio, crypto through CommonCrypto/Security, Bonjour, metadata, DACP remote control. Best fit. |
| [Shairport Sync](https://github.com/mikebrady/shairport-sync) `a3d52b8` | MIT-style mix | Best sync quality, but expects Linux-like dependencies (popt, libconfig, OpenSSL, Avahi/dns_sd). AirPlay 2 mode needs ffmpeg, libsodium, nqptp. |
| [shairplay](https://github.com/juhovh/shairplay) `096b61a` | LGPL-2.1+ core | Small portable library. LGPL static linking adds obligations. |
| [UxPlay](https://github.com/FDH2/UxPlay) `026f9ba` | GPL-3.0 | Mirroring; GStreamer. Too heavy, wrong licence. |
| AirSpeaker 1.4.5 (`net.angelxwind.airspeaker`) | Closed source | From [Legacy-Me/repo](https://github.com/Legacy-Me/repo). SHA-256 matches the manifest. `airspeaker` is `armv7 armv7s arm64` by `lipo`, runs as a `mobile` LaunchDaemon with `KeepAlive`, depends on PreferenceLoader and KarenPrefs. About 5.8 MB on `/`, of 53 MB free. Usable fallback, not installed. |

- The [r/LegacyJailbreak AirSpeaker thread](https://www.reddit.com/r/LegacyJailbreak/comments/1wticun/airspeaker_145_karenprefs_15_debs_tested_on_ios/)
  could not be read (Reddit blocks automated access), so its test claims are not used.
- RAOP carries ALAC, 44.1 kHz / 16-bit stereo, lossless, with about 2 s of latency by design.
  Fine for music, bad for video unless the sender compensates.
- RAOP receivers prove identity with the AirPort Express RSA key that all these projects
  embed. We do not commit it; it arrives with the pinned AirFloat checkout at build time.
- **Android sources** have no AirPlay. [Lampan](https://f-droid.org/en/packages/com.egron.lampan/)
  (MIT, F-Droid, Android 10+) captures app audio and sends AirPlay 1. Apps can opt out of
  capture (some streaming apps reportedly do), so Bluetooth stays the right answer for the Galaxy.
- Everything is plain LAN multicast plus TCP/UDP, so a phone hotspot works as the network
  as long as it allows client-to-host traffic. Untested.

## 5. Raw PCM over TCP (our own)

A socket plus a jitter buffer. Works over Wi-Fi and, through `usbmuxd`, over the Lightning
cable from any Mac, Linux or Windows machine without a driver. See `src/core/pr_pcm_server.h`.

## 6. Lightning as a standard USB sound card

iOS 10.3.3 contains a USB Audio Class 2 *device* driver (`AppleUSBDeviceAudio`) used for
Interdevice Audio (IDAM). `IDAMCapable` is `true` on the 5c. Apple documents audio flowing
from the iPhone to the Mac ([Audio MIDI Setup guide](https://support.apple.com/guide/audio-midi-setup/set-up-audio-devices-ams59f301fda/mac),
[Cult of Mac](https://www.cultofmac.com/how-to/how-to-record-digital-audio-from-your-iphone-to-your-mac-with-idam)).
The firmware's configuration list names both `USBAudio2StreamIN` and `USBAudio2StreamOUT`,
which would allow Mac to iPhone. We switched the phone into IDAM and read its descriptors
(experiment E1 in [TESTING.md](TESTING.md)): `StreamOUT` has only alternate setting 0 with
**no endpoints**. Host-to-phone audio is not implemented.

The iPod-style configuration 2 is also USB audio, class 1, again phone-to-host only.

Remaining idea, speculative: `IOUSBDeviceFamily` lets privileged processes define their
own device functions. A custom UAC function would need isochronous OUT endpoints from
userspace. Nobody appears to have done this on iOS.

## 7. Audio output

- `mediaserverd` owns the Cirrus codec (`cs42l81`). Apps reach the jack with RemoteIO or
  AudioQueue; routing to headphones is automatic when a plug is present.
- We use RemoteIO: 16-bit stereo in, a pull callback, 23 ms buffers.
- `UIBackgroundModes = audio` keeps an app running while it plays with the screen locked.
- Sender and receiver clocks differ by tens of ppm, so without correction any buffer
  eventually empties or fills. `pr_engine` resamples by a tiny controlled ratio.

## 8. Codecs, quality, latency, power

| Route | Codec | Rate | Latency | Notes |
|---|---|---|---|---|
| A2DP | SBC, bitpool 2-53 | up to 328 kbit/s at 44.1 kHz joint stereo | 100-300 ms, set by our buffer | Mandatory codec, always available |
| A2DP | AAC-LC | up to 320 kbit/s | similar | Galaxy phones and Macs prefer it. iOS can decode it with AudioConverter; patent-encumbered decoders need not be bundled |
| A2DP | aptX, LDAC | - | - | aptX needs a licence. LDAC has no official decoder. Skip |
| AirPlay 1 | ALAC | lossless 44.1/16 | ~2 s | |
| PCM/TCP | none | 1.4 Mbit/s | ~200 ms now, tunable | |

Power on this phone is unmeasured. Expect Bluetooth to beat Wi-Fi clearly.

## 9. Controls

- **AVRCP:** BTstack has controller (play, pause, skip) and target (absolute volume) roles.
- **EarPods buttons:** `MPRemoteCommandCenter` delivers inline-button events to the app that
  owns Now Playing. They can then be forwarded over AVRCP or DACP.
- **Multipoint:** the BCM4334 allows several ACL links; two paired sources with one playing
  is a host-side policy. Later.
- **Microphone:** needs HFP hands-free with SCO audio. On Broadcom UART parts SCO is often
  routed to PCM pins rather than HCI, so it may need vendor commands. Speculative.

## 10. Toolchain

- Clang 21 (Xcode 27.3) still generates `armv7`; its linker still links it.
- The [theos 10.3 SDK](https://github.com/theos/sdks) `.tbd` files list `i386, x86_64`, which
  modern `ld` takes to mean *simulator*. Removing those archs fixes it.
- That SDK also omits armv7 helpers such as `___divdi3` and `_objc_msgSend_stret`. Small
  hand-written stubs in `toolchain/stubs` supply them.
- Modern `ld` **drops the Thumb bit** from `LC_MAIN` and from function pointers in data.
  Thumb code then runs in ARM state and crashes. Building with `-marm` avoids it.
- Fat Swift runtimes are avoided completely; the current app is about 60 KB.

## 11. Jailbreak and storage

- [Socket](https://github.com/staturnzz/socket) 1.3 remounts `/` read-write, patches AMFI
  and the sandbox, and runs `launchctl load /Library/LaunchDaemons` on every jailbreak.
  A daemon there therefore starts again after re-jailbreaking.
- `/` has 53,551,104 bytes free of 2.79 GB (measured over lockdown). Apps installed through
  `installd` live in `/var/containers`, which has about 8.5 GB. Use that for everything
  except a small daemon, if one is needed.
- Socket's setup unloads `com.openssh.sshd.plist` and reloads the directory, so OpenSSH is
  an expected companion. It is not installed on the test phone.

## 12. Licensing

- **BTstack:** BSD-style plus clause 4, "solely for personal benefit and not for any
  commercial purpose". That is not open source by the OSI definition and is incompatible
  with GPL code. This repository keeps its own code under MIT and fetches BTstack at build
  time. **Binaries that include BTstack may only be used non-commercially.**
- **AirFloat:** BSD-2-Clause. Attribution required, no other limits.
- **Apple SDK:** not redistributed.
- Combining BTstack with GPL projects (UxPlay, shairplay's playfair) is ruled out.
