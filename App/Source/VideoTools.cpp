#if defined (_WIN32) && ! defined (_WIN32_WINNT)
 #define _WIN32_WINNT 0x0A00   // the transcoding API (Windows 7 and later)
#endif
#include "VideoTools.h"
#include <juce_events/juce_events.h>
#include <thread>

#if JUCE_WINDOWS
 #include <windows.h>
 #include <mfapi.h>
 #include <mfidl.h>
 #include <mferror.h>
#endif

namespace roomtone::video {

// ---------------------------------------------------------------- the length, from the file's "mvhd" box

namespace {
    juce::uint64 be (juce::InputStream& in, int bytes)
    {
        juce::uint64 v = 0;
        for (int i = 0; i < bytes; ++i) v = (v << 8) | (juce::uint8) in.readByte();
        return v;
    }

    double findDuration (juce::InputStream& in, juce::int64 end, int depth)
    {
        while (in.getPosition() + 8 <= end && ! in.isExhausted())
        {
            const auto start = in.getPosition();
            juce::uint64 size = be (in, 4);
            char type[5] = {};
            in.read (type, 4);
            if (size == 1) size = be (in, 8);
            else if (size == 0) size = (juce::uint64) (end - start);
            if (size < 8) return 0;
            const auto boxEnd = start + (juce::int64) size;
            const juce::String t (type, 4);
            if (t == "moov" && depth == 0) return findDuration (in, boxEnd, 1);
            if (t == "mvhd" && depth == 1)
            {
                const int version = in.readByte();
                in.skipNextBytes (3);
                juce::uint64 scale, dur;
                if (version == 1) { in.skipNextBytes (16); scale = be (in, 4); dur = be (in, 8); }
                else { in.skipNextBytes (8); scale = be (in, 4); dur = be (in, 4); }
                return scale > 0 ? (double) dur / (double) scale : 0.0;
            }
            if (! in.setPosition (boxEnd)) return 0;
        }
        return 0;
    }
}

double durationSeconds (const juce::File& f)
{
    juce::FileInputStream in (f);
    if (! in.openedOk()) return 0;
    return findDuration (in, in.getTotalLength(), 0);
}

// ---------------------------------------------------------------- making it smaller (Windows: Media Foundation)

#if JUCE_WINDOWS
namespace {
    template <typename T> struct Com
    {
        T* p = nullptr;
        ~Com() { if (p) p->Release(); }
        T** operator&() { return &p; }
        T* operator->() const { return p; }
        operator T*() const { return p; }
    };

    juce::String hr (const char* what, HRESULT h) { return juce::String (what) + " (error 0x" + juce::String::toHexString ((int) h) + ")"; }

