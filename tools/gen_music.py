#!/usr/bin/env python3
"""Generate short, seamless chiptune loops for the bundled GlyphForge demos.

Standard library only (wave, struct, math, random, os, sys).  Every track is a
16-bit mono 22050 Hz PCM WAV that is exactly 6 seconds long -- the shortest
length the authoring notes allow -- so the whole set stays small.  The melodies
are rendered from simple square/triangle oscillators with per-note envelopes
that reach silence at note boundaries, which makes the loop point seamless.

Usage:
    python tools/gen_music.py                 # every track in the data table
    python tools/gen_music.py games/emberfall # only tracks under that folder
    python tools/gen_music.py games/emberfall games/tutorial

Run it from the repository root.  The output paths are relative to the repo
root, so music always lands next to the scenario that references it.
"""

import math
import os
import random
import struct
import sys
import wave

SAMPLE_RATE = 22050
LOOP_SECONDS = 6.0
TOTAL_SAMPLES = int(round(SAMPLE_RATE * LOOP_SECONDS))
PEAK_AMPLITUDE = 0.30          # quiet-ish: full scale would be 1.0
NOISE_SEED = 20261129          # fixed seed keeps the build byte-for-byte stable

# ---------------------------------------------------------------- oscillators


def osc_square(phase, duty=0.5):
    """A naive square wave; duty < 0.5 sounds thinner/older."""
    return 1.0 if (phase % 1.0) < duty else -1.0


def osc_triangle(phase, duty=0.5):
    p = phase % 1.0
    return 4.0 * p - 1.0 if p < 0.5 else 3.0 - 4.0 * p


def osc_sine(phase, duty=0.5):
    return math.sin(2.0 * math.pi * phase)


OSCILLATORS = {"square": osc_square, "triangle": osc_triangle, "sine": osc_sine}


def note_envelope(t, duration, attack=0.010, release=0.060, decay=2.2):
    """Plucked ADSR-ish envelope.  0.0 at the first and last sample of a note."""
    if t < 0.0 or t > duration:
        return 0.0
    a = min(attack, duration * 0.4)
    r = min(release, duration * 0.4)
    if t < a:
        value = t / a
    else:
        value = 0.30 + 0.70 * math.exp(-decay * (t - a) / max(duration - a, 1e-9))
    if r > 0.0 and t > duration - r:
        value *= max(0.0, (duration - t) / r)
    return value


def add_note(buffer, start, duration, freq, amplitude, oscillator, duty=0.5,
             attack=0.010, release=0.060, decay=2.2):
    start_sample = int(round(start * SAMPLE_RATE))
    count = int(round(duration * SAMPLE_RATE))
    if count <= 0 or freq <= 0.0:
        return
    for k in range(count):
        index = start_sample + k
        if index < 0 or index >= TOTAL_SAMPLES:
            break
        t = k / SAMPLE_RATE
        env = note_envelope(t, duration, attack, release, decay)
        if env <= 0.0:
            continue
        buffer[index] += amplitude * env * oscillator(freq * t, duty)


def add_kick(buffer, start, amplitude=0.10):
    """A soft sine thump; used sparingly as a chiptune 'drum'."""
    start_sample = int(round(start * SAMPLE_RATE))
    count = int(round(0.12 * SAMPLE_RATE))
    for k in range(count):
        index = start_sample + k
        if index < 0 or index >= TOTAL_SAMPLES:
            break
        t = k / SAMPLE_RATE
        env = math.exp(-28.0 * t)
        freq = 44.0 + 55.0 * math.exp(-30.0 * t)
        buffer[index] += amplitude * env * math.sin(2.0 * math.pi * freq * t)


def add_hat(buffer, start, rng, amplitude=0.020):
    """A tiny seeded noise tick (deterministic thanks to the fixed seed)."""
    start_sample = int(round(start * SAMPLE_RATE))
    count = int(round(0.035 * SAMPLE_RATE))
    for k in range(count):
        index = start_sample + k
        if index < 0 or index >= TOTAL_SAMPLES:
            break
        t = k / SAMPLE_RATE
        buffer[index] += amplitude * math.exp(-95.0 * t) * rng.uniform(-1.0, 1.0)


# --------------------------------------------------------------------- theory

SCALES = {
    "major": (0, 2, 4, 5, 7, 9, 11),
    "minor": (0, 2, 3, 5, 7, 8, 10),
    "harmonic_minor": (0, 2, 3, 5, 7, 8, 11),
    "dorian": (0, 2, 3, 5, 7, 9, 10),
    "phrygian": (0, 1, 3, 5, 7, 8, 10),
}


def scale_degree_midi(root, scale_name, degree):
    """Map a (possibly negative or > 6) scale degree to a MIDI note number."""
    steps = SCALES[scale_name]
    octave, index = divmod(degree, len(steps))
    return root + 12 * octave + steps[index]


