#!/usr/bin/env python3
"""
Python DSP mirror of AetherGuitar.vst3 v1.1.
Includes auto-leveling pre-tube gain, 2-stage cascaded tube preamp,
authentic 2x12 Celestion cabinet (4th-order -24 dB/oct roll-off),
Vox chime + stereo chorus, LR4 Double-Tracker, Auto Gain-Match & Soft-Clip.
"""
import argparse
import os
import sys
import numpy as np
import soundfile as sf
from scipy.signal import sosfilt

sys.path.insert(0, os.path.dirname(__file__))
from suno_stem_polish_preview import BANDS, rbj_biquad, soft_clip_guard, measure_bands

PRESETS = {
    "alt_rock_rhythm": dict(
        genre=1, hpf_hz=95.0, body=0.52, de_harsh=0.45, sparkle=0.42,
        glue=0.48, warmth=0.58, swell=0.60, double=0.72, width=0.74,
    ),
    "alt_rock_lead": dict(
        genre=1, hpf_hz=110.0, body=0.45, de_harsh=0.35, sparkle=0.65,
        glue=0.70, warmth=0.78, swell=0.55, double=0.00, width=0.50,
    ),
    "stem_electric": dict(
        genre=1, hpf_hz=85.0, body=0.58, de_harsh=0.55, sparkle=0.25,
        glue=0.30, warmth=0.32, swell=0.40, double=0.00, width=0.62,
    ),
}


