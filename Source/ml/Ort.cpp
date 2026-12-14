#include "Ort.h"
#include "../../ThirdParty/onnxruntime/include/onnxruntime_c_api.h"
#include <atomic>
#include <mutex>
#include <stdexcept>
#include <thread>


namespace a2m::ml
{
namespace
{
std::mutex loadLock;
std::unique_ptr<juce::DynamicLibrary> lib;
const OrtApi* gApi = nullptr;
OrtEnv* gEnv = nullptr;
OrtMemoryInfo* gMem = nullptr;

void check (OrtStatus* st)
{
    if (st == nullptr) return;
    const std::string msg = gApi->GetErrorMessage (st);
    gApi->ReleaseStatus (st);
    throw std::runtime_error (msg);
}
} // namespace

juce::String Runtime::libraryFileName()
{
   #if JUCE_WINDOWS
    return "onnxruntime.dll";
   #elif JUCE_MAC
    return "libonnxruntime.1.32.0.dylib";
   #else
    return "libonnxruntime.so.1.32.0";
   #endif
}

juce::String Runtime::load (const juce::File& library)
{
    std::lock_guard<std::mutex> lk (loadLock);
    if (gApi != nullptr) return {};
    if (! library.existsAsFile()) return "The model runtime is missing: " + library.getFullPathName();
    auto l = std::make_unique<juce::DynamicLibrary>();
    if (! l->open (library.getFullPathName())) return "Could not load the model runtime " + library.getFileName();
    using GetApiBase = const OrtApiBase* (ORT_API_CALL*) ();
    auto getBase = (GetApiBase) l->getFunction ("OrtGetApiBase");
    if (getBase == nullptr) return "The model runtime " + library.getFileName() + " is not ONNX Runtime.";
    const OrtApi* a = getBase()->GetApi (ORT_API_VERSION);
    if (a == nullptr) return "The model runtime " + library.getFileName() + " is too old (needs 1.32).";
    gApi = a;
    try
    {
        check (gApi->CreateEnv (ORT_LOGGING_LEVEL_ERROR, "Stemidi", &gEnv));
        check (gApi->CreateCpuMemoryInfo (OrtArenaAllocator, OrtMemTypeDefault, &gMem));
    }
    catch (const std::exception& e)
    {
        gApi = nullptr;
        return juce::String ("Could not start the model runtime: ") + e.what();
    }
    lib = std::move (l); // kept loaded for the life of the process
    return {};
}

bool Runtime::isLoaded() { return gApi != nullptr; }
const OrtApi* Runtime::api() { return gApi; }
OrtEnv* Runtime::env() { return gEnv; }
OrtMemoryInfo* Runtime::cpuMemory() { return gMem; }

//==============================================================================
Session::Session (const juce::File& model, int intraOpThreads, bool tryAccelerator, bool lowMemory)
{
    if (gApi == nullptr) throw std::runtime_error ("model runtime not loaded");
    OrtSessionOptions* opt = nullptr;
    check (gApi->CreateSessionOptions (&opt));
    struct OptGuard { OrtSessionOptions* o; ~OptGuard() { gApi->ReleaseSessionOptions (o); } } guard { opt };
    check (gApi->SetIntraOpNumThreads (opt, juce::jmax (1, intraOpThreads)));
    check (gApi->SetInterOpNumThreads (opt, 1));
    check (gApi->SetSessionGraphOptimizationLevel (opt, ORT_ENABLE_ALL));
    if (lowMemory) { check (gApi->DisableCpuMemArena (opt)); check (gApi->DisableMemPattern (opt)); }
   #if JUCE_MAC
    if (tryAccelerator)
    {
        // Core ML (GPU / Neural Engine). Falls back to the CPU when the provider is unavailable.
        const char* keys[] { "ModelFormat", "MLComputeUnits" };
        const char* vals[] { "MLProgram", "ALL" };
        if (auto* st = gApi->SessionOptionsAppendExecutionProvider (opt, "CoreML", keys, vals, 2)) gApi->ReleaseStatus (st);
        else accelerated = true;
    }
   #else
    juce::ignoreUnused (tryAccelerator);
   #endif
    auto create = [&]
    {
       #if JUCE_WINDOWS
        return gApi->CreateSession (gEnv, model.getFullPathName().toWideCharPointer(), opt, &session);
       #else
        return gApi->CreateSession (gEnv, model.getFullPathName().toRawUTF8(), opt, &session);
       #endif
    };
    if (auto* st = create())
    {
        if (! accelerated) check (st);
        gApi->ReleaseStatus (st);
        accelerated = false;
        OrtSessionOptions* cpu = nullptr;
        check (gApi->CreateSessionOptions (&cpu));
        struct G { OrtSessionOptions* o; ~G() { gApi->ReleaseSessionOptions (o); } } g2 { cpu };
        check (gApi->SetIntraOpNumThreads (cpu, juce::jmax (1, intraOpThreads)));
        check (gApi->SetSessionGraphOptimizationLevel (cpu, ORT_ENABLE_ALL));
        if (lowMemory) { check (gApi->DisableCpuMemArena (cpu)); check (gApi->DisableMemPattern (cpu)); }
        opt = cpu;
        check (create());
    }

    OrtAllocator* alloc = nullptr;
    check (gApi->GetAllocatorWithDefaultOptions (&alloc));
    char* name = nullptr;
    check (gApi->SessionGetInputName (session, 0, alloc, &name));
    inName = name;
    check (gApi->AllocatorFree (alloc, name));
    size_t numIn = 0;
    check (gApi->SessionGetInputCount (session, &numIn));
    for (size_t i = 0; i < numIn; ++i)
    {
        check (gApi->SessionGetInputName (session, i, alloc, &name));
        inNames.emplace_back (name);
        check (gApi->AllocatorFree (alloc, name));
    }
    size_t n = 0;
    check (gApi->SessionGetOutputCount (session, &n));
    for (size_t i = 0; i < n; ++i)
    {
        check (gApi->SessionGetOutputName (session, i, alloc, &name));
        outNames.emplace_back (name);
        check (gApi->AllocatorFree (alloc, name));
    }
}

Session::~Session()
{
    if (session != nullptr && gApi != nullptr) gApi->ReleaseSession (session);
}

std::vector<Session::Tensor> Session::run (const float* input, const std::vector<int64_t>& shape) const
{
    size_t count = 1;
    for (auto d : shape) count *= (size_t) d;
    OrtValue* in = nullptr;
    check (gApi->CreateTensorWithDataAsOrtValue (gMem, const_cast<float*> (input), count * sizeof (float), shape.data(),
                                                 shape.size(), ONNX_TENSOR_ELEMENT_DATA_TYPE_FLOAT, &in));
    std::vector<const char*> outN;
    for (auto& s : outNames) outN.push_back (s.c_str());
    std::vector<OrtValue*> outs (outNames.size(), nullptr);
    const char* inN = inName.c_str();
    OrtStatus* st = gApi->Run (session, nullptr, &inN, &in, 1, outN.data(), outN.size(), outs.data());
    gApi->ReleaseValue (in);
    check (st);
    return collect (outs);
}

std::vector<Session::Tensor> Session::runMany (const std::vector<const float*>& inputs, const std::vector<int64_t>& shape) const
{
    if (inputs.size() != inNames.size()) throw std::runtime_error ("wrong number of model inputs");
    size_t count = 1;
    for (auto d : shape) count *= (size_t) d;
    std::vector<OrtValue*> ins;
    struct R { std::vector<OrtValue*>& v; ~R() { for (auto* x : v) gApi->ReleaseValue (x); } } release { ins };
    for (auto* p : inputs)
    {
        OrtValue* in = nullptr;
        check (gApi->CreateTensorWithDataAsOrtValue (gMem, const_cast<float*> (p), count * sizeof (float), shape.data(),
                                                     shape.size(), ONNX_TENSOR_ELEMENT_DATA_TYPE_FLOAT, &in));
        ins.push_back (in);
    }
    std::vector<const char*> inN, outN;
    for (auto& s : inNames) inN.push_back (s.c_str());
    for (auto& s : outNames) outN.push_back (s.c_str());
    std::vector<OrtValue*> outs (outNames.size(), nullptr);
    check (gApi->Run (session, nullptr, inN.data(), ins.data(), ins.size(), outN.data(), outN.size(), outs.data()));
    return collect (outs);
}

std::vector<Session::Tensor> Session::collect (std::vector<OrtValue*>& outs)
{
    std::vector<Tensor> result;
    for (auto* v : outs)
    {
        Tensor t;
        OrtTensorTypeAndShapeInfo* info = nullptr;
        check (gApi->GetTensorTypeAndShape (v, &info));
        size_t dims = 0;
        check (gApi->GetDimensionsCount (info, &dims));
        t.shape.resize (dims);
        check (gApi->GetDimensions (info, t.shape.data(), dims));
        size_t elems = 0;
        check (gApi->GetTensorShapeElementCount (info, &elems));
        gApi->ReleaseTensorTypeAndShapeInfo (info);
        float* p = nullptr;
        check (gApi->GetTensorMutableData (v, (void**) &p));
        t.data.assign (p, p + elems);
        gApi->ReleaseValue (v);
        result.push_back (std::move (t));
    }
    return result;
}

} // namespace a2m::ml
