// Instant replay: Windows Media Foundation (video) + WASAPI (microphone).
// This file talks only to Windows, so it does not include any Geode headers.
#include "ClipEnc.hpp"

#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <Windows.h>
#include <initguid.h>
#include <mfapi.h>
#include <mfidl.h>
#include <mfreadwrite.h>
#include <mmdeviceapi.h>
#include <audioclient.h>

#include <algorithm>
#include <atomic>
#include <cmath>
#include <chrono>
#include <condition_variable>
#include <cstring>
#include <deque>
#include <filesystem>
#include <mutex>
#include <thread>
#include <vector>

namespace clipenc {

namespace {

namespace fs = std::filesystem;
constexpr int kRate = 48000;           // every clip's sound is 48 kHz stereo
constexpr double kPiece = 10.0;        // seconds per piece on disk

// WASAPI ids (written out here so we don't depend on which .lib has them)
GUID const kClsidDeviceEnum = {0xBCDE0395, 0xE52F, 0x467C, {0x8E, 0x3D, 0xC4, 0x57, 0x92, 0x91, 0x69, 0x2E}};
GUID const kIidDeviceEnum = {0xA95664D2, 0x9614, 0x4F35, {0xA7, 0x46, 0xDE, 0x8D, 0xB6, 0x36, 0x17, 0xE6}};
GUID const kIidAudioClient = {0x1CB9AD4C, 0xDBFA, 0x4C32, {0xB1, 0x78, 0xC2, 0xF5, 0x68, 0xA7, 0x03, 0xB2}};
GUID const kIidCaptureClient = {0xC8ADBD64, 0xE71E, 0x48A0, {0xA4, 0xDE, 0x18, 0x5C, 0x39, 0x5C, 0xD3, 0x17}};
GUID const kSubFloat = {0x00000003, 0x0000, 0x0010, {0x80, 0x00, 0x00, 0xAA, 0x00, 0x38, 0x9B, 0x71}};

template <class T>
void release(T*& p) {
    if (p) {
        p->Release();
        p = nullptr;
    }
}

std::wstring widen(std::string const& s) {
    if (s.empty()) return {};
    int n = MultiByteToWideChar(CP_UTF8, 0, s.data(), static_cast<int>(s.size()), nullptr, 0);
    std::wstring w(static_cast<size_t>(n), L'\0');
    MultiByteToWideChar(CP_UTF8, 0, s.data(), static_cast<int>(s.size()), w.data(), n);
    return w;
}

fs::path u8(std::string const& s) { return fs::path(widen(s)); }

// ---------------------------------------------------------------- sound: a ring per source, 48 kHz stereo floats
struct Ring {
    std::mutex mx;
    std::deque<float> data;  // L R L R ...
    // resampler state (source rate -> 48 kHz), linear
    double pos = 0.0;
    float lastL = 0.f, lastR = 0.f;
    bool primed = false;

    void push(float const* in, unsigned frames, int channels, int rate, float vol) {
        if (channels <= 0 || rate <= 0 || frames == 0) return;
        std::lock_guard<std::mutex> lock(mx);
        double step = static_cast<double>(rate) / kRate;  // source frames per output frame
        auto at = [&](long long i, int ch) -> float {
            if (i < 0) return ch == 0 ? lastL : lastR;
            int c = channels > 1 ? ch : 0;
            return in[static_cast<size_t>(i) * static_cast<size_t>(channels) + static_cast<size_t>(c)];
        };
        if (!primed) {
            lastL = at(0, 0);
            lastR = at(0, 1);
            primed = true;
        }
        // pos is where the next output frame sits, counted from the frame before this block (-1)
        while (pos < static_cast<double>(frames) - 1.0 + 1e-9) {
            long long i0 = static_cast<long long>(std::floor(pos));
            double f = pos - static_cast<double>(i0);
            float l = at(i0, 0) + (at(i0 + 1, 0) - at(i0, 0)) * static_cast<float>(f);
            float r = at(i0, 1) + (at(i0 + 1, 1) - at(i0, 1)) * static_cast<float>(f);
            data.push_back(l * vol);
            data.push_back(r * vol);
            pos += step;
        }
        pos -= static_cast<double>(frames);
        lastL = at(static_cast<long long>(frames) - 1, 0);
        lastR = at(static_cast<long long>(frames) - 1, 1);
        // never keep more than 2 seconds waiting (the recorder fell behind or stopped)
        while (data.size() > static_cast<size_t>(kRate) * 4u) data.pop_front();
    }

