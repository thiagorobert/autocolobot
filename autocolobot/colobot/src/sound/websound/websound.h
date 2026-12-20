/*
 * Autocolobot web build: the sound backend for the browser (Web Audio).
 *
 * The engine side is small on purpose. It keeps what the game logic can observe (channel handles,
 * the envelope state machine of the OpenAL backend) and hands every audible decision to the page's
 * mixer (autocolobot/web/acsound.js, `Module.acSound`): decoding, 3D attenuation, category volumes,
 * the voice cap, ducking. Without a mixer on the page (Node, or a page that has none) the calls are
 * no-ops, and the backend behaves like the null CSoundInterface.
 *
 * Determinism: nothing here draws random numbers, and every call returns what the null backend
 * returns (Play: a valid handle; the others: true), whatever the audio clock or the mixer does.
 * So a game with sound is the same game as a headless one (COLOBOT_DETTRACE; web/README.md).
 */
#pragma once

#include "sound/sound.h"

#include "math/vector.h"

#include <deque>
#include <map>
#include <string>

class CWebSound : public CSoundInterface
{
public:
    CWebSound();
    ~CWebSound() override;

    bool Create() override;
    bool Cache(SoundType sound, const std::string& file) override;
    void CacheMusic(const std::string& file) override;
    bool IsCached(SoundType sound) override;
    bool IsCachedMusic(const std::string& file) override;
    bool GetEnable() override;

    void SetAudioVolume(int volume) override;
    int GetAudioVolume() override;
    void SetMusicVolume(int volume) override;
    int GetMusicVolume() override;

    void SetListener(const Math::Vector& eye, const Math::Vector& lookat) override;
    void FrameMove(float rTime) override;

    int Play(SoundType sound, float amplitude = 1.0f, float frequency = 1.0f, bool loop = false) override;
    int Play(SoundType sound, const Math::Vector& pos, float amplitude = 1.0f, float frequency = 1.0f, bool loop = false) override;
    bool FlushEnvelope(int channel) override;
    bool AddEnvelope(int channel, float amplitude, float frequency, float time, SoundNext oper) override;
    bool Position(int channel, const Math::Vector& pos) override;
    bool Frequency(int channel, float frequency) override;
    bool Stop(int channel) override;
    bool StopAll() override;
    bool MuteAll(bool mute) override;

    void PlayMusic(const std::string& filename, bool repeat, float fadeTime = 2.0f) override;
    void StopMusic(float fadeTime = 2.0f) override;
    bool IsPlayingMusic() override;
    void PlayPauseMusic(const std::string& filename, bool repeat) override;
    void StopPauseMusic() override;

    //! The mixer reports a voice that ended by itself (a one-shot that played out, or was stolen)
    void VoiceEnded(int channel);

private:
    struct Oper
    {
        float finalAmplitude, finalFrequency, totalTime, currentTime;
        SoundNext nextOper;
    };
    struct Channel
    {
        SoundType sound = SOUND_NONE;
        float startAmplitude = 1.0f, startFrequency = 1.0f, changeFrequency = 1.0f;
        float amplitude = 1.0f, frequency = 1.0f;   // last values sent to the mixer
        bool loop = false;
        std::deque<Oper> opers;
    };

    int Play(SoundType sound, const Math::Vector& pos, bool relative, float amplitude, float frequency, bool loop);
    void Send(int id, Channel& chn, float amplitude, float frequency);

    std::map<int, Channel> m_channels;   // live voices by handle
    int m_nextId = 1;
    int m_audioVolume = 100, m_musicVolume = 100;
    bool m_trace = false;
    double m_time = 0.0;                 // sum of FrameMove times (game time), for the trace
    std::string m_music;
    bool m_musicPlaying = false;
};
