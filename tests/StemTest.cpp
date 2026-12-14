// Stem separation end-to-end test: separate a file with the plug-in's StemSeparator,
// write WAV + MIDI stems, report timing and note counts.
// Usage: A2MStemTest <audio file> <output folder> [4|6]
// The model is taken from A2M_MODEL_DIR (or the normal model folder) and downloaded if missing.
#include <JuceHeader.h>
#include "../Source/stems/StemSeparator.h"

int main (int argc, char** argv)
{
    std::setvbuf (stdout, nullptr, _IONBF, 0);
    if (argc < 3) { std::printf ("usage: A2MStemTest <audio> <outdir> [4|6]\n"); return 2; }
    juce::ScopedJuceInitialiser_GUI init;

    StemSeparator sep;
    StemSeparator::Request r;
    r.audioFile = juce::File (juce::String (argv[1]));
    r.outputFolder = juce::File (juce::String (argv[2]));

    // "--synth": make a 12 s test mix (kick/snare/hats + bass + chords) at 48 kHz
    if (juce::String (argv[1]) == "--synth")
    {
        const double sr = 48000.0, beat = 0.5;
        const int n = (int) (sr * 12.0);
        juce::AudioBuffer<float> mix (2, n);
        mix.clear();
        juce::Random rnd (7);
        auto add = [&] (int start, int len, std::function<float (double)> f)
        {
            for (int i = 0; i < len && start + i < n; ++i)
            {
                const float v = f (i / sr);
                mix.addSample (0, start + i, v);
                mix.addSample (1, start + i, v);
            }
        };
        const int bassNotes[] = { 45, 45, 41, 41, 48, 48, 43, 43 };
        for (int b = 0; b < 24; ++b)
        {
            const int st = (int) (b * beat * sr);
            if (b % 2 == 0) add (st, (int) (0.3 * sr), [] (double t) { return (float) (0.8 * std::sin (2 * juce::MathConstants<double>::pi * (50 * t + 3 * (1 - std::exp (-t * 30)))) * std::exp (-t * 9)); });
            else add (st, (int) (0.2 * sr), [&] (double t) { return (float) ((rnd.nextFloat() * 2 - 1) * 0.5 * std::exp (-t * 18)); });
            add (st + (int) (0.25 * sr), (int) (0.05 * sr), [&] (double t) { return (float) ((rnd.nextFloat() * 2 - 1) * 0.2 * std::exp (-t * 60)); });
            const double f = 440.0 * std::pow (2.0, (bassNotes[(b / 3) % 8] - 69) / 12.0);
            add (st, (int) (0.45 * sr), [f] (double t) { double v = 0; for (int h = 1; h < 8; ++h) v += std::sin (2 * juce::MathConstants<double>::pi * f * h * t) / (h * h); return (float) (0.5 * v * std::exp (-t * 3)); });
        }
        for (int c = 0; c < 6; ++c)
            for (int m : { 57, 60, 64 })
            {
                const double f = 440.0 * std::pow (2.0, (m + (c % 2) * 2 - 69) / 12.0);
                add ((int) (c * 2.0 * sr), (int) (1.9 * sr), [f] (double t) { double v = 0; for (int h = 1; h < 6; ++h) v += std::sin (2 * juce::MathConstants<double>::pi * f * h * t) / std::pow (h, 1.6); return (float) (0.08 * v * std::exp (-t * 0.8)); });
            }
        mix.applyGain (0.9f / juce::jmax (0.001f, mix.getMagnitude (0, n)));
        r.outputFolder.createDirectory();
        r.audioFile = r.outputFolder.getChildFile ("synth-mix.wav");
        r.audioFile.deleteFile();
        juce::WavAudioFormat wav;
        auto os = r.audioFile.createOutputStream();
        std::unique_ptr<juce::AudioFormatWriter> w (wav.createWriterFor (os.get(), sr, 2, 24, {}, 0));
        os.release();
        const int reps = juce::jmax (1, juce::SystemStats::getEnvironmentVariable ("A2M_SYNTH_REPEAT", "1").getIntValue());
        for (int k = 0; k < reps; ++k) w->writeFromAudioSampleBuffer (mix, 0, n);
        w.reset();
    }
    r.splitDrums = juce::SystemStats::getEnvironmentVariable ("A2M_SPLIT_DRUMS", "1") != "0";
    r.cpuUse = 2;
    r.cleanup = (float) juce::SystemStats::getEnvironmentVariable ("A2M_CLEANUP", "0.6").getDoubleValue();
    r.rebuildDrums = juce::SystemStats::getEnvironmentVariable ("A2M_REBUILD", "1") != "0";
    r.splitVocals = juce::SystemStats::getEnvironmentVariable ("A2M_SPLIT_VOCALS", "1") != "0";
    r.chordModel = juce::SystemStats::getEnvironmentVariable ("A2M_CHORDS", "1") != "0";
    r.rebuildInstruments = juce::SystemStats::getEnvironmentVariable ("A2M_REBUILD_INST", "0") != "0";
    r.model = (argc > 3 && juce::String (argv[3]) == "6") ? StemSeparator::Model::SixStems : StemSeparator::Model::FourStems;
    r.bpm = 120.0;
    std::printf ("model folder: %s (installed=%d)\n", StemSeparator::getModelFolder().getFullPathName().toRawUTF8(),
                 (int) StemSeparator::isModelInstalled (r.model));

    const auto t0 = juce::Time::getMillisecondCounterHiRes();
    const auto err = sep.start (r);
    if (err.isNotEmpty()) { std::printf ("start failed: %s\n", err.toRawUTF8()); return 1; }

    juce::String lastStage;
    int lastPct = -1;
    while (sep.isBusy())
    {
        juce::MessageManager::getInstance()->runDispatchLoopUntil (200);
        const auto st = sep.getStage();
        const int pct = (int) (sep.getProgress() * 100.0f);
        if (st != lastStage || pct / 10 != lastPct / 10)
        {
            std::printf ("  [%6.1fs] %3d%%  %s\n", (juce::Time::getMillisecondCounterHiRes() - t0) / 1000.0, pct, st.toRawUTF8());
            lastStage = st; lastPct = pct;
        }
    }
    juce::MessageManager::getInstance()->runDispatchLoopUntil (100);
    const double secs = (juce::Time::getMillisecondCounterHiRes() - t0) / 1000.0;
    std::printf ("%s\n", sep.getLastMessage().toRawUTF8());
    std::printf ("total time %.1f s\n", secs);

    int ok = 0, bassNotes = 0, pieces = 0, kickNotes = 0, snareNotes = 0;
    for (const auto& s : sep.getStems())
    {
        std::printf ("  %-7s silent=%d mode=%-5s notes=%4d wav=%d mid=%d\n", s.name.toRawUTF8(), (int) s.silent, s.modeLabel.toRawUTF8(),
                     (int) s.notes.size(), (int) s.wavFile.existsAsFile(), (int) s.midiFile.existsAsFile());
        if (s.isDrumPiece()) { ++pieces; if (s.name == "kick") kickNotes = (int) s.notes.size(); if (s.name == "snare") snareNotes = (int) s.notes.size(); }
        else if (! s.isPart()) ok += s.wavFile.existsAsFile() ? 1 : 0;
        if (s.name == "bass") bassNotes = (int) s.notes.size();
    }
    const bool all = r.outputFolder.getChildFile ("All stems.mid").existsAsFile();
    std::printf ("All stems.mid: %d\n", (int) all);
    const auto& t = sep.getTempo();
    std::printf ("tempo: detected=%d song=%.2f used=%.2f downbeat=%.3f lead-in=%.3f\n", (int) t.detected, t.songBpm, t.usedBpm, t.downbeatSec, t.leadInSec);
    const bool drumsOk = ! r.splitDrums || (pieces == 4 && kickNotes > 0 && snareNotes > 0);
    const bool pass = ok == (r.model == StemSeparator::Model::SixStems ? 6 : 4) && all && bassNotes > 0 && drumsOk;
    std::printf ("RESULT: %s\n", pass ? "PASS" : "FAIL");
    return pass ? 0 : 1;
}
