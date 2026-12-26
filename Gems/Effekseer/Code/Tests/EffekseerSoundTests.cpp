/*
 * Copyright (c) Contributors to the Open 3D Engine Project.
 * For complete copyright and license terms please see the LICENSE at the root of this distribution.
 *
 * SPDX-License-Identifier: Apache-2.0 OR MIT
 *
 */

#include <AzTest/AzTest.h>

#include <Asset/EffekseerWavUtils.h>
#include <Runtime/EffekseerMiniAudioSound.h>

#include <AzCore/std/containers/vector.h>

#include <cstring>

namespace
{
    void WavAppendU16(AZStd::vector<AZ::u8>& bytes, AZ::u16 value)
    {
        bytes.push_back(static_cast<AZ::u8>(value & 0xff));
        bytes.push_back(static_cast<AZ::u8>((value >> 8) & 0xff));
    }

    void WavAppendU32(AZStd::vector<AZ::u8>& bytes, AZ::u32 value)
    {
        for (int shift = 0; shift < 32; shift += 8)
        {
            bytes.push_back(static_cast<AZ::u8>((value >> shift) & 0xff));
        }
    }

    void AppendId(AZStd::vector<AZ::u8>& bytes, const char* id)
    {
        bytes.insert(bytes.end(), id, id + 4);
    }

    AZStd::vector<AZ::u8> MakeWave()
    {
        constexpr AZ::u16 Channels = 2;
        constexpr AZ::u16 BitsPerSample = 16;
        constexpr AZ::u32 SampleRate = 48000;
        constexpr AZ::u32 Frames = 480;
        const AZ::u32 dataSize = Frames * Channels * (BitsPerSample / 8);

        AZStd::vector<AZ::u8> bytes;
        AppendId(bytes, "RIFF");
        WavAppendU32(bytes, 36 + dataSize);
        AppendId(bytes, "WAVE");
        AppendId(bytes, "fmt ");
        WavAppendU32(bytes, 16);
        WavAppendU16(bytes, 1);
        WavAppendU16(bytes, Channels);
        WavAppendU32(bytes, SampleRate);
        WavAppendU32(bytes, SampleRate * Channels * (BitsPerSample / 8));
        WavAppendU16(bytes, Channels * (BitsPerSample / 8));
        WavAppendU16(bytes, BitsPerSample);
        AppendId(bytes, "data");
        WavAppendU32(bytes, dataSize);
        for (AZ::u32 frame = 0; frame < Frames; ++frame)
        {
            WavAppendU16(bytes, static_cast<AZ::u16>(frame));
            WavAppendU16(bytes, static_cast<AZ::u16>(frame));
        }
        return bytes;
    }
}

TEST(EffekseerSound, ParsesAPcmWaveHeader)
{
    const AZStd::vector<AZ::u8> bytes = MakeWave();

    EffekseerGem::EfkWaveSummary summary;
    AZStd::string error;
    ASSERT_TRUE(EffekseerGem::ParseWavHeader(bytes.data(), bytes.size(), summary, error)) << error.c_str();

    EXPECT_EQ(summary.m_channelCount, 2u);
    EXPECT_EQ(summary.m_sampleRate, 48000u);
    EXPECT_EQ(summary.m_bitsPerSample, 16u);
    EXPECT_EQ(summary.m_frameCount, 480u);
    EXPECT_FALSE(summary.m_isFloat);
}

TEST(EffekseerSound, RejectsMalformedWaves)
{
    EffekseerGem::EfkWaveSummary summary;
    AZStd::string error;

    EXPECT_FALSE(EffekseerGem::ParseWavHeader(nullptr, 0, summary, error));
    EXPECT_FALSE(error.empty());

    const AZ::u8 garbage[] = { 'R', 'I', 'F', 'F', 0, 0, 0, 0, 'A', 'V', 'I', ' ' };
    error.clear();
    EXPECT_FALSE(EffekseerGem::ParseWavHeader(garbage, sizeof(garbage), summary, error));
    EXPECT_FALSE(error.empty());

    AZStd::vector<AZ::u8> truncated = MakeWave();
    truncated.resize(30);
    error.clear();
    EXPECT_FALSE(EffekseerGem::ParseWavHeader(truncated.data(), truncated.size(), summary, error));
    EXPECT_FALSE(error.empty());
}

TEST(EffekseerSound, DecodesSamplesWithMiniaudio)
{
    const AZStd::vector<AZ::u8> bytes = MakeWave();

    EffekseerGem::DecodedWave wave;
    AZStd::string error;
    ASSERT_TRUE(EffekseerGem::DecodeWav(bytes.data(), bytes.size(), wave, error)) << error.c_str();

    EXPECT_EQ(wave.m_channels, 2u);
    EXPECT_EQ(wave.m_sampleRate, 48000u);
    EXPECT_EQ(wave.m_frameCount, 480u);
    EXPECT_EQ(wave.m_samples.size(), 480u * 2u);

    EffekseerGem::DecodedWave invalid;
    error.clear();
    EXPECT_FALSE(EffekseerGem::DecodeWav(bytes.data(), 12, invalid, error));
    EXPECT_FALSE(error.empty());
}
