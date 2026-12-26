/*
 * Copyright (c) Contributors to the Open 3D Engine Project.
 * For complete copyright and license terms please see the LICENSE at the root of this distribution.
 *
 * SPDX-License-Identifier: Apache-2.0 OR MIT
 *
 */

#include <Runtime/EffekseerMiniAudioSound.h>

#include <miniaudio.h>

namespace EffekseerGem
{
    bool DecodeWav(const AZ::u8* data, size_t size, DecodedWave& outWave, AZStd::string& outError)
    {
        outWave = {};
        outError.clear();

        if (data == nullptr || size == 0)
        {
            outError = "the sound data is empty";
            return false;
        }

        ma_decoder_config config = ma_decoder_config_init(ma_format_f32, 0, 0);
        ma_decoder decoder;
        if (ma_decoder_init_memory(data, size, &config, &decoder) != MA_SUCCESS)
        {
            outError = "miniaudio could not open the wave data";
            return false;
        }

        ma_uint32 channels = 0;
        ma_uint32 sampleRate = 0;
        if (ma_decoder_get_data_format(&decoder, nullptr, &channels, &sampleRate, nullptr, 0) != MA_SUCCESS ||
            channels == 0 || sampleRate == 0)
        {
            ma_decoder_uninit(&decoder);
            outError = "the wave data has an invalid format";
            return false;
        }

        constexpr ma_uint32 MaxChannels = 8;
        if (channels > MaxChannels)
        {
            ma_decoder_uninit(&decoder);
            outError = "the wave claims an implausible channel count";
            return false;
        }

        ma_uint64 frameCount = 0;
        if (ma_decoder_get_length_in_pcm_frames(&decoder, &frameCount) != MA_SUCCESS)
        {
            ma_decoder_uninit(&decoder);
            outError = "could not measure the wave";
            return false;
        }
        if (frameCount == 0 || frameCount > static_cast<ma_uint64>(0x7fffffff))
        {
            ma_decoder_uninit(&decoder);
            outError = "the wave contains no audio frames (or is implausibly long)";
            return false;
        }

        outWave.m_samples.resize(static_cast<size_t>(frameCount) * channels);
        ma_uint64 framesRead = 0;
        const ma_result readResult = ma_decoder_read_pcm_frames(
            &decoder, outWave.m_samples.data(), frameCount, &framesRead);
        ma_decoder_uninit(&decoder);

        if (readResult != MA_SUCCESS || framesRead == 0)
        {
            outWave = {};
            outError = "miniaudio could not decode the wave samples";
            return false;
        }

        outWave.m_samples.resize(static_cast<size_t>(framesRead) * channels);
        outWave.m_channels = channels;
        outWave.m_sampleRate = sampleRate;
        outWave.m_frameCount = static_cast<AZ::u32>(framesRead);
        return true;
    }
}