    // takes n frames (pads with silence), keeps it in step: if far too much waits, drop the extra
    void take(float* out, size_t n, size_t keepAhead) {
        std::lock_guard<std::mutex> lock(mx);
        size_t frames = data.size() / 2;
        size_t limit = n + keepAhead + static_cast<size_t>(kRate) / 5;  // 0.2 s slack
        if (frames > limit) {
            size_t drop = frames - (n + keepAhead);
            data.erase(data.begin(), data.begin() + static_cast<std::ptrdiff_t>(drop * 2));
            frames -= drop;
        }
        size_t got = std::min(frames, n);
        for (size_t i = 0; i < got * 2; i++) out[i] += data[i];
        data.erase(data.begin(), data.begin() + static_cast<std::ptrdiff_t>(got * 2));
    }

    void clear(size_t silenceFrames) {
        std::lock_guard<std::mutex> lock(mx);
        data.assign(silenceFrames * 2, 0.f);
        pos = 0.0;
        primed = false;
    }
};

// ---------------------------------------------------------------- a tiny font for the "CHEATS ON" stamp
// 5x7 letters, one byte per row (low 5 bits)
uint8_t const* glyph(char c) {
    static uint8_t const C[7] = {0x0E, 0x11, 0x10, 0x10, 0x10, 0x11, 0x0E};
    static uint8_t const H[7] = {0x11, 0x11, 0x11, 0x1F, 0x11, 0x11, 0x11};
    static uint8_t const E[7] = {0x1F, 0x10, 0x10, 0x1E, 0x10, 0x10, 0x1F};
    static uint8_t const A[7] = {0x0E, 0x11, 0x11, 0x1F, 0x11, 0x11, 0x11};
    static uint8_t const T[7] = {0x1F, 0x04, 0x04, 0x04, 0x04, 0x04, 0x04};
    static uint8_t const S[7] = {0x0F, 0x10, 0x10, 0x0E, 0x01, 0x01, 0x1E};
    static uint8_t const O[7] = {0x0E, 0x11, 0x11, 0x11, 0x11, 0x11, 0x0E};
    static uint8_t const N[7] = {0x11, 0x19, 0x15, 0x13, 0x11, 0x11, 0x11};
    static uint8_t const sp[7] = {0, 0, 0, 0, 0, 0, 0};
    switch (c) {
        case 'C': return C;
        case 'H': return H;
        case 'E': return E;
        case 'A': return A;
        case 'T': return T;
        case 'S': return S;
        case 'O': return O;
        case 'N': return N;
        default: return sp;
    }
}

// burns a red "CHEATS ON" box into the top-left corner (picture is bottom row first)
void stampCheats(uint8_t* bgra, int w, int h) {
    char const* text = "CHEATS ON";
    int dot = std::max(2, h / 240);
    int len = static_cast<int>(std::strlen(text));
    int boxW = (len * 6 + 3) * dot, boxH = 11 * dot;
    int x0 = 8 * dot / 2, y0 = 8 * dot / 2;  // from the top-left
    auto put = [&](int x, int y, uint8_t b, uint8_t g, uint8_t r) {
        if (x < 0 || y < 0 || x >= w || y >= h) return;
        uint8_t* p = bgra + (static_cast<size_t>(h - 1 - y) * static_cast<size_t>(w) + static_cast<size_t>(x)) * 4u;
        p[0] = b;
        p[1] = g;
        p[2] = r;
        p[3] = 255;
    };
    for (int y = 0; y < boxH; y++)
        for (int x = 0; x < boxW; x++) put(x0 + x, y0 + y, 40, 40, 220);
    for (int i = 0; i < len; i++) {
        uint8_t const* gph = glyph(text[i]);
        for (int row = 0; row < 7; row++)
            for (int col = 0; col < 5; col++)
                if (gph[row] & (0x10 >> col))
                    for (int dy = 0; dy < dot; dy++)
                        for (int dx = 0; dx < dot; dx++)
                            put(x0 + (2 + i * 6 + col) * dot + dx, y0 + (2 + row) * dot + dy, 255, 255, 255);
    }
}

// BGRA (bottom row first) -> NV12 (top row first), BT.709 limited range
void toNv12(uint8_t const* bgra, int w, int h, uint8_t* out) {
    uint8_t* Y = out;
    uint8_t* UV = out + static_cast<size_t>(w) * static_cast<size_t>(h);
    for (int y = 0; y < h; y++) {
        uint8_t const* row = bgra + static_cast<size_t>(h - 1 - y) * static_cast<size_t>(w) * 4u;
        uint8_t* yr = Y + static_cast<size_t>(y) * static_cast<size_t>(w);
        for (int x = 0; x < w; x++) {
            int b = row[x * 4], g = row[x * 4 + 1], r = row[x * 4 + 2];
            yr[x] = static_cast<uint8_t>((47 * r + 157 * g + 16 * b + 4096 + 128) >> 8);
        }
    }
    for (int y = 0; y < h / 2; y++) {
        uint8_t const* r0 = bgra + static_cast<size_t>(h - 1 - 2 * y) * static_cast<size_t>(w) * 4u;
        uint8_t const* r1 = bgra + static_cast<size_t>(h - 2 - 2 * y) * static_cast<size_t>(w) * 4u;
        uint8_t* uv = UV + static_cast<size_t>(y) * static_cast<size_t>(w);
        for (int x = 0; x < w / 2; x++) {
            int b = 0, g = 0, r = 0;
            for (uint8_t const* p : {r0 + x * 8, r0 + x * 8 + 4, r1 + x * 8, r1 + x * 8 + 4}) {
                b += p[0];
                g += p[1];
                r += p[2];
            }
            b = (b + 2) >> 2;
            g = (g + 2) >> 2;
            r = (r + 2) >> 2;
            uv[x * 2] = static_cast<uint8_t>(std::clamp((-26 * r - 87 * g + 112 * b + 32768 + 128) >> 8, 0, 255));
            uv[x * 2 + 1] = static_cast<uint8_t>(std::clamp((112 * r - 102 * g - 10 * b + 32768 + 128) >> 8, 0, 255));
        }
    }
}

// ---------------------------------------------------------------- one 10-second piece
struct Piece {
    fs::path path;
    double start = 0.0;  // recording clock
    double length = 0.0;
};

struct Writer {
    IMFSinkWriter* w = nullptr;
    DWORD vs = 0, as = 0;
    bool audio = false;