def process_guitar(audio, sr, cfg):
    dry = audio.astype(np.float64, copy=False)
    x = dry.copy()

    # Stage 1: Body & De-Harsh
    x = sosfilt(rbj_biquad("hpf", sr, cfg["hpf_hz"]), x, axis=0)
    body_hz = 246.0 if cfg["genre"] == 0 else (220.0 if cfg["genre"] == 1 else 240.0)
    if cfg["body"] > 0.005:
        x = sosfilt(rbj_biquad("peak", sr, body_hz, 0.90, cfg["body"] * 4.2), x, axis=0)
    if cfg["de_harsh"] > 0.005:
        x = sosfilt(rbj_biquad("peak", sr, 3300.0, 1.20, -cfg["de_harsh"] * 3.6), x, axis=0)
        x = sosfilt(rbj_biquad("highshelf", sr, 11500.0, 0.70710678, -cfg["de_harsh"] * 3.2), x, axis=0)
    if cfg["sparkle"] > 0.005:
        if cfg["genre"] == 0:
            x = sosfilt(rbj_biquad("highshelf", sr, 8200.0, 0.70710678, cfg["sparkle"] * 3.2), x, axis=0)
        else:
            x = sosfilt(rbj_biquad("peak", sr, 2100.0, 0.95, cfg["sparkle"] * 2.8), x, axis=0)

    # Stage 2: Opto glue
    if cfg["glue"] > 0.005:
        thr = 0.38 - cfg["glue"] * 0.24
        ratio = 1.0 + cfg["glue"] * 3.2
        makeup = 1.0 + cfg["glue"] * 0.30
        det = np.maximum(np.abs(x[:, 0]), np.abs(x[:, 1]))
        hop = max(1, int(sr * 0.002))
        blk = det[: (len(det) // hop) * hop].reshape(-1, hop).max(axis=1)
        env = np.zeros_like(blk)
        a = 1.0 - np.exp(-hop / (0.012 * sr))
        r = 1.0 - np.exp(-hop / (0.140 * sr))
        cur = 0.0
        for i, v in enumerate(blk):
            cur += (v - cur) * (a if v > cur else r)
            env[i] = cur
        env_full = np.interp(np.arange(len(det)), np.arange(len(env)) * hop, env)
        gain = np.where(env_full > thr, (env_full / max(1e-5, thr)) ** ((1.0 / ratio) - 1.0), 1.0)
        x *= (gain[:, None] * makeup)

    # Stage 2b: Auto-leveling 2-stage cascaded tube + 2x12 Celestion 4th-order cab
    if cfg["genre"] == 1:
        abs_in = 0.5 * (np.abs(x[:, 0]) + np.abs(x[:, 1]))
        rms_in = np.sqrt(np.mean(abs_in ** 2) + 1e-12)
        pre_norm = float(np.clip(0.18 / max(rms_in, 0.025), 0.5, 5.5))
        x *= pre_norm

        x = sosfilt(rbj_biquad("hpf", sr, 135.0, 0.70710678), x, axis=0)
        x = sosfilt(rbj_biquad("peak", sr, 1200.0, 0.90, 2.2), x, axis=0)

        g1 = 1.6 + cfg["warmth"] * 14.0
        b1 = 0.14 * cfg["warmth"]
        x = np.tanh(g1 * (x + b1)) - np.tanh(g1 * b1)
        x = sosfilt(rbj_biquad("hpf", sr, 25.0), x, axis=0)

        g2 = 1.2 + cfg["warmth"] * 4.5
        x = np.tanh(g2 * x) / np.tanh(g2)
        x = sosfilt(rbj_biquad("hpf", sr, 25.0), x, axis=0)

        # Celestion 2x12 cabinet
        x = sosfilt(rbj_biquad("peak", sr, 125.0, 1.20, 2.8), x, axis=0)
        x = sosfilt(rbj_biquad("peak", sr, 420.0, 1.10, -3.2), x, axis=0)
        x = sosfilt(rbj_biquad("peak", sr, 2200.0, 1.00, 3.4), x, axis=0)
        cab = rbj_biquad("lpf", sr, 4900.0, 0.75)
        x = sosfilt(cab, sosfilt(cab, x, axis=0), axis=0)
        x *= (0.26 / pre_norm)

    # Stage 3: Double-Tracker
    eff_dbl = float(np.clip(cfg["double"] * (0.50 + 0.75 * cfg["swell"]), 0.0, 1.0))
    if eff_dbl > 0.005:
        src = 0.5 * (x[:, 0] + x[:, 1])
        shift = int(round(0.0135 * sr))
        dr = np.concatenate([np.zeros(shift), src[:-shift]])
        dl = sosfilt(rbj_biquad("highshelf", sr, 2200.0, 0.70710678, -0.8),
                     sosfilt(rbj_biquad("lowshelf", sr, 300.0, 0.70710678, 0.8), src))
        dr = sosfilt(rbj_biquad("highshelf", sr, 2200.0, 0.70710678, 0.8),
                     sosfilt(rbj_biquad("lowshelf", sr, 300.0, 0.70710678, -0.8), dr))
        x[:, 0] = x[:, 0] * (1.0 - eff_dbl * 0.55) + dl * (eff_dbl * 0.65)
        x[:, 1] = x[:, 1] * (1.0 - eff_dbl * 0.55) + dr * (eff_dbl * 0.65)

    # LR4 Mid/Side width + Side Air Space
    mid = 0.5 * (x[:, 0] + x[:, 1])
    side = 0.5 * (x[:, 0] - x[:, 1])
    lp = rbj_biquad("lpf", sr, 95.0, 0.70710678)
    hp = rbj_biquad("hpf", sr, 95.0, 0.70710678)
    mid = sosfilt(lp, sosfilt(lp, mid)) + sosfilt(hp, sosfilt(hp, mid))
    w_db = (cfg["width"] - 0.5) * 6.0 + (cfg["swell"] - 0.35) * 2.5
    side = sosfilt(hp, sosfilt(hp, side)) * (10.0 ** (w_db / 20.0))
    side = sosfilt(rbj_biquad("highshelf", sr, 4500.0, 0.70710678, 1.0 * cfg["swell"]), side)
    y = np.stack([mid + side, mid - side], axis=1)

    in_rms = np.sqrt(np.mean(dry ** 2) + 1e-12)
    out_rms = np.sqrt(np.mean(y ** 2) + 1e-12)
    gain = float(np.clip(in_rms / out_rms, 0.25, 2.2))
    y *= gain
    y = soft_clip_guard(y, 0.89125094)
    return y.astype(np.float32), 20.0 * np.log10(gain)


def main():
    ap = argparse.ArgumentParser(description="AetherGuitar v1.1 Python DSP Mirror")
    ap.add_argument("--wav", required=True)
    ap.add_argument("--preset", default="alt_rock_rhythm", choices=list(PRESETS.keys()))
    args = ap.parse_args()

    audio, sr = sf.read(args.wav, dtype="float32", always_2d=True)
    a = min(len(audio) // 4, int(50 * sr))
    b = min(len(audio), a + int(90 * sr))
    seg = audio[a:b]

    out, ag_db = process_guitar(seg, sr, PRESETS[args.preset])
    r_rms, r_pk, r_b = measure_bands(seg, sr)
    p_rms, p_pk, p_b = measure_bands(out, sr)

    print(f"=== AetherGuitar v1.1 Mirror ({os.path.basename(args.wav)} | preset={args.preset}) ===")
    print(f"  Auto Makeup : {ag_db:+.2f} dB")
    print(f"  Raw Guitar  : RMS={r_rms:6.2f} dB | Peak={r_pk:+6.2f} dBFS | Crest={r_pk - r_rms:4.1f} dB")
    print(f"  Processed   : RMS={p_rms:6.2f} dB (delta={p_rms - r_rms:+.2f} dB) | Peak={p_pk:+6.2f} dBFS | Crest={p_pk - p_rms:4.1f} dB")
    print(f"  {'Band':12s} | {'Proc-Raw Lvl':>12s} | {'Proc-Raw S/M':>12s}")
    for bn, _, _ in BANDS:
        print(f"  {bn:12s} | {p_b[bn][0] - r_b[bn][0]:+11.2f}dB | {p_b[bn][1] - r_b[bn][1]:+11.2f}dB")


if __name__ == "__main__":
    main()