def midi_to_hz(note):
    return 440.0 * (2.0 ** ((note - 69) / 12.0))


# ----------------------------------------------------------------- data table
# Each entry describes one loop.  "melody" is a list of (scale_degree, beats);
# None is a rest.  "chords" lists one chord-root scale degree per bar.  Tempo is
# derived so every loop lasts exactly LOOP_SECONDS: bpm = total_beats * 10.

TRACKS = [
    {
        # Sombre title theme: D natural minor, 2 bars of 4/4 at 80 bpm.
        "file": "games/emberfall/music/title.wav",
        "root": 50, "scale": "minor", "bars": 2, "beats_per_bar": 4,
        "chords": [0, 5],
        "melody": [(4, 2), (2, 1), (0, 1), (5, 2), (2, 2)],
        "bass": "long", "arp": True, "kick": False,
        "lead_osc": "square", "lead_duty": 0.125,
    },
    {
        # Warm waltzing village: C major, 4 bars of 3/4 at 120 bpm.
        "file": "games/emberfall/music/village.wav",
        "root": 48, "scale": "major", "bars": 4, "beats_per_bar": 3,
        "chords": [0, 3, 4, 0],
        "melody": [(4, 1), (2, 1), (0, 1), (5, 1), (3, 1), (0, 1),
                   (6, 1), (4, 1), (1, 1), (4, 2), (2, 1)],
        "bass": "half", "arp": True, "kick": True,
        "lead_osc": "square", "lead_duty": 0.5,
    },
    {
        # Mysterious woods: A dorian, 3 bars of 3/4 at 90 bpm.
        "file": "games/emberfall/music/forest.wav",
        "root": 45, "scale": "dorian", "bars": 3, "beats_per_bar": 3,
        "chords": [0, 3, 6],
        "melody": [(7, 1.5), (4, 1.5), (5, 1.5), (3, 1.5),
                   (6, 1), (1, 1), (3, 1)],
        "bass": "long", "arp": True, "kick": False,
        "lead_osc": "triangle", "lead_duty": 0.5,
    },
    {
        # Ominous ruins: D harmonic minor, 2 bars of 4/4 at 80 bpm.
        "file": "games/emberfall/music/ruins.wav",
        "root": 50, "scale": "harmonic_minor", "bars": 2, "beats_per_bar": 4,
        "chords": [0, 3],
        "melody": [(0, 2), (2, 1), (1, 1), (5, 2), (3, 2)],
        "bass": "long", "arp": False, "kick": False,
        "lead_osc": "square", "lead_duty": 0.125,
    },
    {
        # Driving battle loop: E minor, 4 bars of 4/4 at 160 bpm.
        "file": "games/emberfall/music/battle.wav",
        "root": 52, "scale": "minor", "bars": 4, "beats_per_bar": 4,
        "chords": [0, 5, 6, 4],
        "melody": [
            (0, 0.5), (7, 0.5), (4, 0.5), (7, 0.5),
            (0, 0.5), (7, 0.5), (4, 0.5), (7, 0.5),
            (5, 0.5), (2, 0.5), (0, 0.5), (2, 0.5),
            (5, 0.5), (2, 0.5), (0, 0.5), (2, 0.5),
            (6, 0.5), (3, 0.5), (1, 0.5), (3, 0.5),
            (6, 0.5), (3, 0.5), (1, 0.5), (3, 0.5),
            (4, 0.5), (1, 0.5), (6, 0.5), (1, 0.5),
            (4, 0.5), (1, 0.5), (6, 0.5), (1, 0.5),
        ],
        "bass": "pulse", "arp": False, "kick": True, "hat": True,
        "lead_osc": "square", "lead_duty": 0.25,
    },
    {
        # Bright tutorial garden: F major, 4 bars of 3/4 at 120 bpm.
        "file": "games/tutorial/music/garden.wav",
        "root": 53, "scale": "major", "bars": 4, "beats_per_bar": 3,
        "chords": [0, 3, 4, 0],
        "melody": [(4, 1), (2, 1), (0, 1), (5, 1), (3, 1), (0, 1),
                   (6, 1), (4, 1), (1, 1), (2, 1), (0, 2)],
        "bass": "half", "arp": True, "kick": True,
        "lead_osc": "square", "lead_duty": 0.5,
    },
]


# -------------------------------------------------------------------- render