    bool open(fs::path const& path, Settings const& s, bool withAudio, std::string& err) {
        IMFAttributes* attr = nullptr;
        MFCreateAttributes(&attr, 2);
        if (attr) attr->SetUINT32(MF_READWRITE_ENABLE_HARDWARE_TRANSFORMS, TRUE);  // the graphics chip encodes (Quick Sync etc.)
        HRESULT hr = MFCreateSinkWriterFromURL(path.wstring().c_str(), nullptr, attr, &w);
        release(attr);
        if (FAILED(hr) || !w) {
            err = "Couldn't make the replay files. Is the disk full?";
            return false;
        }
        IMFMediaType* t = nullptr;
        MFCreateMediaType(&t);
        if (!t) return fail(err, "Windows' video encoder isn't available.");
        t->SetGUID(MF_MT_MAJOR_TYPE, MFMediaType_Video);
        t->SetGUID(MF_MT_SUBTYPE, MFVideoFormat_H264);
        t->SetUINT32(MF_MT_AVG_BITRATE, s.bitrate);
        t->SetUINT32(MF_MT_INTERLACE_MODE, MFVideoInterlace_Progressive);
        MFSetAttributeSize(t, MF_MT_FRAME_SIZE, static_cast<UINT32>(s.width), static_cast<UINT32>(s.height));
        MFSetAttributeRatio(t, MF_MT_FRAME_RATE, static_cast<UINT32>(s.fps), 1);
        MFSetAttributeRatio(t, MF_MT_PIXEL_ASPECT_RATIO, 1, 1);
        hr = w->AddStream(t, &vs);
        release(t);
        if (FAILED(hr)) return fail(err, "Windows' encoder doesn't like this video size. Try 720p.");
        MFCreateMediaType(&t);
        if (!t) return fail(err, "Windows' video encoder isn't available.");
        t->SetGUID(MF_MT_MAJOR_TYPE, MFMediaType_Video);
        t->SetGUID(MF_MT_SUBTYPE, MFVideoFormat_NV12);
        t->SetUINT32(MF_MT_INTERLACE_MODE, MFVideoInterlace_Progressive);
        t->SetUINT32(MF_MT_DEFAULT_STRIDE, static_cast<UINT32>(s.width));
        MFSetAttributeSize(t, MF_MT_FRAME_SIZE, static_cast<UINT32>(s.width), static_cast<UINT32>(s.height));
        MFSetAttributeRatio(t, MF_MT_FRAME_RATE, static_cast<UINT32>(s.fps), 1);
        MFSetAttributeRatio(t, MF_MT_PIXEL_ASPECT_RATIO, 1, 1);
        hr = w->SetInputMediaType(vs, t, nullptr);
        release(t);
        if (FAILED(hr)) return fail(err, "Windows' encoder can't take this size / frame rate. Try 720p, 30 FPS.");

        audio = withAudio;
        if (audio) {
            MFCreateMediaType(&t);
            if (t) {
                t->SetGUID(MF_MT_MAJOR_TYPE, MFMediaType_Audio);
                t->SetGUID(MF_MT_SUBTYPE, MFAudioFormat_AAC);
                t->SetUINT32(MF_MT_AUDIO_BITS_PER_SAMPLE, 16);
                t->SetUINT32(MF_MT_AUDIO_SAMPLES_PER_SECOND, kRate);
                t->SetUINT32(MF_MT_AUDIO_NUM_CHANNELS, 2);
                t->SetUINT32(MF_MT_AUDIO_AVG_BYTES_PER_SECOND, 20000);  // 160 kbps
                hr = w->AddStream(t, &as);
                release(t);
            } else {
                hr = E_FAIL;
            }
            if (SUCCEEDED(hr)) {
                MFCreateMediaType(&t);
                if (t) {
                    t->SetGUID(MF_MT_MAJOR_TYPE, MFMediaType_Audio);
                    t->SetGUID(MF_MT_SUBTYPE, MFAudioFormat_PCM);
                    t->SetUINT32(MF_MT_AUDIO_BITS_PER_SAMPLE, 16);
                    t->SetUINT32(MF_MT_AUDIO_SAMPLES_PER_SECOND, kRate);
                    t->SetUINT32(MF_MT_AUDIO_NUM_CHANNELS, 2);
                    t->SetUINT32(MF_MT_AUDIO_BLOCK_ALIGNMENT, 4);
                    t->SetUINT32(MF_MT_AUDIO_AVG_BYTES_PER_SECOND, kRate * 4);
                    hr = w->SetInputMediaType(as, t, nullptr);
                    release(t);
                }
            }
            if (FAILED(hr)) return fail(err, "Windows' sound encoder (AAC) isn't available, so clips can't have sound.");
        }
        if (FAILED(w->BeginWriting())) return fail(err, "Windows' encoder refused to start.");
        return true;
    }

