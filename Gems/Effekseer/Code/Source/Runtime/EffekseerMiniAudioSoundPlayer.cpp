/*
 * Copyright (c) Contributors to the Open 3D Engine Project.
 * For complete copyright and license terms please see the LICENSE at the root of this distribution.
 *
 * SPDX-License-Identifier: Apache-2.0 OR MIT
 *
 */

#include <Runtime/EffekseerMiniAudioSoundPlayer.h>

#include <Runtime/EffekseerAtomSoundLoader.h>

#include <EffekseerInternal.h>

#include <MiniAudio/MiniAudioBus.h>

#include <miniaudio.h>

namespace EffekseerGem
{
    struct MiniAudioSoundPlayer::Voice
    {
        ma_audio_buffer m_buffer{};
        ma_sound m_sound{};
        Effekseer::SoundTag m_tag = nullptr;
        ma_engine* m_engine = nullptr;
        bool m_bufferInitialized = false;
        bool m_soundInitialized = false;
    };

    MiniAudioSoundPlayer::MiniAudioSoundPlayer() = default;

    MiniAudioSoundPlayer::~MiniAudioSoundPlayer()
    {
        StopAll();
    }

    ma_engine* MiniAudioSoundPlayer::GetEngine()
    {
        MiniAudio::MiniAudioRequests* soundEngine = MiniAudio::MiniAudioInterface::Get();
        ma_engine* engine = (soundEngine != nullptr) ? soundEngine->GetSoundEngine() : nullptr;
        if (engine == nullptr)
        {
            AZ_WarningOnce(LogWindow, false,
                "Effekseer audio is unavailable: the MiniAudio gem has no active sound engine. Sound "
                "nodes will be silent while it is unavailable.");
        }
        return engine;
    }

    bool MiniAudioSoundPlayer::IsAvailable() const
    {
        return GetEngine() != nullptr;
    }

    Effekseer::SoundHandle MiniAudioSoundPlayer::Play(Effekseer::SoundTag tag, const InstanceParameter& parameter)
    {
        ma_engine* engine = GetEngine();
        if (engine == nullptr || parameter.Data == nullptr)
        {
            return nullptr;
        }

        PurgeFinished();

        const auto* soundData = static_cast<const AtomSoundData*>(parameter.Data.Get());
        if (soundData == nullptr || soundData->m_wave.m_samples.empty() || soundData->m_wave.m_frameCount == 0)
        {
            return nullptr;
        }

        auto* voice = new Voice();
        voice->m_tag = tag;
        voice->m_engine = engine;

        ma_audio_buffer_config bufferConfig = ma_audio_buffer_config_init(
            ma_format_f32,
            soundData->m_wave.m_channels,
            soundData->m_wave.m_frameCount,
            soundData->m_wave.m_samples.data(),
            nullptr);
        if (ma_audio_buffer_init(&bufferConfig, &voice->m_buffer) != MA_SUCCESS)
        {
            delete voice;
            return nullptr;
        }
        voice->m_bufferInitialized = true;

        if (ma_sound_init_from_data_source(engine, &voice->m_buffer, 0, nullptr, &voice->m_sound) != MA_SUCCESS)
        {
            ma_audio_buffer_uninit(&voice->m_buffer);
            delete voice;
            return nullptr;
        }
        voice->m_soundInitialized = true;

        ma_sound_set_volume(&voice->m_sound, parameter.Volume);
        ma_sound_set_pan(&voice->m_sound, parameter.Pan);
        ma_sound_set_pitch(&voice->m_sound, parameter.Pitch);

        if (parameter.Mode3D)
        {
            ma_sound_set_spatialization_enabled(&voice->m_sound, MA_TRUE);
            ma_sound_set_position(
                &voice->m_sound, parameter.Position.X, parameter.Position.Y, parameter.Position.Z);
            ma_sound_set_max_distance(&voice->m_sound, parameter.Distance > 0.0f ? parameter.Distance : 1000.0f);
        }
        else
        {
            ma_sound_set_spatialization_enabled(&voice->m_sound, MA_FALSE);
        }

        if (ma_sound_start(&voice->m_sound) != MA_SUCCESS)
        {
            Destroy(voice);
            return nullptr;
        }

        m_voices.push_back(voice);
        return static_cast<Effekseer::SoundHandle>(voice);
    }

