# Build

Needs an Apple silicon or Intel Mac with Xcode (tested: Xcode 27.3), `python3`, and
`brew install ldid-procursus libimobiledevice`.

```sh
scripts/setup-toolchain.sh   # iOS 10.3 SDK into ~/Developer/pocketreceiver-toolchain
scripts/fetch-deps.sh        # pinned AirFloat and BTstack, plus our patches
make test                    # engine tests, run on the Mac
make ipa                     # build/PocketReceiver.ipa
make install                 # over USB
make run                     # needs the 10.3 developer image mounted
make bt                      # build/prbt, the Bluetooth daemon (non-commercial, see README)
```

The phone needs a jailbreak that accepts ad-hoc signatures for installs (AppSync Unified).
`ideviceinstaller` is found on `PATH`, or set `IDEVICEINSTALLER` in the untracked `private/env`.
The app installs on the user partition and uses nothing on `/`.

Send audio over USB: run `scripts/device.sh tunnel`, then use `scripts/pcm_send.py`.

## Why the build looks odd

- **`-marm` is required.** The current linker drops the Thumb bit from armv7 function
  pointers, so Thumb code crashes on launch with `EXC_ARM_DA_ALIGN`.
  `scripts/check_macho.py` fails the build if Thumb functions appear.
- The setup script removes `i386`/`x86_64` from the SDK's `.tbd` files. Otherwise the linker
  treats the SDK as a simulator.
- `toolchain/stubs/` supplies symbols the current tools no longer resolve for armv7.
- Do not define `NDEBUG` for AirFloat: some of its asserts have side effects.

Remove everything: `scripts/device.sh uninstall io.github.hritsh.pocketreceiver`.
