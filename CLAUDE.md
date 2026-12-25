# lib5cdac: instructions for agents

Read ROADMAP.md for what is next and FINDINGS.md for what is proven.

## Keep the record current

- Commit each working step on its own. Do not let finished work sit uncommitted.
- In the same commit as an experiment, update TESTING.md and CHANGELOG.md, FINDINGS.md if the
  evidence changed, and ROADMAP.md if the next step changed. Record failures too.
- Never write "verified on hardware" unless it ran on the iPhone 5c.

## Phone safety

- Ask before anything destructive, hard to reverse, or able to affect boot.
- No restore, erase, re-jailbreak or Apple ID sign-in. Preserve apps, Spotify and theming.
- Do not touch the jailbreak's tweak injection, overwrite system binaries, or install
  stashing tweaks.
- Measure free space on `/` and `/var` before installing. `/` has about 11 MB
  usable: put nothing more there.
- After any Bluetooth experiment, give the chip back to iOS and check that it works.

## Repository safety

- No device identifiers, addresses, logs, keys, Apple files or closed packages. Local values
  go in `private/`, dependencies in `third_party/`, output in `build/`; all are ignored.
- `k7vinilstorage/Ipod-Bt-Reciver` has no licence for its own code: use facts, copy nothing.
- The repository is public. Check every commit for the items above before pushing.

## Layout

- `src/bt/`: `5cdacd`. `serve` supervises, `stack` runs BTstack, one JSON line per event on
  `/var/run/lib5cdac.sock`. `src/app/`: the app. `src/core/`: engine, EQ, audio output.
- On the phone the service is in `/var/lib5cdac`; only its launchd plist is on `/`.
- README screenshots are in `docs/images/` and were approved by the owner. New ones can show
  device names: keep them in `build/` until the owner agrees.

## Code

- C and Objective-C, no Swift. Build with `-marm`; see BUILD.md.
- `src/core/pr_engine.c` is portable and host-tested: run `make test` after changing it.
