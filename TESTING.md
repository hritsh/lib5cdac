# Experiment log

Phone: iPhone 5c, iOS 10.3.3 (14G60), jailbroken, connected by USB. Mac: M1 Pro.
Identifiers and raw logs stay out of this file.

## E0 — What does the phone expose? (2026-12-25)

- **Hypothesis:** the Bluetooth chip is reachable through Apple's UART kernel control.
- **Source:** BTstack's old iOS port; 10.3.3 firmware (SHA-1 checked).
- **Method:** read the IORegistry over USB; inspected the decompressed kernel, `BTServer`
  and `BlueTool` on the Mac. Read only.
- **Expected / actual:** as expected. Serial client at 3 Mbaud; both
  `com.apple.uart.bluetooth` and the Skywalk variant registered; `BTServer` has A2DP source only.
- **Reverted:** nothing changed.
- **Next:** open the control from a root process.

## E1 — Interdevice Audio as a USB DAC (2026-12-25)

- **Hypothesis:** enabling IDAM gives the Mac an audio output into the phone.
- **Method:** setting it through lockdown had no effect; the `com.apple.idamd` service worked.
- **Expected:** an isochronous OUT endpoint. **Actual:** the new USB configuration has a
  host-to-phone interface with one setting and no endpoints. Disproven.
- **Reverted:** yes, checked: IDAM inactive, original five configurations back.

## E2 — Does our armv7 code run? (2026-12-25)

- **Hypothesis:** Xcode 27 can still build for the 5c.
- **Actual:** installed, then crashed at launch: `SIGBUS`, `EXC_ARM_DA_ALIGN`, in `main`.
  Cause: the linker drops the Thumb bit. Building with `-marm` fixed it.
- **Reverted:** no. The app stays installed; uninstall command in BUILD.md.

## E3 — PCM over USB to the speaker (2026-12-25)

- **Method:** `iproxy` tunnel, `pcm_send.py` sending a tone at −30 dBFS.
- **Actual:** route Speaker, 44100 Hz, 0 underruns, 0 drops, peak 1037 (correct for the
  level). The Mac's microphone heard the 1870 Hz tone about 30 dB above nearby frequencies.
- **Errors fixed:** peak meter always read 0; sender backpressure sat above the drift
  loop's target.
- **Not covered:** headphone jack, long runs, locked screen. The backpressure fix has only
  had a 1 s send since.

## E4 — AirPlay 1 from a scripted sender (2026-12-25, open)

- **Hypothesis:** AirFloat's library works on iOS 10 as a Wi-Fi baseline.
- **Method:** the app starts RAOP on port 5000; pyatv streams a tone.
- **Actual:** the Mac sees the service. ANNOUNCE first failed because the library always
  answered `CSeq: 0`; patched. Now ANNOUNCE succeeds and SETUP gets no reply. No sound.
- **Evidence so far:** no crash report from the failure. pyatv announces `L16/44100/2`,
  not Apple Lossless.
- **Second attempt:** the library had no L16 decoder, so I added one, plus a 415 reply for
  unsupported codecs. SETUP still gets no reply and there is still no sound, so the missing
  decoder was not the only cause.
- **Parked:** Bluetooth comes first (see ROADMAP.md). To resume, find out whether the app
  crashes or deadlocks in SETUP.

## E5 — Root shell (2026-12-25, done)

