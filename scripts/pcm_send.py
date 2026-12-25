#!/usr/bin/env python3
"""Send PCM to PocketReceiver and print its status lines.

  pcm_send.py --tone 1000 --secs 20           test tone
  pcm_send.py song.wav                        16-bit stereo WAV
  ffmpeg -i x.flac -f s16le -ar 44100 -ac 2 - | pcm_send.py --rate 44100 -
"""
import argparse, math, socket, struct, sys, threading, time, wave
ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
ap.add_argument("file", nargs="?"); ap.add_argument("--tone", type=float); ap.add_argument("--secs", type=float, default=10)
ap.add_argument("--level", type=float, default=-30, help="tone level, dBFS"); ap.add_argument("--rate", type=int, default=44100)
ap.add_argument("--host", default="127.0.0.1"); ap.add_argument("--port", type=int, default=7790)
a = ap.parse_args()

def tone():
    amp, n, end = 32767 * 10 ** (a.level / 20), 0, int(a.secs * a.rate)
    while n < end:
        yield b"".join(struct.pack("<hh", v, v) for v in (round(amp * math.sin(2 * math.pi * a.tone * (n + i) / a.rate)) for i in range(1024)))
        n += 1024
def wav():
    w = wave.open(a.file); assert (w.getnchannels(), w.getsampwidth()) == (2, 2), "need 16-bit stereo"
    a.rate = w.getframerate()
    while d := w.readframes(1024): yield d
def pipe():
    while d := sys.stdin.buffer.read(4096): yield d

src = tone() if a.tone else pipe() if a.file == "-" else wav()
first = next(src)
s = socket.create_connection((a.host, a.port), 5); s.setsockopt(socket.IPPROTO_TCP, socket.TCP_NODELAY, 1)
def rx():
    try:
        for line in s.makefile(): print(line, end="", flush=True)
    except OSError: pass
reader = threading.Thread(target=rx, daemon=True); reader.start()
s.sendall(b"PRP1" + struct.pack("<II", a.rate, 0) + first)
sent = len(first) // 4
t0 = time.time()
for d in src:
    s.sendall(d); sent += len(d) // 4
    if a.file != "-":                        # stay at most 0.5 s ahead of real time
        time.sleep(max(0, sent / a.rate - (time.time() - t0) - 0.5))
s.shutdown(socket.SHUT_WR); reader.join(30); print(f"sent {sent} frames ({sent / a.rate:.1f} s)", file=sys.stderr)
