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

## Host tests

`make test`: all pass. Ten simulated minutes at ±300 ppm clock error with no underruns;
resampler residual −92.1 dB at 1 kHz and −89.2 dB at 10 kHz.
