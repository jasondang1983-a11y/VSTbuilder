#!/usr/bin/env python3
"""
Exact Python DSP mirror of SunoStemPolish.vst3 (zero added reverb/delay).
Runs surgical Null-Test restoration on a Suno stem folder or single WAV,
prints Before vs After comparison against song.wav, and writes short 16-bit A/B previews.
"""
import argparse
import os
import sys
import numpy as np
import soundfile as sf
from scipy.signal import sosfilt

BANDS = [
    ("Sub20-80", 20, 80),
    ("Bas80-160", 80, 160),
    ("LMid160-400", 160, 400),
    ("Mid400-1k", 400, 1000),
    ("Pres1-2.5k", 1000, 2500),
    ("Bite2.5-5k", 2500, 5000),
    ("Air5-10k", 5000, 10000),
    ("Hi10-18k", 10000, 18000),
]

PROFILES = {
    "full_bus": dict(
        input_trim_db=-1.0, peak_guard=True, low_clean=0.55, hpf_hz=28.0,
        de_fizz=0.55, clarity=0.45, re_warm=0.18, width_db=1.8, mono_hz=120.0,
        vocal_pocket=0.0,
    ),
    "guitar": dict(
        input_trim_db=-0.5, peak_guard=True, low_clean=0.48, hpf_hz=110.0,
        de_fizz=0.65, clarity=0.40, re_warm=0.28, width_db=2.2, mono_hz=150.0,
        vocal_pocket=0.55,
    ),
    "keyboard": dict(
        input_trim_db=0.0, peak_guard=True, low_clean=0.35, hpf_hz=70.0,
        de_fizz=0.70, clarity=0.15, re_warm=0.25, width_db=0.8, mono_hz=115.0,
        vocal_pocket=0.40,
    ),
    "strings_synth": dict(
        input_trim_db=0.0, peak_guard=True, low_clean=0.60, hpf_hz=210.0,
        de_fizz=0.60, clarity=0.35, re_warm=0.20, width_db=2.6, mono_hz=220.0,
        vocal_pocket=0.55,
    ),
}


def rbj_biquad(kind, sr, freq, q=0.70710678, gain_db=0.0):
    f = float(np.clip(freq, 20.0, sr * 0.45))
    qc = max(0.1, float(q))
    w0 = 2.0 * np.pi * f / sr
    cs = np.cos(w0)
    sn = np.sin(w0)
    alpha = sn / (2.0 * qc)
    A = 10.0 ** (gain_db / 40.0)

    if kind == "hpf":
        b0, b1, b2 = (1 + cs) * 0.5, -(1 + cs), (1 + cs) * 0.5
        a0, a1, a2 = 1 + alpha, -2 * cs, 1 - alpha
    elif kind == "peak":
        b0, b1, b2 = 1 + alpha * A, -2 * cs, 1 - alpha * A
        a0, a1, a2 = 1 + alpha / A, -2 * cs, 1 - alpha / A
    elif kind == "lowshelf":
        s2 = 2 * np.sqrt(A) * alpha
        b0 = A * ((A + 1) - (A - 1) * cs + s2)
        b1 = 2 * A * ((A - 1) - (A + 1) * cs)
        b2 = A * ((A + 1) - (A - 1) * cs - s2)
        a0 = (A + 1) + (A - 1) * cs + s2
        a1 = -2 * ((A - 1) + (A + 1) * cs)
        a2 = (A + 1) + (A - 1) * cs - s2
    elif kind == "highshelf":
        s2 = 2 * np.sqrt(A) * alpha
        b0 = A * ((A + 1) + (A - 1) * cs + s2)
        b1 = -2 * A * ((A - 1) + (A + 1) * cs)
        b2 = A * ((A + 1) + (A - 1) * cs - s2)
        a0 = (A + 1) - (A - 1) * cs + s2
        a1 = 2 * ((A - 1) - (A + 1) * cs)
        a2 = (A + 1) - (A - 1) * cs - s2
    else:
        raise ValueError(kind)

    return np.array([[b0 / a0, b1 / a0, b2 / a0, 1.0, a1 / a0, a2 / a0]], dtype=np.float64)