def render_track(spec):
    """Render one loop and return a list of floats in [-1, 1]."""
    bars = spec["bars"]
    beats_per_bar = spec["beats_per_bar"]
    total_beats = bars * beats_per_bar
    beat_seconds = LOOP_SECONDS / total_beats

    melody = spec["melody"]
    melody_beats = sum(beats for _degree, beats in melody)
    if abs(melody_beats - total_beats) > 1e-9:
        raise ValueError(
            "%s: melody is %.2f beats but the loop is %d beats"
            % (spec["file"], melody_beats, total_beats))
    if len(spec["chords"]) != bars:
        raise ValueError("%s: expected one chord per bar" % spec["file"])

    buffer = [0.0] * TOTAL_SAMPLES
    root = spec["root"]
    scale = spec["scale"]
    lead = OSCILLATORS[spec["lead_osc"]]
    lead_duty = spec["lead_duty"]
    # Deterministic per-file seed (Python's hash() is randomised per process).
    rng = random.Random(NOISE_SEED + sum(spec["file"].encode("utf-8")) % 100000)

    # --- melody voice -----------------------------------------------------
    cursor = 0.0
    for degree, beats in melody:
        duration = beats * beat_seconds
        if degree is not None:
            midi = scale_degree_midi(root, scale, degree)
            add_note(buffer, cursor * beat_seconds, duration,
                     midi_to_hz(midi), amplitude=0.17,
                     oscillator=lead, duty=lead_duty)
        cursor += beats

    # --- bass voice, one chord per bar -----------------------------------
    bass_mode = spec["bass"]
    for bar, chord_degree in enumerate(spec["chords"]):
        bar_start = bar * beats_per_bar * beat_seconds
        bass_midi = scale_degree_midi(root - 12, scale, chord_degree)
        bass_freq = midi_to_hz(bass_midi)
        if bass_mode == "long":
            add_note(buffer, bar_start, beats_per_bar * beat_seconds,
                     bass_freq, amplitude=0.11, oscillator=osc_triangle,
                     attack=0.02, release=0.12, decay=0.7)
        elif bass_mode == "half":
            half = beats_per_bar / 2.0
            for i in range(2):
                add_note(buffer, bar_start + i * half * beat_seconds,
                         half * beat_seconds, bass_freq, amplitude=0.10,
                         oscillator=osc_triangle, release=0.10, decay=1.0)
        else:  # "pulse": a note on every beat
            for beat in range(beats_per_bar):
                add_note(buffer, bar_start + beat * beat_seconds,
                         0.80 * beat_seconds, bass_freq, amplitude=0.09,
                         oscillator=osc_triangle, release=0.06, decay=1.4)

    # --- soft chord arpeggio ---------------------------------------------
    if spec.get("arp"):
        for bar, chord_degree in enumerate(spec["chords"]):
            bar_start = bar * beats_per_bar * beat_seconds
            steps = [chord_degree, chord_degree + 2,
                     chord_degree + 4, chord_degree + 2]
            half_beat = 0.5 * beat_seconds
            for i in range(beats_per_bar * 2):
                degree = steps[i % len(steps)]
                midi = scale_degree_midi(root, scale, degree)
                add_note(buffer, bar_start + i * half_beat,
                         0.40 * beat_seconds, midi_to_hz(midi),
                         amplitude=0.045, oscillator=osc_triangle,
                         attack=0.006, release=0.04, decay=2.6)

    # --- drums ------------------------------------------------------------
    if spec.get("kick"):
        for beat in range(total_beats):
            if beat % 2 == 0 or beats_per_bar == 3:
                add_kick(buffer, beat * beat_seconds, amplitude=0.08)
    if spec.get("hat"):
        for beat in range(total_beats):
            add_hat(buffer, (beat + 0.5) * beat_seconds, rng, amplitude=0.016)

    # --- normalise and guarantee a clean loop seam -----------------------
    peak = max(abs(sample) for sample in buffer)
    if peak > 0.0:
        scale_factor = PEAK_AMPLITUDE / peak
        buffer = [sample * scale_factor for sample in buffer]
    return buffer


def write_wav(path, samples):
    os.makedirs(os.path.dirname(path) or ".", exist_ok=True)
    frames = bytearray()
    for sample in samples:
        value = int(round(max(-1.0, min(1.0, sample)) * 32767.0))
        frames += struct.pack("<h", value)
    with wave.open(path, "wb") as wav:
        wav.setnchannels(1)
        wav.setsampwidth(2)
        wav.setframerate(SAMPLE_RATE)
        wav.writeframes(bytes(frames))


def main(argv):
    repo_root = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
    selected = [os.path.normpath(os.path.abspath(arg)) for arg in argv]

    written = []
    for spec in TRACKS:
        absolute = os.path.join(repo_root, spec["file"])
        if selected and not any(
                absolute == folder or absolute.startswith(folder + os.sep)
                for folder in selected):
            continue
        buffer = render_track(spec)
        write_wav(absolute, buffer)
        written.append((absolute, os.path.getsize(absolute)))
        print("wrote %-44s %8d bytes  (%.1f s)"
              % (os.path.relpath(absolute, repo_root).replace(os.sep, "/"),
                 written[-1][1], LOOP_SECONDS))

    if not written:
        print("no tracks matched; the data table knows:")
        for spec in TRACKS:
            print("  " + spec["file"])
        return 1

    total = sum(size for _path, size in written)
    print("%d track(s), %.2f MB total" % (len(written), total / 1000000.0))
    return 0


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))
