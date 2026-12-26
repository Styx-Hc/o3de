/*
 * Copyright (c) Contributors to the Open 3D Engine Project.
 * For complete copyright and license terms please see the LICENSE at the root of this distribution.
 *
 * SPDX-License-Identifier: Apache-2.0 OR MIT
 *
 */

#pragma once

#include <AzCore/std/containers/vector.h>
#include <AzCore/std/string/string.h>

#include <cstring>

namespace EffekseerGem
{
    inline constexpr const char* LogWindow = "Effekseer";

    inline constexpr size_t EffectDataPaddingBytes = 256;

    inline AZStd::vector<AZ::u8> MakePaddedEffectData(const void* data, size_t size)
    {
        AZStd::vector<AZ::u8> padded;
        padded.resize(size + EffectDataPaddingBytes);
        memcpy(padded.data(), data, size);
        memset(padded.data() + size, 0, EffectDataPaddingBytes);
        return padded;
    }

    inline AZStd::string FromUtf16(const char16_t* text)
    {
        AZStd::string result;
        if (text == nullptr)
        {
            return result;
        }

        for (const char16_t* it = text; *it != u'\0'; ++it)
        {
            uint32_t codePoint = *it;
            if (codePoint >= 0xD800 && codePoint <= 0xDBFF && it[1] >= 0xDC00 && it[1] <= 0xDFFF)
            {
                codePoint = 0x10000 + ((codePoint - 0xD800) << 10) + (it[1] - 0xDC00);
                ++it;
            }

            if (codePoint < 0x80)
            {
                result.push_back(static_cast<char>(codePoint));
            }
            else if (codePoint < 0x800)
            {
                result.push_back(static_cast<char>(0xC0 | (codePoint >> 6)));
                result.push_back(static_cast<char>(0x80 | (codePoint & 0x3F)));
            }
            else if (codePoint < 0x10000)
            {
                result.push_back(static_cast<char>(0xE0 | (codePoint >> 12)));
                result.push_back(static_cast<char>(0x80 | ((codePoint >> 6) & 0x3F)));
                result.push_back(static_cast<char>(0x80 | (codePoint & 0x3F)));
            }
            else
            {
                result.push_back(static_cast<char>(0xF0 | (codePoint >> 18)));
                result.push_back(static_cast<char>(0x80 | ((codePoint >> 12) & 0x3F)));
                result.push_back(static_cast<char>(0x80 | ((codePoint >> 6) & 0x3F)));
                result.push_back(static_cast<char>(0x80 | (codePoint & 0x3F)));
            }
        }

        return result;
    }
}
