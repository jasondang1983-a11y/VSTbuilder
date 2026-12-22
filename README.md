# AetherAudioSuite

Bộ đôi plugin **VST3 (Windows x64, C++17 / JUCE 8)** được thiết kế từ số đo phổ tần số, độ rộng Stereo Mid/Side và Null Test của nhạc Acoustic Pop-Rock & Atmospheric Alternative Rock (*Coldplay / The Script* DNA).

## Thành phần

1. **`AetherChord.vst3` (Virtual Instrument — MIDI)**
   - 3 lớp độc lập:
     - **KEYS (Hybrid):** *Dark Felt Piano, Warm Upright, Soft Rhodes, Atm Organ* + khe nạp **`.sfz`/`.wav`**.
     - **AMBIENT PAD (DSP):** *Velvet Analog / Airy Shimmer*, tự động cắt Sub `<110 Hz` & mở rộng Stereo.
     - **HALO STRINGS (Hybrid):** *Intimate Tape / Wide Halo* + công tắc **`+1 OCT HALO`** + khe nạp **`.sfz`/`.wav`**.
   - Macro **`SWELL` (CC1 Mod Wheel)** điều khiển đường cong Verse → Chorus.
   - Công tắc **`POCKET`** (`Off / Ballad / Pop-Rock`), **Tape Warmth**, **BPM-Synced Ping-Pong Delay**, **FDN Modulated Shimmer Reverb**, và **Soft-Clip Peak Guard (-1.0 dBFS)**.
   - 6 Preset gốc cài sẵn.

2. **`SunoStemPolish.vst3` (Audio FX — Restoration & Vocal Pocket)**
   - **Không bơm thêm Reverb / Delay** — chỉ sửa đúng 4 lỗi phát hiện qua Null Test:
     1. **Gain Trim & Soft-Clip Peak Guard (`-1.0 dBFS`)** chống vỡ đỉnh khi cộng 9–10 stem.
     2. **AI De-Fizz (`10–18 kHz`) & Low/Low-Mid Cleanup (`20–400 Hz`)** + subtle Clarity (`1–4 kHz`) & Analog Re-Warm.
     3. **Stereo Width Restore (Mid/Side dB) & Mono-Maker** trả lại độ rộng điện ảnh của bản `song.wav`.
     4. **Vocal Pocket** (`Static Mid` hoặc **`Vocal Sidechain`** từ track giọng hát thu thật của bạn).

3. **`AetherGuitar.vst3` (Audio FX — Tone, Double-Tracker & Space theo Genre)**
   - 3 lõi genre độc lập: **Acoustic Pop-Rock** (nâng cấp `Ample Guitar` / thu thật), **Alt-Rock Electric** (Tube Crunch + Cab 2x12 ấm), **Atmospheric Electric** (Clean Tube + Ping-Pong Delay + Shimmer).
   - **Body Thick**, **De-Harsh**, **Sparkle/Presence**, **Opto Glue**, **True Stereo Double-Tracker (LR4 đồng pha)**, **`SWELL`**, **Auto Gain-Match**, **Soft-Clip -1 dB** — 8 Preset chia theo genre (Rhythm / Lead / Stem Restore).
   - Không tích hợp Vocal Pocket để tránh khoét trùng với `SunoStemPolish` trên **Harmony Bus**.

---

## 1. Nghe thử ngay tại máy (0 MB cài đặt thêm)

- **AetherChord Web Prototype (có hỗ trợ đàn MIDI & xuất WAV):**
  Mở trực tiếp file `preview_web/aether_chord_preview.html` bằng Chrome / Edge.
- **SunoStemPolish Python DSP Mirror (so sánh Trước/Sau trên stem thật):**
  ```powershell
  python preview_python/suno_stem_polish_preview.py --song-dir "D:\path\to\your\song_folder" --profile full_bus
  ```

---

## 2. Build file `.vst3` miễn phí trên GitHub Actions (0 GB ổ C)

1. Tạo 1 repository mới trên GitHub (có thể để **Private** miễn phí).
2. Tại thư mục `AetherAudioSuite`, chạy:
   ```powershell
   git remote add origin https://github.com/<USERNAME>/<REPO_NAME>.git
   git branch -M main
   git push -u origin main
   ```
3. Mở tab **Actions** trên GitHub → chờ workflow **`Build Windows VST3`** chạy xong (~4–6 phút).
4. Tải file artifact **`AetherAudioSuite-Windows-VST3.zip`**, giải nén và copy 2 thư mục trong `dist\VST3\` (`AetherChord.vst3` và `SunoStemPolish.vst3`) vào:
   ```
   C:\Program Files\Common Files\VST3\
   ```
   Rồi mở FL Studio / Studio One và **Rescan Plugins**.

---

## 3. Hướng dẫn nhanh trong DAW

- **Nạp sample thật vào `AetherChord`:** Bấm `Load WAV/SFZ` trên cột **KEYS** hoặc **STRINGS** → chọn file `.sfz` hoặc `.wav` (plugin tự chuyển sang chế độ *Hybrid Sampler* và lưu đường dẫn theo project DAW).
- **Routing `Vocal Sidechain` cho `SunoStemPolish`:**
  - **Studio One:** Đặt `SunoStemPolish` lên **Instrumental Bus** → bấm nút **Sidechain** trên thanh plugin → chọn `Send` từ track **Lead Vocal thật** → chuyển Mode sang **`Vocal SC`**.
  - **FL Studio:** Route track **Lead Vocal thật** dạng **Sidechain to this track** vào **Instrumental Bus** → mở bánh răng *Processing* của `SunoStemPolish` → chọn input *Vocal Sidechain* → chuyển Mode sang **`Vocal SC`**.
