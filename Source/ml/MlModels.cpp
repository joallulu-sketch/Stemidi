#include "MlModels.h"
#include "Ort.h"
#include "BinaryData.h"
#include <cstdlib>
#include <cstring>
#include <mutex>

namespace a2m::ml
{
namespace
{
constexpr const char* kKaraUrl = "https://github.com/TRvlvr/model_repo/releases/download/all_public_uvr_models/UVR_MDXNET_KARA_2.onnx";
constexpr juce::int64 kKaraBytes = 52786726;
constexpr const char* kOrtBase = "https://github.com/microsoft/onnxruntime/releases/download/v1.32.0/";

struct RuntimeArchive { const char* file; juce::int64 bytes; const char* member; juce::int64 libBytes; };
RuntimeArchive archive()
{
   #if JUCE_WINDOWS
    return { "onnxruntime-win-x64-1.32.0.zip", 96945131, "onnxruntime-win-x64-1.32.0/lib/onnxruntime.dll", 20602168 };
   #elif JUCE_MAC
    return { "onnxruntime-osx-arm64-1.32.0.tgz", 38721388, "onnxruntime-osx-arm64-1.32.0/lib/libonnxruntime.1.32.0.dylib", 47589736 };
   #else
    return { "onnxruntime-linux-x64-1.32.0.tgz", 13425244, "onnxruntime-linux-x64-1.32.0/lib/libonnxruntime.so.1.32.0", 34824680 };
   #endif
}

juce::File modelFolder()
{
    if (auto env = juce::SystemStats::getEnvironmentVariable ("A2M_MODEL_DIR", {}); env.isNotEmpty()) return juce::File (env);
   #if JUCE_MAC
    return juce::File::getSpecialLocation (juce::File::userApplicationDataDirectory)
        .getChildFile ("Application Support").getChildFile ("Stemidi").getChildFile ("Models");
   #else
    return juce::File::getSpecialLocation (juce::File::userApplicationDataDirectory).getChildFile ("Stemidi").getChildFile ("Models");
   #endif
}
juce::File runtimeFile() { return modelFolder().getChildFile (Runtime::libraryFileName()); }
juce::File karaFile() { return modelFolder().getChildFile ("UVR_MDXNET_KARA_2.onnx"); }
juce::File bpFile() { return modelFolder().getChildFile ("basic-pitch-nmp.onnx"); }

// reads exactly n bytes (decompressing streams may return fewer per call)
bool readFully (juce::InputStream& in, char* dst, int n)
{
    int done = 0;
    while (done < n)
    {
        const int got = in.read (dst + done, n - done);
        if (got <= 0) return false;
        done += got;
    }
    return true;
}

// Minimal ustar reader: copies one regular file out of a .tgz
bool extractFromTgz (const juce::File& tgz, const juce::String& member, const juce::File& dest)
{
    juce::FileInputStream raw (tgz);
    if (! raw.openedOk()) return false;
    juce::GZIPDecompressorInputStream gz (&raw, false, juce::GZIPDecompressorInputStream::gzipFormat);
    char hdr[512];
    juce::String longName;
    for (;;)
    {
        if (! readFully (gz, hdr, 512)) return false;
        if (hdr[0] == 0) return false; // end of archive
        juce::String name = longName.isNotEmpty() ? longName : juce::String (juce::CharPointer_UTF8 (hdr), 100);
        longName = {};
        const juce::String prefix = juce::String (juce::CharPointer_UTF8 (hdr + 345), 155);
        if (prefix.isNotEmpty() && std::memcmp (hdr + 257, "ustar", 5) == 0) name = prefix + "/" + name;
        char sizeField[13] = {};
        std::memcpy (sizeField, hdr + 124, 12);
        const juce::int64 size = (juce::int64) std::strtoll (sizeField, nullptr, 8);
        const char type = hdr[156];
        const juce::int64 padded = (size + 511) / 512 * 512;
        if (type == 'L') // GNU long name
        {
            juce::MemoryBlock mb;
            gz.readIntoMemoryBlock (mb, (int) padded);
            longName = juce::String (juce::CharPointer_UTF8 ((const char*) mb.getData()), (size_t) size);
            continue;
        }
        if ((type == '0' || type == 0) && name == member)
        {
            dest.deleteFile();
            juce::FileOutputStream os (dest);
            if (! os.openedOk()) return false;
            juce::HeapBlock<char> buf (1 << 16);
            juce::int64 left = size;
            while (left > 0)
            {
                const int got = gz.read (buf.get(), (int) juce::jmin<juce::int64> (left, 1 << 16));
                if (got <= 0) return false;
                os.write (buf.get(), (size_t) got);
                left -= got;
            }
            os.flush();
            return os.getStatus().wasOk();
        }
        if (padded > 0) gz.skipNextBytes (padded);
    }
}

bool extractFromZip (const juce::File& zip, const juce::String& member, const juce::File& dest)
{
    juce::ZipFile z (zip);
    const int idx = z.getIndexOfFileName (member);
    if (idx < 0) return false;
    std::unique_ptr<juce::InputStream> in (z.createStreamForEntry (idx));
    if (in == nullptr) return false;
    dest.deleteFile();
    juce::FileOutputStream os (dest);
    if (! os.openedOk()) return false;
    os.writeFromInputStream (*in, -1);
    os.flush();
    return os.getStatus().wasOk();
}

// Never destroyed: the runtime library may already be gone when static destructors run.
std::shared_ptr<Session>& karaSession = *new std::shared_ptr<Session>();
std::shared_ptr<Session>& bpSession = *new std::shared_ptr<Session>();
std::mutex sessionLock;
} // namespace

bool Models::runtimeSupported()
{
   #if JUCE_MAC
    #if defined (__aarch64__) || defined (__arm64__)
    return true;
    #else
    return false; // Microsoft only ships ONNX Runtime 1.32 for Apple silicon Macs
    #endif
   #elif (JUCE_WINDOWS || JUCE_LINUX) && (defined (__x86_64__) || defined (_M_X64))
    return true;
   #else
    return false;
   #endif
}

juce::String Models::unsupportedReason()
{
    return "Lead / harmony / ad-lib vocals and the chord model need an Apple silicon Mac or 64-bit Windows/Linux "
           "(on an Apple silicon Mac, Cubase must not run under Rosetta).";
}

bool Models::runtimeInstalled() { return runtimeFile().getSize() == archive().libBytes; }
bool Models::karaokeInstalled() { return karaFile().getSize() == kKaraBytes; }

juce::int64 Models::bytesToDownload (bool needKaraoke)
{
    return (runtimeInstalled() ? 0 : archive().bytes) + (needKaraoke && ! karaokeInstalled() ? kKaraBytes : 0);
}

juce::String Models::prepare (bool needKaraoke, const Fetch& fetch)
{
    if (! runtimeSupported()) return unsupportedReason();
    const auto dir = modelFolder();
    dir.createDirectory();
    if (! runtimeInstalled())
    {
        const auto a = archive();
        const auto tmp = dir.getChildFile (a.file);
        auto err = fetch ({ "model runtime (ONNX Runtime by Microsoft)", juce::URL (juce::String (kOrtBase) + a.file), a.bytes }, tmp);
        if (err.isNotEmpty()) return err;
        const auto part = runtimeFile().withFileExtension ("part");
        const bool ok = juce::String (a.file).endsWith (".zip") ? extractFromZip (tmp, a.member, part) : extractFromTgz (tmp, a.member, part);
        tmp.deleteFile();
        if (! ok || part.getSize() != a.libBytes) { part.deleteFile(); return "Could not unpack the model runtime."; }
        runtimeFile().deleteFile();
        part.moveFileTo (runtimeFile());
       #if JUCE_MAC || JUCE_LINUX
        runtimeFile().setExecutePermission (true);
       #endif
    }
    if (needKaraoke && ! karaokeInstalled())
    {
        auto err = fetch ({ "vocal model (UVR Karaoke 2)", juce::URL (kKaraUrl), kKaraBytes }, karaFile());
        if (err.isNotEmpty()) return err;
    }
    if (bpFile().getSize() != BinaryData::basicpitch_nmp_onnxSize)
        if (! bpFile().replaceWithData (BinaryData::basicpitch_nmp_onnx, (size_t) BinaryData::basicpitch_nmp_onnxSize))
            return "Could not write " + bpFile().getFullPathName();
    if (auto err = Runtime::load (runtimeFile()); err.isNotEmpty()) return err;
    try
    {
        std::lock_guard<std::mutex> lk (sessionLock);
        if (needKaraoke && karaSession == nullptr) karaSession = std::make_shared<Session> (karaFile());
        if (bpSession == nullptr) bpSession = std::make_shared<Session> (bpFile());
    }
    catch (const std::exception& e) { return juce::String ("Could not open a model: ") + e.what(); }
    return {};
}

ChunkRunner Models::karaokeRunner()
{
    std::shared_ptr<Session> s;
    { std::lock_guard<std::mutex> lk (sessionLock); s = karaSession; }
    if (s == nullptr) throw std::runtime_error ("vocal model not loaded");
    return [s] (const std::vector<float>& in)
    {
        auto out = s->run (in.data(), { 1, 4, 2048, 256 });
        if (out.empty() || out[0].data.size() != in.size()) throw std::runtime_error ("unexpected vocal model output");
        return std::move (out[0].data);
    };
}

bp::WindowRunner Models::basicPitchRunner()
{
    std::shared_ptr<Session> s;
    { std::lock_guard<std::mutex> lk (sessionLock); s = bpSession; }
    if (s == nullptr) throw std::runtime_error ("chord model not loaded");
    // output order by name: StatefulPartitionedCall:0 contour, :1 note, :2 onset
    int noteIdx = -1, onsetIdx = -1;
    for (int i = 0; i < (int) s->outputNames().size(); ++i)
    {
        if (s->outputNames()[(size_t) i] == "StatefulPartitionedCall:1") noteIdx = i;
        if (s->outputNames()[(size_t) i] == "StatefulPartitionedCall:2") onsetIdx = i;
    }
    if (noteIdx < 0 || onsetIdx < 0) throw std::runtime_error ("unexpected chord model outputs");
    return [s, noteIdx, onsetIdx] (const float* w, std::vector<float>& note, std::vector<float>& onset)
    {
        auto out = s->run (w, { 1, bp::kWindow, 1 });
        note = std::move (out[(size_t) noteIdx].data);
        onset = std::move (out[(size_t) onsetIdx].data);
        if (note.size() != (size_t) bp::kAnnFrames * bp::kPitches || onset.size() != note.size())
            throw std::runtime_error ("unexpected chord model output size");
    };
}
} // namespace a2m::ml
