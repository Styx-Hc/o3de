/*
 * Copyright (c) Contributors to the Open 3D Engine Project.
 * For complete copyright and license terms please see the LICENSE at the root of this distribution.
 *
 * SPDX-License-Identifier: Apache-2.0 OR MIT
 *
 */

#pragma once

#include <Effekseer.h>

#include <AzCore/std/containers/vector.h>

struct ma_engine;

namespace EffekseerGem
{
    class MiniAudioSoundPlayer final : public Effekseer::SoundPlayer
    {
    public:
        MiniAudioSoundPlayer();
        ~MiniAudioSoundPlayer() override;

        bool IsAvailable() const;

        Effekseer::SoundHandle Play(Effekseer::SoundTag tag, const InstanceParameter& parameter) override;
        void Stop(Effekseer::SoundHandle handle, Effekseer::SoundTag tag) override;
        void Pause(Effekseer::SoundHandle handle, Effekseer::SoundTag tag, bool pause) override;
        bool CheckPlaying(Effekseer::SoundHandle handle, Effekseer::SoundTag tag) override;
        void StopTag(Effekseer::SoundTag tag) override;
        void PauseTag(Effekseer::SoundTag tag, bool pause) override;
        bool CheckPlayingTag(Effekseer::SoundTag tag) override;
        void StopAll() override;

    private:
        struct Voice;

        static ma_engine* GetEngine();

        Voice* Find(Effekseer::SoundHandle handle, Effekseer::SoundTag tag);
        void Destroy(Voice* voice);
        void PurgeFinished();

        AZStd::vector<Voice*> m_voices;
    };
}
