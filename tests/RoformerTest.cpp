// Checks the BS-RoFormer engine against the PyTorch reference shipped with the model, then
// times a full separation. Usage: A2MRoformerTest <onnxruntime library> <model.onnx> <ref dir> [wav]
#include <JuceHeader.h>
#include "../Source/stems/RoFormer.h"
using namespace a2m::stems::roformer;

static std::vector<float> loadRaw (const juce::File& f)
{
    juce::MemoryBlock mb; f.loadFileAsData (mb);
    std::vector<float> v (mb.getSize() / 4); std::memcpy (v.data(), mb.getData(), v.size() * 4); return v;
}
static double relErr (const float* a, const float* b, size_t n)
{
    double e = 0, r = 0;
    for (size_t i = 0; i < n; ++i) { e += (a[i] - b[i]) * (double) (a[i] - b[i]); r += (double) b[i] * b[i]; }
    return std::sqrt (e / juce::jmax (1e-20, r));
}

int main (int argc, char** argv)
{
    if (argc < 4) { std::puts ("usage: A2MRoformerTest <ort lib> <model> <ref dir> [wav]"); return 2; }
    if (auto e = a2m::ml::Runtime::load (juce::File (argv[1])); e.isNotEmpty()) { std::printf ("runtime: %s\n", e.toRawUTF8()); return 1; }
    const juce::File model (argv[2]), dir (argv[3]);
    const auto audio = loadRaw (dir.getChildFile ("ref_input_audio.f32"));
    const auto sre = loadRaw (dir.getChildFile ("ref_spec_real.f32")), sim = loadRaw (dir.getChildFile ("ref_spec_imag.f32"));
    const auto ore = loadRaw (dir.getChildFile ("ref_out_spec_real.f32")), oim = loadRaw (dir.getChildFile ("ref_out_spec_imag.f32"));
    const auto ref = loadRaw (dir.getChildFile ("ref_ref_audio.f32"));
    const size_t plane = (size_t) kBins * kFrames;
    int fails = 0;
    Transform tf;
    const bool quick = juce::SystemStats::getEnvironmentVariable ("A2M_QUICK", {}).isNotEmpty();
    if (! quick) {
    std::vector<float> re (plane), im (plane), y (kChunk);
    tf.stft (audio.data(), re.data(), im.data());
    const double e1 = relErr (re.data(), sre.data(), plane), e2 = relErr (im.data(), sim.data(), plane);
    std::printf ("STFT  rel error re %.2e im %.2e\n", e1, e2);
    if (e1 > 1e-4 || e2 > 1e-4) ++fails;
    double worst = 0;
    for (int k = 0; k < 12; ++k)
    {
        tf.istft (ore.data() + k * plane, oim.data() + k * plane, y.data());
        worst = std::max (worst, relErr (y.data(), ref.data() + (size_t) k * kChunk, kChunk));
    }
    std::printf ("iSTFT rel error %.2e\n", worst);
    if (worst > 1e-4) ++fails;

    a2m::stems::SeparationOutput out;
    std::atomic<bool> cancel { false };
    auto t0 = juce::Time::getMillisecondCounterHiRes();
    auto err = separate (model, audio.data(), audio.data() + kChunk, kChunk, 2, 1, cancel, [] (float) {}, out, false);
    if (! err.empty()) { std::printf ("separate: %s\n", err.c_str()); return 1; }
    double pipe = 0;
    for (int s = 0; s < 6; ++s)
        pipe = std::max (pipe, relErr (out.left[(size_t) s].data(), ref.data() + (size_t) (s * 2) * kChunk, kChunk));
    std::printf ("pipeline rel error %.2e (%.1f s)\n", pipe, (juce::Time::getMillisecondCounterHiRes() - t0) / 1000.0);
    if (pipe > 1e-3) ++fails;
    }
    std::atomic<bool> cancel { false };
    std::string err;

    if (argc > 4)
    {
        juce::AudioFormatManager fm; fm.registerBasicFormats();
        std::unique_ptr<juce::AudioFormatReader> r (fm.createReaderFor (juce::File (argv[4])));
        const int n = (int) juce::jmin<juce::int64> (r->lengthInSamples, (juce::int64) (r->sampleRate * 30));
        juce::AudioBuffer<float> b (2, n); r->read (&b, 0, n, 0, true, true);
        const int overlap = argc > 5 ? juce::String (argv[5]).getIntValue() : 2;
        auto t0 = juce::Time::getMillisecondCounterHiRes();
        a2m::stems::SeparationOutput o2;
        const bool demucs = argc > 6;
        if (demucs) err = a2m::stems::separate (argv[6], b.getReadPointer (0), b.getReadPointer (1), n, juce::SystemStats::getNumCpus(), cancel, [] (float) {}, o2);
        else err = separate (model, b.getReadPointer (0), b.getReadPointer (1), n, juce::SystemStats::getNumCpus(), overlap, cancel, [] (float) {}, o2, true);
        const double secs = (juce::Time::getMillisecondCounterHiRes() - t0) / 1000.0;
        std::printf ("%.1f s of audio, overlap %d: %.1f s (%.2fx real time) %s\n", n / r->sampleRate, overlap, secs, secs / (n / r->sampleRate), err.c_str());
        juce::WavAudioFormat wav;
        for (int s = 0; s < (int) o2.names.size(); ++s)
        {
            auto f = juce::File (argv[4]).getSiblingFile (juce::String (demucs ? "dmx_" : "rof_") + o2.names[(size_t) s] + ".wav");
            f.deleteFile();
            std::unique_ptr<juce::AudioFormatWriter> w (wav.createWriterFor (new juce::FileOutputStream (f), 44100, 2, 24, {}, 0));
            const float* ch[] { o2.left[(size_t) s].data(), o2.right[(size_t) s].data() };
            w->writeFromFloatArrays (ch, 2, n);
        }
    }
    std::printf (fails ? "FAIL\n" : "PASS\n");
    if (argc > 4) std::fflush (stdout);
    return fails ? 1 : 0;
}