    MiniAudioSoundPlayer::Voice* MiniAudioSoundPlayer::Find(Effekseer::SoundHandle handle, Effekseer::SoundTag tag)
    {
        auto* voice = static_cast<Voice*>(handle);
        if (voice == nullptr || voice->m_tag != tag)
        {
            return nullptr;
        }
        for (Voice* candidate : m_voices)
        {
            if (candidate == voice)
            {
                return voice;
            }
        }
        return nullptr;
    }

    void MiniAudioSoundPlayer::Destroy(Voice* voice)
    {
        if (voice == nullptr)
        {
            return;
        }

        if (voice->m_soundInitialized && voice->m_engine == GetEngine())
        {
            ma_sound_stop(&voice->m_sound);
            ma_sound_uninit(&voice->m_sound);
        }
        if (voice->m_bufferInitialized)
        {
            ma_audio_buffer_uninit(&voice->m_buffer);
        }
        delete voice;
    }

    void MiniAudioSoundPlayer::PurgeFinished()
    {
        const ma_engine* engine = GetEngine();
        for (auto it = m_voices.begin(); it != m_voices.end();)
        {
            Voice* voice = *it;
            if (voice != nullptr && voice->m_engine == engine && ma_sound_at_end(&voice->m_sound) == MA_TRUE)
            {
                Destroy(voice);
                it = m_voices.erase(it);
            }
            else
            {
                ++it;
            }
        }
    }

    void MiniAudioSoundPlayer::Stop(Effekseer::SoundHandle handle, Effekseer::SoundTag tag)
    {
        Voice* voice = Find(handle, tag);
        if (voice == nullptr)
        {
            return;
        }

        for (auto it = m_voices.begin(); it != m_voices.end(); ++it)
        {
            if (*it == voice)
            {
                m_voices.erase(it);
                break;
            }
        }
        Destroy(voice);
    }

    void MiniAudioSoundPlayer::Pause(Effekseer::SoundHandle handle, Effekseer::SoundTag tag, bool pause)
    {
        Voice* voice = Find(handle, tag);
        if (voice == nullptr || voice->m_engine != GetEngine())
        {
            return;
        }

        if (pause)
        {
            ma_sound_stop(&voice->m_sound);
        }
        else
        {
            ma_sound_start(&voice->m_sound);
        }
    }

    bool MiniAudioSoundPlayer::CheckPlaying(Effekseer::SoundHandle handle, Effekseer::SoundTag tag)
    {
        Voice* voice = Find(handle, tag);
        return voice != nullptr && voice->m_engine == GetEngine()
            && ma_sound_is_playing(&voice->m_sound) == MA_TRUE;
    }

    void MiniAudioSoundPlayer::StopTag(Effekseer::SoundTag tag)
    {
        for (auto it = m_voices.begin(); it != m_voices.end();)
        {
            if ((*it)->m_tag == tag)
            {
                Destroy(*it);
                it = m_voices.erase(it);
            }
            else
            {
                ++it;
            }
        }
    }

    void MiniAudioSoundPlayer::PauseTag(Effekseer::SoundTag tag, bool pause)
    {
        const ma_engine* engine = GetEngine();
        for (Voice* voice : m_voices)
        {
            if (voice->m_tag == tag && voice->m_engine == engine)
            {
                if (pause)
                {
                    ma_sound_stop(&voice->m_sound);
                }
                else
                {
                    ma_sound_start(&voice->m_sound);
                }
            }
        }
    }

    bool MiniAudioSoundPlayer::CheckPlayingTag(Effekseer::SoundTag tag)
    {
        const ma_engine* engine = GetEngine();
        for (Voice* voice : m_voices)
        {
            if (voice->m_tag == tag && voice->m_engine == engine && ma_sound_is_playing(&voice->m_sound) == MA_TRUE)
            {
                return true;
            }
        }
        return false;
    }

    void MiniAudioSoundPlayer::StopAll()
    {
        for (Voice* voice : m_voices)
        {
            Destroy(voice);
        }
        m_voices.clear();
    }
}
