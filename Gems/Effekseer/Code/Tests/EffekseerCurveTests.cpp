/*
 * Copyright (c) Contributors to the Open 3D Engine Project.
 * For complete copyright and license terms please see the LICENSE at the root of this distribution.
 *
 * SPDX-License-Identifier: Apache-2.0 OR MIT
 *
 */

#include <AzTest/AzTest.h>

#include <Asset/EffekseerCurveUtils.h>

#include <AzCore/std/containers/vector.h>

#include <cstring>

namespace
{
    void AppendInt32(AZStd::vector<AZ::u8>& bytes, AZ::s32 value)
    {
        AZ::u8 raw[sizeof(AZ::s32)];
        std::memcpy(raw, &value, sizeof(value));
        bytes.insert(bytes.end(), raw, raw + sizeof(value));
    }

    void AppendDouble(AZStd::vector<AZ::u8>& bytes, double value)
    {
        AZ::u8 raw[sizeof(double)];
        std::memcpy(raw, &value, sizeof(value));
        bytes.insert(bytes.end(), raw, raw + sizeof(value));
    }

    AZStd::vector<AZ::u8> MakeCurveBytes()
    {
        constexpr AZ::s32 ControlPointCount = 4;
        constexpr AZ::s32 Order = 2;
        constexpr AZ::s32 ConverterVersion = 1;
        constexpr AZ::s32 Step = 1;
        constexpr AZ::s32 Type = 0;
        constexpr AZ::s32 Dimension = 3;

        AZStd::vector<AZ::u8> bytes;
        AppendInt32(bytes, ConverterVersion);
        AppendInt32(bytes, ControlPointCount);
        for (AZ::s32 index = 0; index < ControlPointCount; ++index)
        {
            AppendDouble(bytes, static_cast<double>(index));
            AppendDouble(bytes, 0.0);
            AppendDouble(bytes, 0.0);
            AppendDouble(bytes, 1.0);
        }

        AppendInt32(bytes, ControlPointCount + Order);
        for (AZ::s32 index = 0; index < ControlPointCount; ++index)
        {
            AppendDouble(bytes, static_cast<double>(index));
        }
        for (AZ::s32 index = 0; index < Order; ++index)
        {
            AppendDouble(bytes, static_cast<double>(ControlPointCount - 1));
        }

        AppendInt32(bytes, Order);
        AppendInt32(bytes, Step);
        AppendInt32(bytes, Type);
        AppendInt32(bytes, Dimension);
        return bytes;
    }
}

TEST(EffekseerCurve, RejectsEmptyAndMalformedInput)
{
    EffekseerGem::EfkCurveSummary summary;
    AZStd::string error;

    EXPECT_FALSE(EffekseerGem::ParseEfkCurve(nullptr, 0, summary, error));
    EXPECT_FALSE(error.empty());

    const AZ::u8 truncated[] = { 0x01, 0x00 };
    error.clear();
    EXPECT_FALSE(EffekseerGem::ParseEfkCurve(truncated, sizeof(truncated), summary, error));
    EXPECT_FALSE(error.empty());

    const AZ::u8 garbage[] = { 0xde, 0xad, 0xbe, 0xef, 0x00, 0x11, 0x22, 0x33 };
    error.clear();
    EXPECT_FALSE(EffekseerGem::ParseEfkCurve(garbage, sizeof(garbage), summary, error));
    EXPECT_FALSE(error.empty());
}

TEST(EffekseerCurve, ParsesAValidCurveAndReportsItsShape)
{
    const AZStd::vector<AZ::u8> bytes = MakeCurveBytes();

    EffekseerGem::EfkCurveSummary summary;
    AZStd::string error;
    ASSERT_TRUE(EffekseerGem::ParseEfkCurve(bytes.data(), bytes.size(), summary, error)) << error.c_str();

    EXPECT_EQ(summary.m_controlPointCount, 4u);
    EXPECT_EQ(summary.m_order, 2u);
    EXPECT_EQ(summary.m_dimension, 3u);
    EXPECT_NEAR(summary.m_length, 3.0f, 1e-4f);
}