    bool fail(std::string& err, char const* why) {
        err = why;
        release(w);
        return false;
    }

    bool video(uint8_t const* nv12, size_t bytes, LONGLONG t, LONGLONG d) {
        IMFMediaBuffer* buf = nullptr;
        if (FAILED(MFCreateMemoryBuffer(static_cast<DWORD>(bytes), &buf)) || !buf) return false;
        BYTE* dst = nullptr;
        if (SUCCEEDED(buf->Lock(&dst, nullptr, nullptr))) {
            std::memcpy(dst, nv12, bytes);
            buf->Unlock();
        }
        buf->SetCurrentLength(static_cast<DWORD>(bytes));
        bool ok = writeBuf(vs, buf, t, d);
        release(buf);
        return ok;
    }

    bool sound(int16_t const* pcm, size_t frames, LONGLONG t) {
        if (!audio || frames == 0) return true;
        DWORD bytes = static_cast<DWORD>(frames * 4u);
        IMFMediaBuffer* buf = nullptr;
        if (FAILED(MFCreateMemoryBuffer(bytes, &buf)) || !buf) return false;
        BYTE* dst = nullptr;
        if (SUCCEEDED(buf->Lock(&dst, nullptr, nullptr))) {
            std::memcpy(dst, pcm, bytes);
            buf->Unlock();
        }
        buf->SetCurrentLength(bytes);
        bool ok = writeBuf(as, buf, t, static_cast<LONGLONG>(frames) * 10000000LL / kRate);
        release(buf);
        return ok;
    }

    bool writeBuf(DWORD stream, IMFMediaBuffer* buf, LONGLONG t, LONGLONG d) {
        IMFSample* s = nullptr;
        MFCreateSample(&s);
        if (!s) return false;
        s->AddBuffer(buf);
        s->SetSampleTime(t);
        s->SetSampleDuration(d);
        bool ok = SUCCEEDED(w->WriteSample(stream, s));
        release(s);
        return ok;
    }

