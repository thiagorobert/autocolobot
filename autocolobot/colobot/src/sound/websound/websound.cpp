/*
 * Autocolobot web build: the sound backend for the browser (Web Audio). See websound.h.
 */
#include "sound/websound/websound.h"

#include "common/logger.h"

#include <algorithm>
#include <cstdlib>

#include <emscripten.h>

namespace
{
CWebSound* g_webSound = nullptr;
} // namespace

// The page's mixer is Module.acSound (autocolobot/web/acsound.js). Every call is a no-op without it.
EM_JS(int, acsnd_has_mixer, (), {
    return Module['acSound'] ? 1 : 0;
});
EM_JS(void, acsnd_play, (int id, int sound, float x, float y, float z, int relative, float amplitude, float frequency, int loop), {
    var m = Module['acSound']; if (m) m.play(id, sound, x, y, z, relative, amplitude, frequency, loop);
});
EM_JS(void, acsnd_set, (int id, float amplitude, float frequency), {
    var m = Module['acSound']; if (m) m.set(id, amplitude, frequency);
});
EM_JS(void, acsnd_pos, (int id, float x, float y, float z), {
    var m = Module['acSound']; if (m) m.pos(id, x, y, z);
});
EM_JS(void, acsnd_restart, (int id), {
    var m = Module['acSound']; if (m) m.restart(id);
});
EM_JS(void, acsnd_stop, (int id), {
    var m = Module['acSound']; if (m) m.stop(id);
});
EM_JS(void, acsnd_stop_all, (), {
    var m = Module['acSound']; if (m) m.stopAll();
});
EM_JS(void, acsnd_mute, (int mute), {
    var m = Module['acSound']; if (m) m.mute(mute);
});
EM_JS(void, acsnd_listener, (float ex, float ey, float ez, float lx, float ly, float lz), {
    var m = Module['acSound']; if (m) m.listener(ex, ey, ez, lx, ly, lz);
});
EM_JS(void, acsnd_frame, (float gameDt), {
    var m = Module['acSound']; if (m) m.frame(gameDt);
});
EM_JS(void, acsnd_volume, (int audio, int music), {
    var m = Module['acSound']; if (m) m.volume(audio, music);
});
EM_JS(void, acsnd_music, (const char* name, int repeat, float fade), {
    var m = Module['acSound']; if (m) m.music(UTF8ToString(name), repeat, fade);
});
EM_JS(void, acsnd_stop_music, (float fade), {
    var m = Module['acSound']; if (m) m.stopMusic(fade);
});

extern "C" EMSCRIPTEN_KEEPALIVE void acsnd_ended(int id);
extern "C" EMSCRIPTEN_KEEPALIVE void acsnd_ended(int id)
{
    if (g_webSound != nullptr)
        g_webSound->VoiceEnded(id);
}

CWebSound::CWebSound()
{
    g_webSound = this;
}

CWebSound::~CWebSound()
{
    StopAll();
    g_webSound = nullptr;
}

bool CWebSound::Create()
{
    const char* trace = std::getenv("COLOBOT_SOUND_TRACE");
    m_trace = trace != nullptr && trace[0] != '\0' && trace[0] != '0';
    GetLogger()->Info("Web sound: %s%s\n", acsnd_has_mixer() ? "the page's Web Audio mixer (Module.acSound)" : "no mixer on the page (silent)",
                      m_trace ? "; ACSND trace on" : "");
    return true;
}

bool CWebSound::Cache(SoundType sound, const std::string& file)
{
    return true;   // the mixer fetches and decodes its own files
}

void CWebSound::CacheMusic(const std::string& file)
{
}

bool CWebSound::IsCached(SoundType sound)
{
    return false;   // as the null backend
}

bool CWebSound::IsCachedMusic(const std::string& file)
{
    return false;
}

bool CWebSound::GetEnable()
{
    return true;
}

void CWebSound::SetAudioVolume(int volume)
{
    m_audioVolume = volume;
    acsnd_volume(m_audioVolume, m_musicVolume);
}

int CWebSound::GetAudioVolume()
{
    return m_audioVolume;
}

void CWebSound::SetMusicVolume(int volume)
{
    m_musicVolume = volume;
    acsnd_volume(m_audioVolume, m_musicVolume);
}

int CWebSound::GetMusicVolume()
{
    return m_musicVolume;
}

void CWebSound::SetListener(const Math::Vector& eye, const Math::Vector& lookat)
{
    acsnd_listener(eye.x, eye.y, eye.z, lookat.x, lookat.y, lookat.z);
}

void CWebSound::Send(int id, Channel& chn, float amplitude, float frequency)
{
    if (amplitude == chn.amplitude && frequency == chn.frequency)
        return;
    chn.amplitude = amplitude;
    chn.frequency = frequency;
    acsnd_set(id, amplitude, frequency);
}

