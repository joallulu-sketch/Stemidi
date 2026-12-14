// Minimal ONNX Runtime wrapper. The runtime library (MIT, Microsoft) is loaded at run time from the
// Stemidi model folder, so the plug-in itself stays small and still loads when the runtime is missing.
// Sessions are created with one intra-op thread: Stemidi runs several chunks in parallel on its own
// low-priority threads instead, which keeps the CPU setting (Light / Balanced / Fastest) meaningful.
#pragma once
#include <JuceHeader.h>
#include <memory>
#include <string>
#include <vector>

struct OrtApi;
struct OrtEnv;
struct OrtSession;
struct OrtMemoryInfo;
struct OrtValue;

namespace a2m::ml
{
class Runtime
{
public:
    // Loads the library (once per process). Returns an empty string on success.
    static juce::String load (const juce::File& library);
    static bool isLoaded();
    static const OrtApi* api();
    static OrtEnv* env();
    static OrtMemoryInfo* cpuMemory();
    static juce::String libraryFileName(); // platform-specific name in the model folder
};

class Session
{
public:
    // Message-free, any thread. Throws std::runtime_error on failure.
    explicit Session (const juce::File& model, int intraOpThreads = 1, bool tryAccelerator = false, bool lowMemory = false);
    bool usesAccelerator() const noexcept { return accelerated; }
    ~Session();

    struct Tensor
    {
        std::vector<int64_t> shape;
        std::vector<float> data;
    };

    // Single float input -> all float outputs (in model order). Thread-safe: Run may be called
    // concurrently from several threads on one session.
    std::vector<Tensor> run (const float* input, const std::vector<int64_t>& shape) const;

    // Several float inputs of the same shape, fed by name in model order.
    std::vector<Tensor> runMany (const std::vector<const float*>& inputs, const std::vector<int64_t>& shape) const;

    const std::string& inputName() const noexcept { return inName; }
    const std::vector<std::string>& outputNames() const noexcept { return outNames; }

private:
    OrtSession* session = nullptr;
    std::string inName;
    std::vector<std::string> inNames;
    bool accelerated = false;
    static std::vector<Tensor> collect (std::vector<OrtValue*>&);
    std::vector<std::string> outNames;
    JUCE_DECLARE_NON_COPYABLE (Session)
};

} // namespace a2m::ml
