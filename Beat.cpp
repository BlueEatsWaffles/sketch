#include "Beat.hpp"
#include "Config.hpp"
#include "Util.hpp"

#include <Geode/Geode.hpp>

#include <atomic>
#include <cmath>
#include <cstring>

using namespace geode::prelude;

namespace beat {

namespace {

// The sound thread finds the beats, the game thread reads them.
std::atomic<unsigned> g_beats{0};
std::atomic<float> g_lowAvg{0.f};

// sound-thread only
float g_lp = 0.f;          // the sound with the high parts filtered out (bass)
float g_lpK = 0.02f;       // filter strength (set from the sample rate)
float g_slow = 0.f;        // the bass loudness over the last second or so
float g_prevFast = 0.f;
double g_since = 10.0;     // seconds since the last beat
double g_rate = 48000.0;

FMOD::DSP* g_dsp = nullptr;
FMOD::ChannelGroup* g_master = nullptr;

float g_pulse = 0.f;
unsigned g_seen = 0;

FMOD_RESULT F_CALL listen(FMOD_DSP_STATE*, float* in, float* out, unsigned int length, int inChannels, int* outChannels) {
    // pass the sound through untouched
    int outCh = outChannels ? *outChannels : inChannels;
    for (unsigned int s = 0; s < length; s++)
        for (int ch = 0; ch < outCh; ch++)
            out[s * static_cast<unsigned>(outCh) + static_cast<unsigned>(ch)] =
                ch < inChannels ? in[s * static_cast<unsigned>(inChannels) + static_cast<unsigned>(ch)] : 0.f;
    if (inChannels <= 0 || length == 0) return FMOD_OK;

    // how loud the bass is in this little piece of sound
    double sum = 0.0;
    for (unsigned int s = 0; s < length; s++) {
        float mono = 0.f;
        for (int ch = 0; ch < inChannels; ch++) mono += in[s * static_cast<unsigned>(inChannels) + static_cast<unsigned>(ch)];
        mono /= static_cast<float>(inChannels);
        g_lp += (mono - g_lp) * g_lpK;
        sum += static_cast<double>(g_lp) * static_cast<double>(g_lp);
    }
    float fast = static_cast<float>(sum / static_cast<double>(length));
    double secs = static_cast<double>(length) / g_rate;
    g_since += secs;
    // the slow average follows over about 1.5 seconds
    float a = static_cast<float>(1.0 - std::exp(-secs / 1.5));
    g_slow += (fast - g_slow) * a;
    g_lowAvg.store(g_slow, std::memory_order_relaxed);

    // a beat: the bass jumps well above what it usually is (and not too soon after the last one)
    bool rising = fast > g_prevFast;
    if (rising && fast > g_slow * 1.55f && fast > 2e-5f && g_since > 0.26) {
        g_since = 0.0;
        g_beats.fetch_add(1u, std::memory_order_relaxed);
    }
    g_prevFast = fast;
    return FMOD_OK;
}

void stopListening() {
    if (g_dsp) {
        if (g_master) g_master->removeDSP(g_dsp);
        g_dsp->release();
    }
    g_dsp = nullptr;
    g_master = nullptr;
}

void startListening() {
    if (g_dsp) return;
    auto engine = FMODAudioEngine::sharedEngine();
    FMOD::System* sys = engine ? engine->m_system : nullptr;
    if (!sys) return;
    int rate = 0;
    if (sys->getSoftwareFormat(&rate, nullptr, nullptr) == FMOD_OK && rate > 0) g_rate = static_cast<double>(rate);
    // one-pole low-pass at about 150 Hz: keeps the kick drums and bass
    g_lpK = static_cast<float>(1.0 - std::exp(-2.0 * 3.14159265358979 * 150.0 / g_rate));
    FMOD_DSP_DESCRIPTION desc;
    std::memset(&desc, 0, sizeof(desc));
    desc.pluginsdkversion = FMOD_PLUGIN_SDK_VERSION;
    std::strncpy(desc.name, "sketch beat drawing", sizeof(desc.name) - 1);
    desc.version = 0x00010000;
    desc.numinputbuffers = 1;
    desc.numoutputbuffers = 1;
    desc.read = listen;
    FMOD::DSP* dsp = nullptr;
    if (sys->createDSP(&desc, &dsp) != FMOD_OK || !dsp) return;
    FMOD::ChannelGroup* master = nullptr;
    if (sys->getMasterChannelGroup(&master) != FMOD_OK || !master || master->addDSP(FMOD_CHANNELCONTROL_DSP_HEAD, dsp) != FMOD_OK) {
        dsp->release();
        return;
    }
    g_dsp = dsp;
    g_master = master;
}

}  // namespace

void tick(float dt) {
    auto const& c = cfg();
    bool want = c.beatDraw && c.vision;
    if (want && !g_dsp) startListening();
    else if (!want && g_dsp) stopListening();
    if (!want) {
        g_pulse = 0.f;
        return;
    }
    unsigned now = g_beats.load(std::memory_order_relaxed);
    if (now != g_seen) {
        g_seen = now;
        g_pulse = 1.f;
    }
    if (dt > 0.f && dt < 1.f) g_pulse *= std::exp(-dt * 6.5f);  // fades in about a third of a second
    if (g_pulse < 0.002f) g_pulse = 0.f;
}

float pulse() { return util::clamp(g_pulse * cfg().beatStrength, 0.f, 2.f); }
unsigned count() { return g_seen; }
bool listening() { return g_dsp != nullptr; }

}  // namespace beat
