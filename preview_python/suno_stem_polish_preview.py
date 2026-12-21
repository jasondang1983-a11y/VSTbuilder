#!/usr/bin/env python3
"""
Exact Python DSP mirror of SunoStemPolish.vst3 v1.1 (zero added reverb/delay).
Features phase-locked 4th-order Linkwitz-Riley (LR4) Mono-Maker, Side Air Space shelf,
focused 12.5 kHz AI De-Fizz, Auto Gain-Match, and -1.0 dBFS Soft-Clip Peak Guard.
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
    "harmony": dict(
        input_trim_db=0.0, peak_guard=True, auto_gain=True, low_clean=0.35, hpf_hz=60.0,
        de_fizz=0.35, clarity=0.35, re_warm=0.22, air_space=0.55, width_db=2.2, mono_hz=85.0,
        vocal_pocket=0.0,
    ),
    "full_bus": dict(
        input_trim_db=0.0, peak_guard=True, auto_gain=True, low_clean=0.25, hpf_hz=26.0,
        de_fizz=0.35, clarity=0.30, re_warm=0.18, air_space=0.45, width_db=1.8, mono_hz=75.0,
        vocal_pocket=0.0,
    ),
    "guitar": dict(
        input_trim_db=0.0, peak_guard=True, auto_gain=True, low_clean=0.30, hpf_hz=95.0,
        de_fizz=0.45, clarity=0.35, re_warm=0.25, air_space=0.50, width_db=2.4, mono_hz=100.0,
        vocal_pocket=0.45,
    ),
    "keyboard": dict(
        input_trim_db=0.0, peak_guard=True, auto_gain=True, low_clean=0.25, hpf_hz=55.0,
        de_fizz=0.40, clarity=0.15, re_warm=0.25, air_space=0.30, width_db=1.2, mono_hz=85.0,
        vocal_pocket=0.35,
    ),
    "strings_synth": dict(
        input_trim_db=0.0, peak_guard=True, auto_gain=True, low_clean=0.40, hpf_hz=180.0,
        de_fizz=0.35, clarity=0.30, re_warm=0.20, air_space=0.65, width_db=2.6, mono_hz=160.0,
        vocal_pocket=0.45,
    ),
}

HARMONY_KEYWORDS = ("guitar", "keyboard", "strings", "synth", "other")


def rbj_biquad(kind, sr, freq, q=0.70710678, gain_db=0.0):
    f = float(np.clip(freq, 20.0, sr * 0.45))
    qc = max(0.1, float(q))
    w0 = 2.0 * np.pi * f / sr
    cs = np.cos(w0)
    sn = np.sin(w0)
    alpha = sn / (2.0 * qc)
    A = 10.0 ** (gain_db / 40.0)

    if kind == "lpf":
        b0, b1, b2 = (1 - cs) * 0.5, (1 - cs), (1 - cs) * 0.5
        a0, a1, a2 = 1 + alpha, -2 * cs, 1 - alpha
    elif kind == "hpf":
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


def process_polish(audio, sr, cfg):
    dry = audio.astype(np.float64, copy=False)
    x = dry * (10.0 ** (cfg["input_trim_db"] / 20.0))

    # 1. Surgical cleanup EQ (v1.1)
    if cfg["hpf_hz"] > 20.5:
        x = sosfilt(rbj_biquad("hpf", sr, cfg["hpf_hz"]), x, axis=0)
    if cfg["low_clean"] > 0.005:
        x = sosfilt(rbj_biquad("lowshelf", sr, 220.0, 0.65, -cfg["low_clean"] * 1.8), x, axis=0)
    if cfg["de_fizz"] > 0.005:
        x = sosfilt(rbj_biquad("highshelf", sr, 12500.0, 0.70710678, -cfg["de_fizz"] * 1.8), x, axis=0)
        x = sosfilt(rbj_biquad("peak", sr, 13500.0, 1.8, -cfg["de_fizz"] * 0.9), x, axis=0)
    if cfg["clarity"] > 0.005:
        x = sosfilt(rbj_biquad("peak", sr, 2400.0, 0.85, cfg["clarity"] * 1.2), x, axis=0)

    # 2. Subtle analog re-warm
    amt = cfg["re_warm"] * 0.38
    if amt > 0.002:
        drive = 1.0 + amt * 2.2
        bias = amt * 0.04
        norm = 1.0 / np.tanh(drive)
        wet = (np.tanh(drive * (x + bias)) - np.tanh(drive * bias)) * norm
        blend = amt * 0.65
        x = x * (1.0 - blend) + wet * blend
        x = sosfilt(rbj_biquad("hpf", sr, 20.0), x, axis=0)

    # 3. Phase-locked 4th-order Linkwitz-Riley (LR4) Mid/Side Mono-Maker + Side Air Space
    mid = 0.5 * (x[:, 0] + x[:, 1])
    side = 0.5 * (x[:, 0] - x[:, 1])

    lp = rbj_biquad("lpf", sr, cfg["mono_hz"], 0.70710678)
    hp = rbj_biquad("hpf", sr, cfg["mono_hz"], 0.70710678)
    mid_low = sosfilt(lp, sosfilt(lp, mid))
    mid_high = sosfilt(hp, sosfilt(hp, mid))
    mid = mid_low + mid_high

    side = sosfilt(hp, sosfilt(hp, side)) * (10.0 ** (cfg["width_db"] / 20.0))
    side_air_db = cfg["air_space"] * 2.2
    if abs(side_air_db) > 0.02:
        side = sosfilt(rbj_biquad("highshelf", sr, 4500.0, 0.70710678, side_air_db), side)

    # 4. Optional static vocal pocket
    if cfg["vocal_pocket"] > 0.005:
        mid = sosfilt(rbj_biquad("peak", sr, 900.0, 0.85, -cfg["vocal_pocket"] * 2.6), mid)

    y = np.stack([mid + side, mid - side], axis=1)

    # 5. Auto Gain-Match RMS (bounded -3.0 .. +3.2 dB)
    makeup_db = 0.0
    if cfg["auto_gain"]:
        in_rms = np.sqrt(np.mean(dry ** 2) + 1e-12)
        out_rms = np.sqrt(np.mean(y ** 2) + 1e-12)
        gain = float(np.clip(in_rms / out_rms, 0.707, 1.45))
        y *= gain
        makeup_db = 20.0 * np.log10(gain)

    # 6. Soft-clip Peak Guard (-1.0 dBFS)
    if cfg["peak_guard"]:
        y = soft_clip_guard(y, 0.89125094)

    return y.astype(np.float32), makeup_db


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
    ap = argparse.ArgumentParser(description="SunoStemPolish v1.1 Python DSP Mirror")
    ap.add_argument("--song-dir", required=True)
    ap.add_argument("--mode", default="full_bus", choices=["full_bus", "harmony"])
    ap.add_argument("--profile", default=None, choices=list(PROFILES.keys()))
    ap.add_argument("--out-dir", default="preview_output")
    ap.add_argument("--clip-start", type=float, default=75.0)
    ap.add_argument("--clip-len", type=float, default=20.0)
    ap.add_argument("--no-export", action="store_true")
    args = ap.parse_args()

    profile = args.profile or args.mode
    mix_wav, stems_dir = find_song_files(args.song_dir)
    if not mix_wav or not stems_dir:
        sys.exit("Could not find song.wav and Stems/ subfolder.")

    all_stems = sorted(f for f in os.listdir(stems_dir) if f.lower().endswith(".wav"))
    if args.mode == "harmony":
        chosen = [f for f in all_stems if any(k in f.lower() for k in HARMONY_KEYWORDS)]
    else:
        chosen = all_stems

    mix, sr = sf.read(mix_wav, dtype="float32", always_2d=True)
    min_len = len(mix)
    for f in chosen:
        info = sf.info(os.path.join(stems_dir, f))
        min_len = min(min_len, info.frames)

    raw_sum = np.zeros((min_len, 2), dtype=np.float32)
    for f in chosen:
        s, _ = sf.read(os.path.join(stems_dir, f), dtype="float32", always_2d=True)
        raw_sum += s[:min_len]
        del s
    # Run DSP on representative 90s chorus/main slice to keep memory usage tiny
    win_start = min(int(60 * sr), max(0, min_len - int(90 * sr)))
    win_end = min(min_len, win_start + int(90 * sr))
    raw_seg = raw_sum[win_start:win_end].copy()
    del raw_sum
    polished, makeup_db = process_polish(raw_seg, sr, PROFILES[profile])

    r_rms, r_pk, r_b = measure_bands(raw_seg, sr)
    p_rms, p_pk, p_b = measure_bands(polished, sr)
    m_rms, m_pk, m_b = measure_bands(mix[win_start:win_end], sr)

    print(f"=== SunoStemPolish v1.1 ({os.path.basename(args.song_dir)} | mode={args.mode} | profile={profile}) ===")
    print(f"  Stems ({len(chosen)}): {chosen}")
    print(f"  Auto Makeup   : {makeup_db:+.2f} dB")
    print(f"  Raw Sum       : RMS={r_rms:6.2f} dB | Peak={r_pk:+6.2f} dBFS")
    print(f"  Polished v1.1 : RMS={p_rms:6.2f} dB (delta={p_rms - r_rms:+.2f} dB) | Peak={p_pk:+6.2f} dBFS")
    if args.mode == "full_bus":
        print(f"  Reference Mix : RMS={m_rms:6.2f} dB | Peak={m_pk:+6.2f} dBFS")
    hdr = f"\n  {'Band':12s} | {'Pol-Raw Lvl':>11s} | {'Pol-Raw S/M':>11s}"
    if args.mode == "full_bus":
        hdr += f" | {'Raw->Pol vsMix S/M':>18s}"
    print(hdr)
    for bn, _, _ in BANDS:
        dl = p_b[bn][0] - r_b[bn][0]
        dw = p_b[bn][1] - r_b[bn][1]
        extra = ""
        if args.mode == "full_bus":
            extra = f" | {r_b[bn][1] - m_b[bn][1]:+5.2f} -> {p_b[bn][1] - m_b[bn][1]:+5.2f} dB"
        print(f"  {bn:12s} | {dl:+10.2f}dB | {dw:+10.2f}dB{extra}")

    if not args.no_export:
        os.makedirs(args.out_dir, exist_ok=True)
        rel_a = max(0, int((args.clip_start - win_start / sr) * sr))
        rel_b = min(len(raw_seg), rel_a + int(args.clip_len * sr))
        if rel_b > rel_a:
            raw_p = os.path.join(args.out_dir, f"v11_{args.mode}_Raw.wav")
            pol_p = os.path.join(args.out_dir, f"v11_{args.mode}_Polished.wav")
            sf.write(raw_p, np.clip(raw_seg[rel_a:rel_b], -1.0, 1.0), sr, subtype="PCM_16")
            sf.write(pol_p, np.clip(polished[rel_a:rel_b], -1.0, 1.0), sr, subtype="PCM_16")
            print(f"  Exported: {raw_p}, {pol_p}")


if __name__ == "__main__":
    main()
