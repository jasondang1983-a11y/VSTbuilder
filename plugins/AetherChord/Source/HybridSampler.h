#pragma once

#include <JuceHeader.h>
#include <algorithm>
#include <atomic>
#include <cctype>
#include <cmath>
#include <memory>
#include <string>
#include <vector>

namespace aether
{
struct SampleZone
{
    std::vector<float> left;
    std::vector<float> right;
    double sampleRate = 48000.0;
    int rootNote = 60;
    int loKey = 0;
    int hiKey = 127;

    bool isValid() const noexcept
    {
        return !left.empty() && left.size() == right.size();
    }
};

struct SampleBank
{
    juce::String name;
    juce::String sourcePath;
    std::vector<SampleZone> zones;

    const SampleZone* findZoneForNote(int midiNote) const noexcept
    {
        const SampleZone* best = nullptr;
        int bestDist = 999;
        for (const auto& z : zones)
        {
            if (midiNote >= z.loKey && midiNote <= z.hiKey && z.isValid())
            {
                const int d = std::abs(midiNote - z.rootNote);
                if (d < bestDist)
                {
                    bestDist = d;
                    best = &z;
                }
            }
        }
        if (best != nullptr)
            return best;

        // Fallback to nearest root note
        for (const auto& z : zones)
        {
            if (!z.isValid())
                continue;
            const int d = std::abs(midiNote - z.rootNote);
            if (d < bestDist)
            {
                bestDist = d;
                best = &z;
            }
        }
        return best;
    }

    static void sampleLinear(const SampleZone& z,
                             double pos,
                             float& outL,
                             float& outR) noexcept
    {
        const size_t n = z.left.size();
        if (n < 2 || pos < 0.0)
        {
            outL = outR = 0.0f;
            return;
        }
        const size_t i0 = static_cast<size_t>(pos);
        if (i0 >= n - 1)
        {
            outL = outR = 0.0f;
            return;
        }
        const float frac = static_cast<float>(pos - static_cast<double>(i0));
        outL = z.left[i0] * (1.0f - frac) + z.left[i0 + 1] * frac;
        outR = z.right[i0] * (1.0f - frac) + z.right[i0 + 1] * frac;
    }
};

class HybridSamplerBankManager
{
public:
    HybridSamplerBankManager()
    {
        formatManager.registerBasicFormats();
    }

    // Lock-free audio-thread getter
    const SampleBank* getActiveBank() const noexcept
    {
        return activeBank.load(std::memory_order_acquire);
    }

    juce::String getActiveName() const
    {
        const auto* b = activeBank.load(std::memory_order_acquire);
        return b ? b->name : juce::String("None");
    }

    juce::String getActivePath() const
    {
        const auto* b = activeBank.load(std::memory_order_acquire);
        return b ? b->sourcePath : juce::String();
    }

    void clear()
    {
        activeBank.store(nullptr, std::memory_order_release);
    }

    // Call ONLY from the message thread.
    // Retains ownership of previously loaded banks until destructor so audio thread
    // can never dereference freed memory without locks.
    bool loadFromFileOrFolder(const juce::File& target, juce::String& errorOut)
    {
        if (!target.exists())
        {
            errorOut = "File or folder does not exist.";
            return false;
        }

        auto bank = std::make_unique<SampleBank>();
        bank->sourcePath = target.getFullPathName();
        bank->name = target.getFileNameWithoutExtension();

        bool ok = false;
        if (target.isDirectory())
            ok = loadFolder(target, *bank, errorOut);
        else if (target.hasFileExtension(".sfz"))
            ok = loadSfz(target, *bank, errorOut);
        else if (target.hasFileExtension(".wav;.aiff;.aif;.flac"))
            ok = loadSingleFile(target, *bank, errorOut);
        else
        {
            errorOut = "Supported: .sfz, .wav, .aiff, .flac, or a sample folder.";
            return false;
        }

        if (!ok || bank->zones.empty())
        {
            if (errorOut.isEmpty())
                errorOut = "No playable audio zones found.";
            return false;
        }

        auto* ptr = bank.get();
        ownedBanks.push_back(std::move(bank));
        activeBank.store(ptr, std::memory_order_release);
        return true;
    }

private:
    bool readAudioFile(const juce::File& file, SampleZone& zone)
    {
        std::unique_ptr<juce::AudioFormatReader> reader(formatManager.createReaderFor(file));
        if (!reader || reader->lengthInSamples <= 0)
            return false;

        // Guard against huge accidental loads (> 60s per single zone)
        const int64_t maxSamples = static_cast<int64_t>(reader->sampleRate * 60.0);
        const int numSamples = static_cast<int>(std::min(reader->lengthInSamples, maxSamples));
        if (numSamples < 64)
            return false;

        juce::AudioBuffer<float> tmp(static_cast<int>(std::max(1u, reader->numChannels)), numSamples);
        if (!reader->read(&tmp, 0, numSamples, 0, true, reader->numChannels > 1))
            return false;

        zone.sampleRate = reader->sampleRate;
        zone.left.resize(static_cast<size_t>(numSamples));
        zone.right.resize(static_cast<size_t>(numSamples));

        const float* srcL = tmp.getReadPointer(0);
        const float* srcR = (tmp.getNumChannels() > 1) ? tmp.getReadPointer(1) : srcL;

        // Gentle normalization headroom check
        float peak = 0.0f;
        for (int i = 0; i < numSamples; ++i)
            peak = std::max(peak, std::max(std::abs(srcL[i]), std::abs(srcR[i])));

        const float norm = (peak > 1.0f) ? (0.95f / peak) : 1.0f;
        for (int i = 0; i < numSamples; ++i)
        {
            zone.left[static_cast<size_t>(i)] = srcL[i] * norm;
            zone.right[static_cast<size_t>(i)] = srcR[i] * norm;
        }
        return true;
    }