- **Hypothesis:** Saurik's OpenSSH 6.7p1-13 gives a root shell over USB.
- **Method:** the owner installed it with Zebra; connected through `iproxy`.
- **Actual:** the port opens but no SSH banner arrives. Each attempt leaves a launchd report:
  "This daemon/service is not allowed to execute." OpenSSH does not start under the Socket
  jailbreak. [Socket issue 5](https://github.com/staturnzz/socket/issues/5) reports the same
  and suggests Dropbear.
- **Reverted:** not needed; Dropbear depends on the OpenSSH package.
- **Next:** LukeZGD's Dropbear 1.0.3 (contains armv7; SHA-256 matches its repo manifest). Its
  description says Wi-Fi access is off, but its launchd plist listens on every interface.
  Keep Wi-Fi off until it is bound to localhost and passwords are changed.
- **Result:** Dropbear works. Afterwards: bound to 127.0.0.1 (USB only), key login only,
  both default passwords changed. Password login was checked and is refused. The original
  plist is kept in `/var/root/dropbear.plist.orig`.
- **Space:** `/` now has 38 MB free, of which `df` reports 11 MB as available. Add nothing
  more there without checking.

## E6 — Run the Bluetooth chip with our own code (2026-12-25, done)

- **Hypothesis:** as root, we can stop Apple's daemons, start the chip with `BlueTool`, drive
  it with BTstack over the UART kernel control, and give it back.
- **Source:** BTstack's old iOS port.
- **Probe:** `5cdacd probe` (read only) found both kernel controls, the address and 3,000,000 baud.
- **First run:** the control opened, HCI Reset got no reply, and after about 16 tries the write
  blocked. The blocked process also ignored SIGTERM; after SIGKILL the parent restored iOS's
  daemons as designed.
- **Cause:** the chip was asleep. The old port holds `/dev/btwake` open while it sends; ours
  did not. Writes are now non-blocking too, and the parent force-stops after 6 s.
- **Second run:** full HCI start in 0.19 s. HCI 7 (Bluetooth 4.0), LMP subversion 0x2203,
  Broadcom, ACL buffers 8 x 1021 bytes. `BTServer` and `BlueTool` were running again after.
- **Not checked:** that iOS's own Bluetooth still pairs and connects afterwards.
- **Next:** E7, receive audio.

## E7 — Receive audio from a phone (2026-12-25, done)

- **Hypothesis:** BTstack's A2DP sink plays music from a Galaxy Z Flip 6 on the 5c.
- **Attempt 1:** found and connected, but pairing timed out after 32 s (status 0x05). BTstack
  does not accept pairing on its own by default. Fixed with `gap_ssp_set_auto_accept(1)`.
- **Attempt 2:** paired, connected, SBC 44.1 kHz joint stereo, bitpool 53, volume slider
  followed. 45 s streamed with 0 packets lost and 0 frames dropped, played to the end by the
  app. **Nothing was heard.**
- **Why:** decoding the captured packets on the Mac showed digital silence in the first stream
  except two short sounds. Real music (about -20 dBFS) came in the second stream, when the
  app had already frozen: a thread dump showed the audio thread blocked in `NSLog`, writing to
  the unread console left by `idevicedebug`. The app now closes that console at launch.
- **Attempt 3:** paired and streamed 33 s, 0 packets lost, still silent: the app was not
  accepting connections. It was idle, and iOS probably suspended it; not investigated.
- **Change:** the daemon now plays the audio itself and needs no app. `5cdacd tone` played
  1870 Hz with 0 underruns, and the Mac's microphone heard it about 25 dB above the room.
- **Attempt 4: works.** The Flip reconnected with its stored key and played music. The owner
  heard it from the speaker and then through headphones in the jack ("working perfectly").
  The log agrees: route changed from Speaker to Headphones, 0 packets lost, 0 underruns,
  0 frames dropped, about 5% CPU for the daemon.
- **Seen in the log, not audible:** after a stream restarts, the drift correction swings to
  about 4800 ppm and the buffer dips to 3600 of 8192 frames. Needs tuning before long runs.
- **Not covered:** long sessions, locked screen, latency, other sources, range.

## E8 — A service that starts on demand (2026-12-25, done)

- **Hypothesis:** launchd can start `5cdacd` when the app connects, and iOS always gets its
  Bluetooth back, even after a crash.
- **Method:** a launchd job with a unix socket. A supervisor runs the Bluetooth code in a child
  process and reloads iOS's daemons whenever that child ends. Processes were killed on purpose.
- **Actual:** launchd runs our binary from `/var`. Turning on and off works; about 10 s after
  off, nothing of ours is running and `BTServer` and `BlueTool` are. Killing both of our
  processes also gave Bluetooth back.
- **Crash restart:** killing only the Bluetooth process restarted it in about 6 s, in four of
  five launchd runs. The first run stayed off with an error instead. Not explained; it may have
  used up its retries, which are limited on purpose.
- **Not checked:** that iOS's own Bluetooth pairs and connects afterwards; a phone reboot.

## E9 — Pairing, track info and media controls (2026-12-25, done)

- **Pairing:** a Mac asked to pair. The app showed the six-digit code. Refusing gave the Mac an
  error; allowing paired it and it streamed. It was unpaired again on both sides.
- **Reconnect:** the Flip reconnected by itself after the receiver was turned on.
- **Track info and cover art:** both arrive from the Flip. Covers are 200 x 200 JPEG, about 15 KB.
  BTstack's "track info complete" event never came because its list size is off by one, so we
  wait 60 ms after the last field instead.
- **Controls:** play, pause and next work from the app's service. iOS's toggle command, the one
  an EarPods button should send, paused and resumed the Flip. **No physical EarPods press yet.**
- **Errors fixed:** the MediaRemote handler needs a running main run loop and must return a
  retained array, or the process crashes.
- **Drift:** small with the Flip. With the Mac it reached the 3000 ppm limit at the start, with
  about 311 ms buffered. Not followed further.

## E10 — App and package (2026-12-25, done)

- **Attempt 1:** app stored in `/var` and linked from `/Applications`. iOS did not register it,
  nor an app whose executable is a link.
- **Attempt 2, works:** the app is a normal .ipa; the .deb holds the service. Only its launchd
  plist is on `/`.
- **Checked on the phone:** deck, meters, EQ and pairing screens, by screenshot. An EQ setting
  was accepted by the service. **Its sound was not judged by ear.**
- **Uninstall:** `dpkg -r` removed the service, plist and launchd job.
- **CPU while playing with the app open:** Bluetooth process 4 to 5%, `mediaserverd` 1 to 2%, app
  about 1%, `backboardd` (screen drawing) about 8%. Memory: 3.7 MB plus 2.4 MB for the service.
  With the app off screen it disconnects from the service; CPU was not measured in that state.
- **Not covered:** battery life, saving and deleting presets by touch, unplugging headphones,
  phone calls or alarms during playback.

## E11 — No track info from a Mac (2026-12-25, done)

- **Seen:** music from a Mac plays, but the app shows no title or cover. The Flip sends both.
- **Hypothesis:** macOS does not accept our request for "all fields" (a count of zero).
- **Method:** packet capture on the 5c, then the same with every field named. Mac's own log.
- **Actual:** **hypothesis wrong.** The Mac ignored both forms, reported track "none" and length 0,
  yet answered every other request and opened the cover art channel. The player was paused during
  both captures; it was also empty earlier while music played.
- **Cause:** the Mac's log shows our request arriving, and its Bluetooth service asking only for the
  playback state. The service's binary imports no call that reads titles.
- **Reverted:** yes, the code change was dropped. Nothing on the 5c can fix this; it would need a
  helper program on the Mac.

## E12 — Another device takes over (2026-12-25, done)

- **Goal:** like wireless earbuds: with one device connected, connecting from another approved
  device switches to it.
- **Change:** the 5c now answers calls while connected, from approved devices only. The caller takes
  over once its link is encrypted, which proves it has the pairing key. The old device is then
  disconnected and may not connect again for 5 s, so two devices cannot fight.
- **Attempt 1:** the Mac took over from the Flip but its audio never opened. The capture shows why:
  the Flip needed 224 ms to disconnect, the Mac asked for a free audio slot after 58 ms, was told
  "in use" and gave up.
- **Attempt 2, works:** the 5c offers two audio slots and plays only the current device's. The Mac
  took over from the Flip four times out of four, twice while the Flip played. Mac sounds then
  came through (checked with the level meter).
- **Seen, not a fault:** starting Spotify on the Flip moved the Spotify session there, so the Mac's
  Spotify showed "playing" but sent silence.
- **Not covered:** a phone taking over from the Mac (same code, needs a tap on the phone), an
  unapproved device calling while connected, and the battery cost of listening for calls.

## Host tests

`make test`: all pass. Ten simulated minutes at ±300 ppm clock error with no underruns;
resampler residual −92.1 dB at 1 kHz and −89.2 dB at 10 kHz.