def soft_clip_guard(x, ceiling=0.89125094):
    knee = ceiling * 0.75
    ax = np.abs(x)
    out = x.copy()
    mask = ax > knee
    if np.any(mask):
        headroom = ceiling - knee
        excess = (ax[mask] - knee) / headroom
        shaped = knee + headroom * np.tanh(excess)
        out[mask] = np.sign(x[mask]) * np.minimum(shaped, ceiling)
    return out


def process_polish(audio, sr, cfg, vocal_sc=None):
    x = audio.astype(np.float64, copy=True)
    x *= 10.0 ** (cfg["input_trim_db"] / 20.0)

    # 1. Surgical cleanup EQ (matches SunoStemPolish.vst3)
    if cfg["hpf_hz"] > 20.5:
        x = sosfilt(rbj_biquad("hpf", sr, cfg["hpf_hz"]), x, axis=0)
    if cfg["low_clean"] > 0.005:
        x = sosfilt(rbj_biquad("lowshelf", sr, 320.0, 0.65, -cfg["low_clean"] * 2.4), x, axis=0)
    if cfg["de_fizz"] > 0.005:
        x = sosfilt(rbj_biquad("highshelf", sr, 9500.0, 0.707, -cfg["de_fizz"] * 3.0), x, axis=0)
        x = sosfilt(rbj_biquad("peak", sr, 11500.0, 1.4, -cfg["de_fizz"] * 1.8), x, axis=0)
    if cfg["clarity"] > 0.005:
        x = sosfilt(rbj_biquad("peak", sr, 2200.0, 0.85, cfg["clarity"] * 1.4), x, axis=0)

    # 2. Subtle analog re-warm
    amt = cfg["re_warm"] * 0.45
    if amt > 0.002:
        drive = 1.0 + amt * 2.2
        bias = amt * 0.04
        norm = 1.0 / np.tanh(drive)
        wet = (np.tanh(drive * (x + bias)) - np.tanh(drive * bias)) * norm
        blend = amt * 0.65
        x = x * (1.0 - blend) + wet * blend
        x = sosfilt(rbj_biquad("hpf", sr, 20.0), x, axis=0)

    # 3. Mid/Side Stereo Restore + Mono-Maker
    mid = 0.5 * (x[:, 0] + x[:, 1])
    side = 0.5 * (x[:, 0] - x[:, 1])
    side = sosfilt(rbj_biquad("hpf", sr, cfg["mono_hz"]), side)
    side *= 10.0 ** (cfg["width_db"] / 20.0)

    # 4. Vocal Pocket (static Mid scoop)
    if cfg["vocal_pocket"] > 0.005 and vocal_sc is None:
        mid = sosfilt(rbj_biquad("peak", sr, 900.0, 0.85, -cfg["vocal_pocket"] * 3.0), mid)

    y = np.stack([mid + side, mid - side], axis=1)

    # 5. Soft-clip Peak Guard (-1.0 dBFS)
    if cfg["peak_guard"]:
        y = soft_clip_guard(y, 0.89125094)

    return y.astype(np.float32)


def measure_bands(audio, sr):
    L, R = audio[:, 0], audio[:, 1]
    m, s = 0.5 * (L + R), 0.5 * (L - R)
    win = np.hanning(4096)
    hop = 2048
    n = (len(m) - 4096) // hop
    Pm = np.zeros(2049)
    Ps = np.zeros(2049)
    idx_list = range(0, max(1, n), 2)
    for i in idx_list:
        Pm += np.abs(np.fft.rfft(m[i * hop:i * hop + 4096] * win)) ** 2
        Ps += np.abs(np.fft.rfft(s[i * hop:i * hop + 4096] * win)) ** 2
    cnt = max(1, len(idx_list))
    Pm /= cnt
    Ps /= cnt
    freqs = np.fft.rfftfreq(4096, 1.0 / sr)
    res = {}
    for name, f0, f1 in BANDS:
        mk = (freqs >= f0) & (freqs < f1)
        tot_db = 10.0 * np.log10(np.sum(Pm[mk] + Ps[mk]) + 1e-18)
        sm_db = 10.0 * np.log10((np.sum(Ps[mk]) + 1e-18) / (np.sum(Pm[mk]) + 1e-18))
        res[name] = (tot_db, sm_db)
    rms_db = 20.0 * np.log10(np.sqrt(np.mean(audio ** 2)) + 1e-12)
    peak_db = 20.0 * np.log10(np.max(np.abs(audio)) + 1e-12)
    return rms_db, peak_db, res


