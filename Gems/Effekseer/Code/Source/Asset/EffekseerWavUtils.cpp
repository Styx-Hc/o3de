/*
 * Copyright (c) Contributors to the Open 3D Engine Project.
 * For complete copyright and license terms please see the LICENSE at the root of this distribution.
 *
 * SPDX-License-Identifier: Apache-2.0 OR MIT
 *
 */

#include <Asset/EffekseerWavUtils.h>

#include <cstring>

namespace EffekseerGem
{
    namespace
    {
        constexpr AZ::u16 WaveFormatExtensible = 0xfffe;

        AZ::u16 ReadU16(const AZ::u8* data)
        {
            return static_cast<AZ::u16>(data[0] | (data[1] << 8));
        }

        AZ::u32 ReadU32(const AZ::u8* data)
        {
            return static_cast<AZ::u32>(data[0]) | (static_cast<AZ::u32>(data[1]) << 8) |
                (static_cast<AZ::u32>(data[2]) << 16) | (static_cast<AZ::u32>(data[3]) << 24);
        }

        bool HasId(const AZ::u8* data, const char* id)
        {
            return memcmp(data, id, 4) == 0;
        }
    }

    bool ParseWavHeader(const AZ::u8* data, size_t size, EfkWaveSummary& outSummary, AZStd::string& outError)
    {
        outSummary = {};
        outError.clear();

        if (data == nullptr || size < 12)
        {
            outError = "the file is too small to be a .wav";
            return false;
        }

        if (!HasId(data, "RIFF") || !HasId(data + 8, "WAVE"))
        {
            outError = "the file is not a RIFF/WAVE file";
            return false;
        }

        bool hasFormat = false;
        AZ::u16 audioFormat = 0;
        AZ::u32 dataSize = 0;
        size_t offset = 12;

        while (offset + 8 <= size)
        {
            const AZ::u8* chunk = data + offset;
            const AZ::u32 chunkSize = ReadU32(chunk + 4);
            const size_t body = offset + 8;
            if (body + chunkSize > size)
            {
                outError = "a .wav chunk runs past the end of the file";
                return false;
            }

            if (HasId(chunk, "fmt "))
            {
                if (chunkSize < 16)
                {
                    outError = "the .wav fmt chunk is truncated";
                    return false;
                }

                audioFormat = ReadU16(data + body);
                outSummary.m_channelCount = ReadU16(data + body + 2);
                outSummary.m_sampleRate = ReadU32(data + body + 4);
                outSummary.m_bitsPerSample = ReadU16(data + body + 14);
                hasFormat = true;

                if (audioFormat == WaveFormatExtensible && chunkSize >= 40)
                {
                    audioFormat = ReadU16(data + body + 24);
                }

                if (audioFormat != 1 && audioFormat != 3)
                {
                    outError = "the .wav uses a compressed format; export uncompressed PCM from the audio tool";
                    return false;
                }
                outSummary.m_isFloat = audioFormat == 3;
            }
            else if (HasId(chunk, "data"))
            {
                dataSize = chunkSize;
            }

            offset = body + chunkSize + (chunkSize & 1u);
        }

        if (!hasFormat)
        {
            outError = "the .wav has no fmt chunk";
            return false;
        }
        if (dataSize == 0)
        {
            outError = "the .wav has no data chunk";
            return false;
        }
        if (outSummary.m_channelCount == 0 || outSummary.m_sampleRate == 0 || outSummary.m_bitsPerSample == 0)
        {
            outError = "the .wav fmt chunk describes an invalid format";
            return false;
        }

        const AZ::u32 bytesPerFrame = outSummary.m_channelCount * (outSummary.m_bitsPerSample / 8);
        if (bytesPerFrame == 0)
        {
            outError = "the .wav has an invalid block size";
            return false;
        }
        outSummary.m_frameCount = dataSize / bytesPerFrame;
        if (outSummary.m_frameCount == 0)
        {
            outError = "the .wav contains no audio frames";
            return false;
        }

        return true;
    }
}