    bool close() {
        if (!w) return false;
        bool ok = SUCCEEDED(w->Finalize());
        release(w);
        return ok;
    }
};

// ---------------------------------------------------------------- everything the threads share
struct Frame {
    std::vector<uint8_t> px;
    double t = 0.0;
    bool cheat = false;
};

struct State {
    Settings s;
    std::atomic<bool> run{false};
    std::thread enc, mic;
    std::mutex mx;
    std::condition_variable cv;
    std::deque<Frame> frames;      // waiting to be encoded
    std::vector<Frame> spare;      // reused picture buffers (no new memory every frame)
    std::string err;
    Ring game, micRing;
    std::atomic<bool> micOk{false};
    std::atomic<bool> wantSave{false};
    std::string savePath;
    std::thread saver;
    std::atomic<int> saveState{0};
    std::string saveMsg;
    double audioStart = 0.0;
};

// never destroyed: when the game closes, Windows ends the threads by itself
// (destroying a std::thread that's still "running" would crash the game on exit)
State& st() {
    static State* s = new State();
    return *s;
}

void setErr(std::string const& e) {
    std::lock_guard<std::mutex> lock(st().mx);
    st().err = e;
}

// ---------------------------------------------------------------- the microphone (WASAPI, shared mode)
void micThread() {
    auto& S = st();
    CoInitializeEx(nullptr, COINIT_MULTITHREADED);
    IMMDeviceEnumerator* en = nullptr;
    IMMDevice* dev = nullptr;
    IAudioClient* client = nullptr;
    IAudioCaptureClient* cap = nullptr;
    WAVEFORMATEX* wf = nullptr;
    bool ok = SUCCEEDED(CoCreateInstance(kClsidDeviceEnum, nullptr, CLSCTX_ALL, kIidDeviceEnum, reinterpret_cast<void**>(&en))) && en &&
              SUCCEEDED(en->GetDefaultAudioEndpoint(eCapture, eConsole, &dev)) && dev &&
              SUCCEEDED(dev->Activate(kIidAudioClient, CLSCTX_ALL, nullptr, reinterpret_cast<void**>(&client))) && client &&
              SUCCEEDED(client->GetMixFormat(&wf)) && wf &&
              SUCCEEDED(client->Initialize(AUDCLNT_SHAREMODE_SHARED, 0, 1000000, 0, wf, nullptr)) &&
              SUCCEEDED(client->GetService(kIidCaptureClient, reinterpret_cast<void**>(&cap))) && cap &&
              SUCCEEDED(client->Start());
    if (ok) {
        bool isFloat = wf->wFormatTag == 3 /* WAVE_FORMAT_IEEE_FLOAT */ ||
                       (wf->wFormatTag == 0xFFFE /* WAVE_FORMAT_EXTENSIBLE */ &&
                        std::memcmp(&reinterpret_cast<WAVEFORMATEXTENSIBLE*>(wf)->SubFormat, &kSubFloat, sizeof(GUID)) == 0);
        int ch = wf->nChannels, bits = wf->wBitsPerSample, rate = static_cast<int>(wf->nSamplesPerSec);
        if (!(isFloat && bits == 32) && bits != 16) ok = false;
        S.micOk = ok;
        std::vector<float> conv;
        while (ok && S.run) {
            UINT32 n = 0;
            if (FAILED(cap->GetNextPacketSize(&n))) break;
            while (n > 0) {
                BYTE* data = nullptr;
                UINT32 frames = 0;
                DWORD flags = 0;
                if (FAILED(cap->GetBuffer(&data, &frames, &flags, nullptr, nullptr))) break;
                conv.assign(static_cast<size_t>(frames) * static_cast<size_t>(ch), 0.f);
                if (!(flags & AUDCLNT_BUFFERFLAGS_SILENT) && data) {
                    if (isFloat) std::memcpy(conv.data(), data, conv.size() * sizeof(float));
                    else
                        for (size_t i = 0; i < conv.size(); i++) conv[i] = reinterpret_cast<int16_t const*>(data)[i] / 32768.f;
                }
                cap->ReleaseBuffer(frames);
                // a mic with 1 channel goes to both ears
                S.micRing.push(conv.data(), frames, ch, rate, S.s.micVolume);
                if (FAILED(cap->GetNextPacketSize(&n))) break;
            }
            std::this_thread::sleep_for(std::chrono::milliseconds(10));
        }
        client->Stop();
    }
    S.micOk = false;
    if (wf) CoTaskMemFree(wf);
    release(cap);
    release(client);
    release(dev);
    release(en);
    CoUninitialize();
}

// ---------------------------------------------------------------- gluing pieces into one clip
bool join(std::vector<Piece> const& pieces, fs::path const& out, std::string& err) {
    IMFSinkWriter* w = nullptr;
    if (FAILED(MFCreateSinkWriterFromURL(out.wstring().c_str(), nullptr, nullptr, &w)) || !w) {
        err = "Couldn't make the clip file.";
        return false;
    }
    DWORD outVideo = 0, outAudio = 0;
    bool hasVideo = false, hasAudio = false, began = false, ok = true;
    LONGLONG offset = 0;
    for (size_t pi = 0; pi < pieces.size() && ok; pi++) {
        IMFSourceReader* r = nullptr;
        if (FAILED(MFCreateSourceReaderFromURL(pieces[pi].path.wstring().c_str(), nullptr, &r)) || !r) continue;
        // which stream is which
        std::vector<int> kind;  // 0 video, 1 audio, -1 other
        for (DWORD i = 0;; i++) {
            IMFMediaType* t = nullptr;
            if (FAILED(r->GetNativeMediaType(i, 0, &t)) || !t) break;
            GUID major{};
            t->GetGUID(MF_MT_MAJOR_TYPE, &major);
            int k = std::memcmp(&major, &MFMediaType_Video, sizeof(GUID)) == 0   ? 0
                    : std::memcmp(&major, &MFMediaType_Audio, sizeof(GUID)) == 0 ? 1
                                                                                   : -1;
            kind.push_back(k);
            if (!began) {
                // the first piece decides the clip's streams; samples are copied as-is (no re-encoding)
                DWORD idx = 0;
                if ((k == 0 && !hasVideo) || (k == 1 && !hasAudio)) {
                    if (SUCCEEDED(w->AddStream(t, &idx)) && SUCCEEDED(w->SetInputMediaType(idx, t, nullptr))) {
                        if (k == 0) {
                            outVideo = idx;
                            hasVideo = true;
                        } else {
                            outAudio = idx;
                            hasAudio = true;
                        }
                    }
                }
            }
            release(t);
        }
        if (!began) {
            if (!hasVideo || FAILED(w->BeginWriting())) {
                release(r);
                ok = false;
                err = "Couldn't start writing the clip.";
                break;
            }
            began = true;
        }
        r->SetStreamSelection(static_cast<DWORD>(MF_SOURCE_READER_ALL_STREAMS), TRUE);
        size_t live = 0;
        for (int k : kind) live += (k == 0 && hasVideo) || (k == 1 && hasAudio) ? 1 : 0;
        for (size_t i = 0; i < kind.size(); i++)
            if (!((kind[i] == 0 && hasVideo) || (kind[i] == 1 && hasAudio))) r->SetStreamSelection(static_cast<DWORD>(i), FALSE);
        LONGLONG end = 0;
        size_t ended = 0;
        while (ended < live) {
            DWORD idx = 0, flags = 0;
            LONGLONG ts = 0;
            IMFSample* smp = nullptr;
            if (FAILED(r->ReadSample(static_cast<DWORD>(MF_SOURCE_READER_ANY_STREAM), 0, &idx, &flags, &ts, &smp))) {
                release(smp);
                break;
            }
            if (smp && idx < kind.size()) {
                LONGLONG dur = 0;
                smp->GetSampleDuration(&dur);
                smp->SetSampleTime(ts + offset);
                end = std::max(end, ts + dur);
                DWORD target = kind[idx] == 0 ? outVideo : outAudio;
                if (FAILED(w->WriteSample(target, smp))) ok = false;
            }
            release(smp);
            if (flags & MF_SOURCE_READERF_ENDOFSTREAM) ended++;
            if (flags & MF_SOURCE_READERF_ERROR) break;
            if (!ok) break;
        }
        release(r);
        offset += end;
        if (!ok) err = "Windows couldn't copy a piece into the clip.";
    }
    bool fin = began && SUCCEEDED(w->Finalize());
    release(w);
    if (ok && !fin) err = "Windows couldn't finish the clip file.";
    return ok && fin;
}

// ---------------------------------------------------------------- the recording thread
void encThread() {
    auto& S = st();
    CoInitializeEx(nullptr, COINIT_MULTITHREADED);
    if (FAILED(MFStartup(MF_VERSION, MFSTARTUP_LITE))) {
        setErr("Windows' video encoder isn't available on this PC.");
        S.run = false;
        CoUninitialize();
        return;
    }
    Settings const& s = S.s;
    bool withAudio = s.gameSound || s.mic;
    std::vector<Piece> done;  // finished pieces, oldest first
    Writer cur;
    Piece piece;
    long long counter = 0;
    long long audioOut = 0;  // frames of sound written so far
    long long pieceAudio0 = 0;
    LONGLONG lastVideo = -1;
    std::vector<uint8_t> nv12(static_cast<size_t>(s.width) * static_cast<size_t>(s.height) * 3u / 2u);
    std::vector<float> mix;
    std::vector<int16_t> pcm;
    size_t gameAhead = static_cast<size_t>(s.gameLatency * kRate);

    auto openPiece = [&]() -> bool {
        piece = Piece{};
        piece.path = u8(s.folder) / ("piece-" + std::to_string(counter++) + ".mp4");
        piece.start = S.audioStart + static_cast<double>(audioOut) / kRate;  // video and sound start together
        pieceAudio0 = audioOut;
        lastVideo = -1;
        std::string err;
        if (!cur.open(piece.path, s, withAudio, err)) {
            setErr(err);
            return false;
        }
        return true;
    };
    auto closePiece = [&]() {
        piece.length = static_cast<double>(audioOut - pieceAudio0) / kRate;
        if (lastVideo >= 0) piece.length = std::max(piece.length, static_cast<double>(lastVideo) / 1e7);
        if (cur.close() && piece.length > 0.2) done.push_back(piece);
        else {
            std::error_code ec;
            fs::remove(piece.path, ec);
        }
        // forget pieces that are too old (but never while a clip is being glued)
        double keep = s.keepSeconds + kPiece + 2.0;
        double total = 0.0;
        for (auto const& p : done) total += p.length;
        while (!done.empty() && total - done.front().length >= keep && S.saveState != 1) {
            std::error_code ec;
            fs::remove(done.front().path, ec);
            total -= done.front().length;
            done.erase(done.begin());
        }
    };

    S.audioStart = now();
    bool alive = openPiece();
    while (S.run && alive) {
        Frame f;
        bool have = false;
        {
            std::unique_lock<std::mutex> lock(S.mx);
            S.cv.wait_for(lock, std::chrono::milliseconds(20), [&] { return !S.frames.empty() || !S.run || S.wantSave; });
            if (!S.frames.empty()) {
                f = std::move(S.frames.front());
                S.frames.pop_front();
                have = true;
            }
        }
        // sound up to now (the clock decides how much; game + mic are mixed in)
        if (withAudio) {
            long long due = static_cast<long long>((now() - S.audioStart) * kRate);
            if (due > audioOut) {
                size_t n = static_cast<size_t>(std::min<long long>(due - audioOut, kRate));
                mix.assign(n * 2, 0.f);
                if (s.gameSound) S.game.take(mix.data(), n, gameAhead);
                if (s.mic) S.micRing.take(mix.data(), n, 0);
                pcm.resize(n * 2);
                for (size_t i = 0; i < n * 2; i++) pcm[i] = static_cast<int16_t>(std::clamp(mix[i], -1.f, 1.f) * 32767.f);
                LONGLONG t = (audioOut - pieceAudio0) * 10000000LL / kRate;
                if (!cur.sound(pcm.data(), n, t)) {
                    setErr("Windows' sound encoder stopped working.");
                    alive = false;
                }
                audioOut += static_cast<long long>(n);
            }
        } else {
            audioOut = static_cast<long long>((now() - S.audioStart) * kRate);  // keeps the piece clock moving
        }
        if (have && alive) {
            if (f.cheat) stampCheats(f.px.data(), s.width, s.height);
            toNv12(f.px.data(), s.width, s.height, nv12.data());
            LONGLONG t = static_cast<LONGLONG>(std::max(0.0, f.t - piece.start) * 1e7);
            LONGLONG d = 10000000LL / s.fps;
            if (t <= lastVideo) t = lastVideo + 1;
            if (!cur.video(nv12.data(), nv12.size(), t, d)) {
                setErr("Windows' video encoder stopped working.");
                alive = false;
            }
            lastVideo = t;
            std::lock_guard<std::mutex> lock(S.mx);
            if (S.spare.size() < 4) S.spare.push_back(std::move(f));
        }
        // a new piece every 10 seconds, or right now if a clip was asked for
        bool save = S.wantSave.exchange(false);
        double len = static_cast<double>(audioOut - pieceAudio0) / kRate;
        if (alive && (save || len >= kPiece)) {
            closePiece();
            if (save && S.saveState != 1) {
                // glue the newest pieces that cover keepSeconds
                std::vector<Piece> use;
                double total = 0.0;
                for (auto it = done.rbegin(); it != done.rend() && total < s.keepSeconds; ++it) {
                    use.insert(use.begin(), *it);
                    total += it->length;
                }
                std::string out;
                {
                    std::lock_guard<std::mutex> lock(S.mx);
                    out = S.savePath;
                }
                if (S.saver.joinable()) S.saver.join();
                if (use.empty()) {
                    S.saveMsg = "Nothing recorded yet. Play a little first!";
                    S.saveState = 3;
                } else {
                    S.saveState = 1;
                    S.saver = std::thread([use, out]() {
                        CoInitializeEx(nullptr, COINIT_MULTITHREADED);
                        MFStartup(MF_VERSION, MFSTARTUP_LITE);
                        std::string err;
                        fs::path dst = u8(out);
                        std::error_code ec;
                        fs::create_directories(dst.parent_path(), ec);
                        bool good = join(use, dst, err);
                        if (!good) {
                            // plan B: keep the pieces themselves, so nothing is lost
                            fs::remove(dst, ec);
                            fs::path dir = dst;
                            dir.replace_extension();
                            dir += L" (pieces)";
                            fs::create_directories(dir, ec);
                            int n = 1;
                            for (auto const& p : use) fs::copy_file(p.path, dir / ("part " + std::to_string(n++) + ".mp4"), fs::copy_options::overwrite_existing, ec);
                            st().saveMsg = err + " Saved it as pieces instead: " + std::string(reinterpret_cast<char const*>(dir.u8string().c_str()));
                            st().saveState = ec ? 3 : 2;
                        } else {
                            st().saveMsg = std::string(reinterpret_cast<char const*>(dst.u8string().c_str()));
                            st().saveState = 2;
                        }
                        MFShutdown();
                        CoUninitialize();
                    });
                }
            }
            alive = openPiece();
        }
    }
    if (cur.w) cur.close();
    if (S.saver.joinable()) S.saver.join();
    std::error_code ec;
    for (auto const& p : done) fs::remove(p.path, ec);
    fs::remove(piece.path, ec);
    MFShutdown();
    CoUninitialize();
    S.run = false;
}

}  // namespace

double now() {
    static LARGE_INTEGER freq = [] {
        LARGE_INTEGER f;
        QueryPerformanceFrequency(&f);
        return f;
    }();
    LARGE_INTEGER c;
    QueryPerformanceCounter(&c);
    return static_cast<double>(c.QuadPart) / static_cast<double>(freq.QuadPart);
}

bool start(Settings const& s, std::string& err) {
    stop();
    auto& S = st();
    S.s = s;
    S.s.width &= ~1;
    S.s.height &= ~1;
    {
        std::lock_guard<std::mutex> lock(S.mx);
        S.err.clear();
        S.frames.clear();
    }
    std::error_code ec;
    fs::path dir = u8(s.folder);
    fs::remove_all(dir, ec);  // old pieces from last time
    fs::create_directories(dir, ec);
    if (ec) {
        err = "Couldn't make the replay folder.";
        return false;
    }
    S.game.clear(static_cast<size_t>(s.gameLatency * kRate));
    S.micRing.clear(0);
    S.wantSave = false;
    S.run = true;
    S.enc = std::thread(encThread);
    if (s.mic) S.mic = std::thread(micThread);
    return true;
}

void stop() {
    auto& S = st();
    S.run = false;
    S.cv.notify_all();
    if (S.enc.joinable()) S.enc.join();
    if (S.mic.joinable()) S.mic.join();
    std::lock_guard<std::mutex> lock(S.mx);
    S.frames.clear();
}

bool running() { return st().run; }

std::string lastError() {
    std::lock_guard<std::mutex> lock(st().mx);
    return st().err;
}

bool micWorking() { return st().micOk; }

bool wantsFrame() {
    auto& S = st();
    if (!S.run) return false;
    std::lock_guard<std::mutex> lock(S.mx);
    return S.frames.size() < 3;  // the encoder is keeping up
}

void pushFrame(uint8_t const* bgra, double time, bool cheating) {
    auto& S = st();
    if (!S.run) return;
    size_t bytes = static_cast<size_t>(S.s.width) * static_cast<size_t>(S.s.height) * 4u;
    Frame f;
    {
        std::lock_guard<std::mutex> lock(S.mx);
        if (S.frames.size() >= 3) return;
        if (!S.spare.empty()) {
            f = std::move(S.spare.back());
            S.spare.pop_back();
        }
    }
    f.px.resize(bytes);
    std::memcpy(f.px.data(), bgra, bytes);
    f.t = time;
    f.cheat = cheating;
    {
        std::lock_guard<std::mutex> lock(S.mx);
        S.frames.push_back(std::move(f));
    }
    S.cv.notify_one();
}

void pushGameSound(float const* in, unsigned frames, int channels, int rate) {
    auto& S = st();
    if (!S.run || !S.s.gameSound) return;
    S.game.push(in, frames, channels, rate, S.s.gameVolume);
}

void saveClip(std::string const& pathUtf8) {
    auto& S = st();
    if (!S.run || S.saveState == 1) return;
    {
        std::lock_guard<std::mutex> lock(S.mx);
        S.savePath = pathUtf8;
    }
    S.saveMsg.clear();
    S.wantSave = true;
    S.cv.notify_one();
}

int saveState() { return st().saveState; }
std::string saveMessage() { return st().saveState == 1 ? std::string() : st().saveMsg; }
void clearSaveState() {
    if (st().saveState != 1) st().saveState = 0;
}

}  // namespace clipenc