def find_song_files(song_dir):
    mix_wav = None
    stems_dir = None
    for item in sorted(os.listdir(song_dir)):
        full = os.path.join(song_dir, item)
        if os.path.isdir(full) and "stems" in item.lower():
            stems_dir = full
        elif os.path.isfile(full) and item.lower().endswith(".wav"):
            mix_wav = full
    return mix_wav, stems_dir


def main():
    ap = argparse.ArgumentParser(description="SunoStemPolish Python DSP Mirror & Null-Test Preview")
    ap.add_argument("--song-dir", required=True, help="Path to a song folder containing song.wav and Stems/")
    ap.add_argument("--profile", default="full_bus", choices=list(PROFILES.keys()))
    ap.add_argument("--out-dir", default="preview_output")
    ap.add_argument("--clip-start", type=float, default=180.0, help="Start time (s) for 25s A/B clip")
    ap.add_argument("--clip-len", type=float, default=25.0, help="Length (s) for A/B clip")
    args = ap.parse_args()

    mix_wav, stems_dir = find_song_files(args.song_dir)
    if not mix_wav or not stems_dir:
        sys.exit("Could not find song.wav and Stems/ subfolder inside --song-dir.")

    mix, sr = sf.read(mix_wav, dtype="float32", always_2d=True)
    stem_names = sorted(f for f in os.listdir(stems_dir) if f.lower().endswith(".wav"))
    stems = [sf.read(os.path.join(stems_dir, f), dtype="float32", always_2d=True)[0] for f in stem_names]
    min_len = min(len(mix), min(len(s) for s in stems))

    raw_sum = np.zeros((min_len, 2), dtype=np.float32)
    for s in stems:
        raw_sum += s[:min_len]
    mix_c = mix[:min_len]

    polished = process_polish(raw_sum, sr, PROFILES[args.profile])

    m_rms, m_pk, m_b = measure_bands(mix_c, sr)
    r_rms, r_pk, r_b = measure_bands(raw_sum, sr)
    p_rms, p_pk, p_b = measure_bands(polished, sr)

    print(f"=== SunoStemPolish Mirror Verification ({os.path.basename(args.song_dir)}) ===")
    print(f"  Stems summed: {len(stem_names)} | Profile: {args.profile}")
    print(f"  Reference Mix : RMS={m_rms:6.2f} dB | Peak={m_pk:+6.2f} dBFS")
    print(f"  Raw Stem Sum  : RMS={r_rms:6.2f} dB | Peak={r_pk:+6.2f} dBFS")
    print(f"  Polished Sum  : RMS={p_rms:6.2f} dB | Peak={p_pk:+6.2f} dBFS")
    print("\n  Band Delta vs Reference song.wav (closer to 0.0 dB = closer to original):")
    print(f"  {'Band':12s} | {'RawLvl':>7s} -> {'PolLvl':>7s} | {'RawS/M':>7s} -> {'PolS/M':>7s}")
    for bn, _, _ in BANDS:
        rl = r_b[bn][0] - m_b[bn][0]
        pl = p_b[bn][0] - m_b[bn][0]
        rw = r_b[bn][1] - m_b[bn][1]
        pw = p_b[bn][1] - m_b[bn][1]
        print(f"  {bn:12s} | {rl:+6.2f}dB -> {pl:+6.2f}dB | {rw:+6.2f}dB -> {pw:+6.2f}dB")

    os.makedirs(args.out_dir, exist_ok=True)
    slug = os.path.basename(args.song_dir).replace(" ", "")
    a = int(args.clip_start * sr)
    b = min(min_len, int((args.clip_start + args.clip_len) * sr))
    if b > a:
        raw_path = os.path.join(args.out_dir, f"{slug}_Chorus_RawSum.wav")
        pol_path = os.path.join(args.out_dir, f"{slug}_Chorus_Polished.wav")
        sf.write(raw_path, np.clip(raw_sum[a:b], -1.0, 1.0), sr, subtype="PCM_16")
        sf.write(pol_path, np.clip(polished[a:b], -1.0, 1.0), sr, subtype="PCM_16")
        print(f"\n  Exported 16-bit A/B preview clips:")
        print(f"    RAW     : {raw_path}")
        print(f"    POLISHED: {pol_path}")


if __name__ == "__main__":
    main()