    bool loadSingleFile(const juce::File& file, SampleBank& bank, juce::String& errorOut)
    {
        SampleZone z;
        if (!readAudioFile(file, z))
        {
            errorOut = "Could not decode audio file: " + file.getFileName();
            return false;
        }
        const int parsed = parseMidiNote(file.getFileNameWithoutExtension());
        z.rootNote = (parsed >= 0) ? parsed : 60;
        z.loKey = 0;
        z.hiKey = 127;
        bank.zones.push_back(std::move(z));
        return true;
    }

    bool loadFolder(const juce::File& dir, SampleBank& bank, juce::String& errorOut)
    {
        juce::Array<juce::File> files;
        dir.findChildFiles(files, juce::File::findFiles, false, "*.wav;*.aiff;*.aif;*.flac");
        files.sort();

        if (files.isEmpty())
        {
            errorOut = "Folder contains no WAV/AIFF/FLAC files.";
            return false;
        }

        const int maxZones = 48;
        int count = 0;
        for (const auto& f : files)
        {
            if (count >= maxZones)
                break;
            SampleZone z;
            if (!readAudioFile(f, z))
                continue;
            const int parsed = parseMidiNote(f.getFileNameWithoutExtension());
            z.rootNote = (parsed >= 0) ? parsed : (48 + count * 3);
            z.loKey = 0;
            z.hiKey = 127;
            bank.zones.push_back(std::move(z));
            ++count;
        }

        if (bank.zones.empty())
            return false;

        std::sort(bank.zones.begin(), bank.zones.end(),
                  [](const SampleZone& a, const SampleZone& b) { return a.rootNote < b.rootNote; });

        for (size_t i = 0; i < bank.zones.size(); ++i)
        {
            if (i == 0)
                bank.zones[i].loKey = 0;
            else
                bank.zones[i].loKey = (bank.zones[i - 1].rootNote + bank.zones[i].rootNote) / 2 + 1;

            if (i + 1 == bank.zones.size())
                bank.zones[i].hiKey = 127;
            else
                bank.zones[i].hiKey = (bank.zones[i].rootNote + bank.zones[i + 1].rootNote) / 2;
        }
        return true;
    }