// The envelope state machine of CALSound::FrameMove (amplitude and frequency ramps, then
// continue / stop / loop). The mixer turns the amplitude into a gain.
void CWebSound::FrameMove(float rTime)
{
    m_time += rTime;
    for (auto it = m_channels.begin(); it != m_channels.end(); )
    {
        Channel& chn = it->second;
        if (chn.opers.empty())
        {
            ++it;
            continue;
        }

        Oper& oper = chn.opers.front();
        oper.currentTime += rTime;
        float progress = oper.totalTime > 0.0f ? std::min(oper.currentTime / oper.totalTime, 1.0f) : 1.0f;

        float amplitude = chn.startAmplitude + progress * (oper.finalAmplitude - chn.startAmplitude);
        float frequency = (chn.startFrequency + progress * (oper.finalFrequency - chn.startFrequency)) * chn.changeFrequency;
        Send(it->first, chn, amplitude, frequency);

        bool stopped = false;
        if (oper.totalTime <= oper.currentTime)
        {
            if (oper.nextOper == SOPER_LOOP)
            {
                oper.currentTime = 0.0f;
                acsnd_restart(it->first);
            }
            else
            {
                chn.startAmplitude = oper.finalAmplitude;
                chn.startFrequency = oper.finalFrequency;
                stopped = oper.nextOper == SOPER_STOP;
                chn.opers.pop_front();
            }
        }

        if (stopped)
        {
            acsnd_stop(it->first);
            it = m_channels.erase(it);
        }
        else
        {
            ++it;
        }
    }
    acsnd_frame(rTime);
}

int CWebSound::Play(SoundType sound, float amplitude, float frequency, bool loop)
{
    return Play(sound, Math::Vector{}, true, amplitude, frequency, loop);
}

int CWebSound::Play(SoundType sound, const Math::Vector& pos, float amplitude, float frequency, bool loop)
{
    return Play(sound, pos, false, amplitude, frequency, loop);
}

int CWebSound::Play(SoundType sound, const Math::Vector& pos, bool relative, float amplitude, float frequency, bool loop)
{
    if (sound <= SOUND_NONE || sound >= SOUND_MAX)
        return -1;

    int id = m_nextId++;
    if (m_nextId >= 0x40000000) m_nextId = 1;

    Channel& chn = m_channels[id];
    chn.sound = sound;
    chn.startAmplitude = chn.amplitude = amplitude;
    chn.startFrequency = chn.frequency = frequency;
    chn.changeFrequency = 1.0f;
    chn.loop = loop;

    if (m_trace)
    {
        GetLogger()->Info("ACSND play t=%.3f id=%d snd=%d pos=%.1f;%.1f;%.1f rel=%d amp=%.3f freq=%.3f loop=%d\n",
                          m_time, id, static_cast<int>(sound), pos.x, pos.y, pos.z, relative ? 1 : 0, amplitude, frequency, loop ? 1 : 0);
    }
    acsnd_play(id, static_cast<int>(sound), pos.x, pos.y, pos.z, relative ? 1 : 0, amplitude, frequency, loop ? 1 : 0);
    return id;
}

bool CWebSound::FlushEnvelope(int channel)
{
    auto it = m_channels.find(channel);
    if (it != m_channels.end())
        it->second.opers.clear();
    return true;
}

bool CWebSound::AddEnvelope(int channel, float amplitude, float frequency, float time, SoundNext oper)
{
    auto it = m_channels.find(channel);
    if (it != m_channels.end())
    {
        it->second.opers.push_back(Oper{amplitude, frequency, time, 0.0f, oper});
        if (m_trace)
        {
            GetLogger()->Info("ACSND env t=%.3f id=%d amp=%.3f freq=%.3f time=%.3f oper=%d\n",
                              m_time, channel, amplitude, frequency, time, static_cast<int>(oper));
        }
    }
    return true;
}

bool CWebSound::Position(int channel, const Math::Vector& pos)
{
    if (m_channels.find(channel) != m_channels.end())
        acsnd_pos(channel, pos.x, pos.y, pos.z);
    return true;
}

bool CWebSound::Frequency(int channel, float frequency)
{
    auto it = m_channels.find(channel);
    if (it != m_channels.end())
    {
        Channel& chn = it->second;
        float base = chn.changeFrequency != 0.0f ? chn.frequency / chn.changeFrequency : chn.startFrequency;
        chn.changeFrequency = frequency;
        Send(channel, chn, chn.amplitude, base * frequency);
    }
    return true;
}

bool CWebSound::Stop(int channel)
{
    auto it = m_channels.find(channel);
    if (it != m_channels.end())
    {
        if (m_trace)
            GetLogger()->Info("ACSND stop t=%.3f id=%d\n", m_time, channel);
        acsnd_stop(channel);
        m_channels.erase(it);
    }
    return true;
}

bool CWebSound::StopAll()
{
    m_channels.clear();
    acsnd_stop_all();
    return true;
}

bool CWebSound::MuteAll(bool mute)
{
    acsnd_mute(mute ? 1 : 0);
    return true;
}

void CWebSound::VoiceEnded(int channel)
{
    m_channels.erase(channel);
}

void CWebSound::PlayMusic(const std::string& filename, bool repeat, float fadeTime)
{
    m_music = filename;
    m_musicPlaying = true;
    if (m_trace)
        GetLogger()->Info("ACSND music t=%.3f file=%s repeat=%d\n", m_time, filename.c_str(), repeat ? 1 : 0);
    acsnd_music(filename.c_str(), repeat ? 1 : 0, fadeTime);
}

void CWebSound::StopMusic(float fadeTime)
{
    m_musicPlaying = false;
    acsnd_stop_music(fadeTime);
}

bool CWebSound::IsPlayingMusic()
{
    return false;   // as the null backend: the menu's intro logic must not depend on the audio clock
}

void CWebSound::PlayPauseMusic(const std::string& filename, bool repeat)
{
}

void CWebSound::StopPauseMusic()
{
}
