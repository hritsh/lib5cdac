# Build

Needs a Mac with Xcode (tested: Xcode 27.3), `python3`, and
`brew install ldid-procursus libimobiledevice`.

```sh
scripts/setup-toolchain.sh   # iOS 10.3 SDK into ~/Developer/lib5cdac-toolchain
scripts/fetch-deps.sh        # pinned dependencies
make test                    # engine and EQ tests, run on the Mac
make deb app                 # the service package and the app
make install                 # both, over USB
```

There are two parts:

| Part | What | Where on the phone |
|---|---|---|
| `io.github.hritsh.5cdacd` (.deb) | Bluetooth service, `5cdacd` | `/var/lib5cdac`, plus one small launchd plist on `/` |
| `lib5cdac` (.ipa) | The app | `/var/containers`, like any user app |

The phone needs AppSync Unified (for the ad-hoc signed app) and root SSH over USB for the
service. `scripts/phone.sh` reads its SSH settings from the untracked `private/` folder.
`ideviceinstaller` is found on `PATH`, or set `IDEVICEINSTALLER` in `private/env`.

## Remove

Switch the receiver off, then:

```sh
scripts/phone.sh 'dpkg -r io.github.hritsh.5cdacd'
scripts/device.sh uninstall io.github.hritsh.lib5cdac
```

Pairings and the last EQ stay in `/var/mobile/Library/lib5cdac`; delete that folder too if you
want nothing left. If Bluetooth is ever stuck, reboot: the receiver never starts by itself
after a reboot.

## Debugging

`5cdacd` also has `probe` (read only), `chip` (start the chip and give it back), `tone` and
`restore` (reload iOS's Bluetooth). A `--log` capture contains Bluetooth addresses and device
names: never publish one.

## Why the build looks odd

- **`-marm` is required.** The current linker drops the Thumb bit from armv7 function
  pointers, so Thumb code crashes on launch with `EXC_ARM_DA_ALIGN`.
  `scripts/check_macho.py` fails the build if Thumb functions appear.
- The setup script removes `i386`/`x86_64` from the SDK's `.tbd` files. Otherwise the linker
  treats the SDK as a simulator.
- `toolchain/stubs/` supplies symbols the current tools no longer resolve for armv7.
- The app links `-lgcc_s.1` for the armv7 exception symbols (`__Unwind_SjLj_*`).
- The app is an .ipa because iOS does not register an app that is linked from `/Applications`
  to `/var`, and `/` has no room for it.

`pr_airplay`, `pr_pcm_server`, `pcm_send.py` and `patches/` belong to the parked AirPlay and USB
tests. Nothing builds them now.
