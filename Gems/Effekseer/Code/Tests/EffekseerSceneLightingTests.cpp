/*
 * Copyright (c) Contributors to the Open 3D Engine Project.
 * For complete copyright and license terms please see the LICENSE at the root of this distribution.
 *
 * SPDX-License-Identifier: Apache-2.0 OR MIT
 *
 */

#include <AzTest/AzTest.h>

#include <AzCore/Math/Transform.h>

#include <Runtime/EffekseerSceneLighting.h>

namespace
{
    constexpr float kEps = 1e-5f;
}

TEST(EffekseerSceneLighting, AnchorMapsDefaultSunToEffekseerWhite)
{
    const AZ::Color color = EffekseerGem::SunToEffekseerColor(
        AZ::Color::CreateOne(), EffekseerGem::kAnchorSunIntensity, EffekseerGem::kAnchorSunUnit);
    EXPECT_NEAR(color.GetR(), 1.0f, kEps);
    EXPECT_NEAR(color.GetG(), 1.0f, kEps);
    EXPECT_NEAR(color.GetB(), 1.0f, kEps);
    EXPECT_NEAR(EffekseerGem::SunToEffekseerFactor(
                    AZ::Color::CreateOne(), EffekseerGem::kAnchorSunIntensity, EffekseerGem::kAnchorSunUnit),
        1.0f, kEps);
}

TEST(EffekseerSceneLighting, IntensityScalesBrightnessAndClamps)
{
    const float anchor = EffekseerGem::SunToEffekseerFactor(
        AZ::Color::CreateOne(), EffekseerGem::kAnchorSunIntensity, EffekseerGem::kAnchorSunUnit);
    const float dim = EffekseerGem::SunToEffekseerFactor(
        AZ::Color::CreateOne(), EffekseerGem::kAnchorSunIntensity * 0.25f, EffekseerGem::kAnchorSunUnit);
    EXPECT_GT(dim, 0.0f);
    EXPECT_LT(dim, anchor);

    const float bright = EffekseerGem::SunToEffekseerFactor(
        AZ::Color::CreateOne(), EffekseerGem::kAnchorSunIntensity * 100.0f, EffekseerGem::kAnchorSunUnit);
    EXPECT_NEAR(bright, 1.0f, kEps);
    const AZ::Color color = EffekseerGem::SunToEffekseerColor(
        AZ::Color::CreateOne(), EffekseerGem::kAnchorSunIntensity * 100.0f, EffekseerGem::kAnchorSunUnit);
    EXPECT_LE(color.GetR(), 1.0f + kEps);
}

TEST(EffekseerSceneLighting, ChromaKeepsHueAtFullSaturation)
{
    const AZ::Color red = EffekseerGem::SunToEffekseerColor(
        AZ::Color(1.0f, 0.0f, 0.0f, 1.0f), EffekseerGem::kAnchorSunIntensity, EffekseerGem::kAnchorSunUnit);
    EXPECT_NEAR(red.GetR(), 1.0f, kEps);
    EXPECT_NEAR(red.GetG(), 0.0f, kEps);
    EXPECT_NEAR(red.GetB(), 0.0f, kEps);
}

TEST(EffekseerSceneLighting, LuxConversionIsMonotonicInIntensity)
{
    const float low = EffekseerGem::DirectionalLightLux(
        AZ::Color::CreateOne(), 1.0f, EffekseerGem::kAnchorSunUnit);
    const float high = EffekseerGem::DirectionalLightLux(
        AZ::Color::CreateOne(), 8.0f, EffekseerGem::kAnchorSunUnit);
    EXPECT_GT(high, low);
    EXPECT_GT(low, 0.0f);
}

TEST(EffekseerSceneLighting, DirectionIsNormalizedBasisY)
{
    const AZ::Transform identity = AZ::Transform::CreateIdentity();
    const AZ::Vector3 up = EffekseerGem::LightEntityDirection(identity);
    EXPECT_NEAR(up.GetX(), 0.0f, kEps);
    EXPECT_NEAR(up.GetY(), 1.0f, kEps);
    EXPECT_NEAR(up.GetZ(), 0.0f, kEps);

    AZ::Transform rotated = AZ::Transform::CreateIdentity();
    rotated.SetFromEulerDegrees(AZ::Vector3(-25.0f, 0.0f, 0.0f));
    const AZ::Vector3 direction = EffekseerGem::LightEntityDirection(rotated);
    EXPECT_NEAR(direction.GetLength(), 1.0f, kEps);
    const AZ::Vector3 basis = rotated.GetBasisY();
    const AZ::Vector3 expected = basis / basis.GetLength();
    EXPECT_NEAR(direction.GetX(), expected.GetX(), kEps);
    EXPECT_NEAR(direction.GetY(), expected.GetY(), kEps);
    EXPECT_NEAR(direction.GetZ(), expected.GetZ(), kEps);
}

TEST(EffekseerSceneLighting, SelectBrightestPicksMaxLuxAndTiesKeepFirst)
{
    const EffekseerGem::EffekseerLightState none = EffekseerGem::SelectBrightestLight({});
    EXPECT_FALSE(none.m_hasLight);
    EXPECT_NEAR(none.m_color.GetR(), 1.0f, kEps);

    EffekseerGem::LightCandidate dim;
    dim.m_lux = 10.0f;
    dim.m_direction = AZ::Vector3::CreateAxisY();
    dim.m_color = AZ::Color(1.0f, 0.0f, 0.0f, 1.0f);

    EffekseerGem::LightCandidate bright;
    bright.m_lux = 500.0f;
    bright.m_direction = AZ::Vector3::CreateAxisZ();
    bright.m_color = AZ::Color(0.0f, 1.0f, 1.0f, 1.0f);

    const EffekseerGem::EffekseerLightState best = EffekseerGem::SelectBrightestLight({ dim, bright });
    EXPECT_TRUE(best.m_hasLight);
    EXPECT_NEAR(best.m_color.GetG(), 1.0f, kEps);
    EXPECT_NEAR(best.m_color.GetB(), 1.0f, kEps);
    EXPECT_NEAR(best.m_direction.GetZ(), 1.0f, kEps);

    EffekseerGem::LightCandidate tied;
    tied.m_lux = 10.0f;
    tied.m_direction = AZ::Vector3::CreateAxisZ();
    tied.m_color = AZ::Color(0.0f, 0.0f, 1.0f, 1.0f);
    const EffekseerGem::EffekseerLightState first = EffekseerGem::SelectBrightestLight({ dim, tied });
    EXPECT_NEAR(first.m_color.GetR(), 1.0f, kEps);
}