    bool loadSfz(const juce::File& sfzFile, SampleBank& bank, juce::String& errorOut)
    {
        const juce::String text = sfzFile.loadFileAsString();
        if (text.isEmpty())
        {
            errorOut = "SFZ file is empty.";
            return false;
        }

        const juce::File baseDir = sfzFile.getParentDirectory();
        juce::String defaultPath;

        auto lines = juce::StringArray::fromLines(text);
        bool inRegion = false;
        juce::String sampleRel;
        int rootNote = 60;
        int loKey = 0;
        int hiKey = 127;
        int loadedCount = 0;
        const int maxZones = 48;

        auto flushRegion = [&]()
        {
            if (!inRegion || sampleRel.isEmpty() || loadedCount >= maxZones)
                return;

            juce::String pathStr = defaultPath + sampleRel;
            pathStr = pathStr.replace("\\", "/");
            juce::File sampleFile = baseDir.getChildFile(pathStr);
            if (!sampleFile.existsAsFile())
                sampleFile = baseDir.getChildFile(sampleRel.replace("\\", "/"));

            if (sampleFile.existsAsFile())
            {
                SampleZone z;
                if (readAudioFile(sampleFile, z))
                {
                    z.rootNote = std::clamp(rootNote, 0, 127);
                    z.loKey = std::clamp(loKey, 0, 127);
                    z.hiKey = std::clamp(hiKey, z.loKey, 127);
                    bank.zones.push_back(std::move(z));
                    ++loadedCount;
                }
            }
            sampleRel.clear();
            rootNote = 60;
            loKey = 0;
            hiKey = 127;
        };

        for (auto line : lines)
        {
            const int commentPos = line.indexOf("//");
            if (commentPos >= 0)
                line = line.substring(0, commentPos);
            line = line.trim();
            if (line.isEmpty())
                continue;

            if (line.startsWith("<region>"))
            {
                flushRegion();
                inRegion = true;
                line = line.substring(8).trim();
            }
            else if (line.startsWith("<group>") || line.startsWith("<control>") || line.startsWith("<global>"))
            {
                flushRegion();
                inRegion = false;
                line = line.fromFirstOccurrenceOf(">", false, false).trim();
            }

            // Parse opcodes (handling sample= paths containing spaces up to EOL or next known key)
            auto extractOpcode = [](const juce::String& src, const juce::String& key) -> juce::String
            {
                const juce::String pat = key + "=";
                int idx = src.indexOfIgnoreCase(pat);
                if (idx < 0)
                    return {};
                juce::String rest = src.substring(idx + pat.length()).trimStart();
                if (key == "sample")
                {
                    // Stop before another opcode if present
                    int endIdx = rest.length();
                    for (const char* nextOp : { " lokey=", " hikey=", " key=", " pitch_keycenter=", " lovel=", " hivel=", " tune=", " volume=" })
                    {
                        const int p = rest.indexOfIgnoreCase(nextOp);
                        if (p >= 0 && p < endIdx)
                            endIdx = p;
                    }
                    return rest.substring(0, endIdx).trim();
                }
                const int sp = rest.indexOfChar(' ');
                return (sp >= 0 ? rest.substring(0, sp) : rest).trim();
            };

            const juce::String dp = extractOpcode(line, "default_path");
            if (dp.isNotEmpty())
                defaultPath = dp.replace("\\", "/");

            if (!inRegion)
                continue;

            const juce::String s = extractOpcode(line, "sample");
            if (s.isNotEmpty()) sampleRel = s;

            const juce::String k = extractOpcode(line, "key");
            if (k.isNotEmpty())
            {
                const int n = parseNoteOrNumber(k);
                if (n >= 0) rootNote = loKey = hiKey = n;
            }
            const juce::String pkc = extractOpcode(line, "pitch_keycenter");
            if (pkc.isNotEmpty())
            {
                const int n = parseNoteOrNumber(pkc);
                if (n >= 0) rootNote = n;
            }
            const juce::String lo = extractOpcode(line, "lokey");
            if (lo.isNotEmpty())
            {
                const int n = parseNoteOrNumber(lo);
                if (n >= 0) loKey = n;
            }
            const juce::String hi = extractOpcode(line, "hikey");
            if (hi.isNotEmpty())
            {
                const int n = parseNoteOrNumber(hi);
                if (n >= 0) hiKey = n;
            }
        }
        flushRegion();
        return !bank.zones.empty();
    }

    static int parseNoteOrNumber(const juce::String& token)
    {
        if (token.isEmpty())
            return -1;
        if (token.containsOnly("0123456789-"))
            return std::clamp(token.getIntValue(), 0, 127);
        return parseMidiNote(token);
    }

    static int parseMidiNote(const juce::String& name)
    {
        const std::string s = name.toStdString();
        int bestNote = -1;
        for (size_t i = 0; i < s.size(); ++i)
        {
            const char c = static_cast<char>(std::toupper(static_cast<unsigned char>(s[i])));
            int semitone = -1;
            switch (c)
            {
                case 'C': semitone = 0; break;
                case 'D': semitone = 2; break;
                case 'E': semitone = 4; break;
                case 'F': semitone = 5; break;
                case 'G': semitone = 7; break;
                case 'A': semitone = 9; break;
                case 'B': semitone = 11; break;
                default: break;
            }
            if (semitone < 0)
                continue;

            size_t j = i + 1;
            if (j < s.size() && (s[j] == '#' || s[j] == 's' || s[j] == 'S'))
            {
                // Avoid false match like "As" inside words unless followed by octave digit
                if (s[j] == '#' || (j + 1 < s.size() && (std::isdigit(static_cast<unsigned char>(s[j + 1])) || s[j + 1] == '-')))
                {
                    ++semitone;
                    ++j;
                }
            }
            else if (j < s.size() && (s[j] == 'b' || s[j] == 'B'))
            {
                if (j + 1 < s.size() && (std::isdigit(static_cast<unsigned char>(s[j + 1])) || s[j + 1] == '-'))
                {
                    --semitone;
                    ++j;
                }
            }

            if (j >= s.size())
                continue;
            bool neg = false;
            if (s[j] == '-')
            {
                neg = true;
                ++j;
            }
            if (j >= s.size() || !std::isdigit(static_cast<unsigned char>(s[j])))
                continue;

            int octave = s[j] - '0';
            if (neg)
                octave = -octave;
            const int midi = (octave + 1) * 12 + semitone;
            if (midi >= 12 && midi <= 108)
                bestNote = midi;
        }
        return bestNote;
    }

    juce::AudioFormatManager formatManager;
    std::vector<std::unique_ptr<SampleBank>> ownedBanks;
    std::atomic<const SampleBank*> activeBank { nullptr };
};
} // namespace aether