    juce::String transcode (const juce::File& in, const juce::File& out)
    {
        if (FAILED (MFStartup (MF_VERSION, MFSTARTUP_FULL))) return "Media Foundation isn't available on this computer";
        struct Shut { ~Shut() { MFShutdown(); } } shut;
        HRESULT h;
        Com<IMFSourceResolver> resolver;
        if (FAILED (h = MFCreateSourceResolver (&resolver))) return hr ("couldn't start", h);
        MF_OBJECT_TYPE ot = MF_OBJECT_INVALID;
        Com<IUnknown> unk;
        if (FAILED (h = resolver->CreateObjectFromURL (in.getFullPathName().toWideCharPointer(), MF_RESOLUTION_MEDIASOURCE, nullptr, &ot, &unk)))
            return hr ("couldn't open the video", h);
        Com<IMFMediaSource> source;
        if (FAILED (h = unk->QueryInterface (IID_PPV_ARGS (&source)))) return hr ("couldn't open the video", h);

        // what's in it: the picture's size, and whether it has sound
        UINT32 w = 1280, ht = 720;
        bool hasAudio = false;
        {
            Com<IMFPresentationDescriptor> pd;
            if (SUCCEEDED (source->CreatePresentationDescriptor (&pd)))
            {
                DWORD n = 0;
                pd->GetStreamDescriptorCount (&n);
                for (DWORD i = 0; i < n; ++i)
                {
                    BOOL sel = FALSE;
                    Com<IMFStreamDescriptor> sd;
                    if (FAILED (pd->GetStreamDescriptorByIndex (i, &sel, &sd))) continue;
                    Com<IMFMediaTypeHandler> th;
                    if (FAILED (sd->GetMediaTypeHandler (&th))) continue;
                    GUID major = GUID_NULL;
                    th->GetMajorType (&major);
                    if (major == MFMediaType_Audio) hasAudio = true;
                    if (major == MFMediaType_Video)
                    {
                        Com<IMFMediaType> mt;
                        if (SUCCEEDED (th->GetCurrentMediaType (&mt))) MFGetAttributeSize (mt, MF_MT_FRAME_SIZE, &w, &ht);
                    }
                }
            }
        }
        // 640 pixels on the long side (640 x 360 for 16:9), never bigger than it was; sizes kept even
        UINT32 ow = 640, oh = 360;
        if (w > 0 && ht > 0)
        {
            if (w >= ht) { ow = juce::jmin<UINT32> (640, w); oh = (UINT32) juce::roundToInt (ow * (double) ht / w); }
            else { oh = juce::jmin<UINT32> (640, ht); ow = (UINT32) juce::roundToInt (oh * (double) w / ht); }
            ow &= ~1u; oh &= ~1u;
        }

        Com<IMFTranscodeProfile> prof;
        if (FAILED (h = MFCreateTranscodeProfile (&prof))) return hr ("couldn't set up", h);
        Com<IMFAttributes> va;
        MFCreateAttributes (&va, 8);
        va->SetGUID (MF_MT_SUBTYPE, MFVideoFormat_H264);
        MFSetAttributeSize (va, MF_MT_FRAME_SIZE, ow, oh);
        MFSetAttributeRatio (va, MF_MT_FRAME_RATE, 30, 1);
        MFSetAttributeRatio (va, MF_MT_PIXEL_ASPECT_RATIO, 1, 1);
        va->SetUINT32 (MF_MT_AVG_BITRATE, 900000);
        va->SetUINT32 (MF_MT_INTERLACE_MODE, MFVideoInterlace_Progressive);
        prof->SetVideoAttributes (va);
        if (hasAudio)
        {
            Com<IMFAttributes> aa;
            MFCreateAttributes (&aa, 6);
            aa->SetGUID (MF_MT_SUBTYPE, MFAudioFormat_AAC);
            aa->SetUINT32 (MF_MT_AUDIO_NUM_CHANNELS, 2);
            aa->SetUINT32 (MF_MT_AUDIO_SAMPLES_PER_SECOND, 44100);
            aa->SetUINT32 (MF_MT_AUDIO_BITS_PER_SAMPLE, 16);
            aa->SetUINT32 (MF_MT_AUDIO_AVG_BYTES_PER_SECOND, 12000);   // 96 kbit/s
            aa->SetUINT32 (MF_MT_AUDIO_BLOCK_ALIGNMENT, 1);
            prof->SetAudioAttributes (aa);
        }
        Com<IMFAttributes> ca;
        MFCreateAttributes (&ca, 1);
        ca->SetGUID (MF_TRANSCODE_CONTAINERTYPE, MFTranscodeContainerType_MPEG4);
        prof->SetContainerAttributes (ca);

        out.deleteFile();
        Com<IMFTopology> topo;
        if (FAILED (h = MFCreateTranscodeTopology (source, out.getFullPathName().toWideCharPointer(), prof, &topo)))
        {
            source->Shutdown();
            return hr ("couldn't set up the conversion", h);
        }
        Com<IMFMediaSession> session;
        if (FAILED (h = MFCreateMediaSession (nullptr, &session))) { source->Shutdown(); return hr ("couldn't start", h); }
        session->SetTopology (0, topo);
        PROPVARIANT start;
        PropVariantInit (&start);
        juce::String err;
        if (FAILED (h = session->Start (&GUID_NULL, &start))) err = hr ("couldn't start", h);
        for (bool running = err.isEmpty(); running;)
        {
            Com<IMFMediaEvent> ev;
            if (FAILED (h = session->GetEvent (0, &ev))) { err = hr ("stopped", h); break; }
            MediaEventType type = MEUnknown;
            HRESULT status = S_OK;
            ev->GetType (&type);
            ev->GetStatus (&status);
            if (FAILED (status)) { err = hr ("the conversion failed", status); break; }
            if (type == MESessionEnded) { session->Close(); continue; }
            if (type == MESessionClosed) running = false;
        }
        session->Shutdown();
        source->Shutdown();
        if (err.isEmpty() && ! out.existsAsFile()) err = "nothing came out";
        return err;
    }
}
#endif

bool canCompress()
{
   #if JUCE_WINDOWS
    return true;
   #else
    return false;
   #endif
}

void compress (const juce::File& in, const juce::File& out, std::function<void (juce::String)> done)
{
    std::thread ([in, out, done] {
       #if JUCE_WINDOWS
        CoInitializeEx (nullptr, COINIT_MULTITHREADED);
        auto err = transcode (in, out);
        CoUninitialize();
       #else
        juce::String err = "Making videos smaller works on Windows; on this computer, export the clip at 720p or smaller first.";
        juce::ignoreUnused (in, out);
       #endif
        juce::MessageManager::callAsync ([done, err] { done (err); });
    }).detach();
}

void play (const juce::File& f)
{
    f.startAsProcess();
}

} // namespace roomtone::video
