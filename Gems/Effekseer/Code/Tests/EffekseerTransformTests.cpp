/*
 * Copyright (c) Contributors to the Open 3D Engine Project.
 * For complete copyright and license terms please see the LICENSE at the root of this distribution.
 *
 * SPDX-License-Identifier: Apache-2.0 OR MIT
 *
 */

#include <AzTest/AzTest.h>

#include <Runtime/EffekseerTransformUtils.h>

#include <AzCore/Math/Matrix4x4.h>
#include <AzCore/Math/MatrixUtils.h>
#include <AzCore/Math/Quaternion.h>
#include <AzCore/Math/Transform.h>

namespace
{
    constexpr float Tolerance = 1e-5f;

    AZ::Vector3 TransformRowVector(const Effekseer::Matrix43& matrix, const AZ::Vector3& point)
    {
        const float local[4] = { point.GetX(), point.GetY(), point.GetZ(), 1.0f };
        float result[3] = { 0.0f, 0.0f, 0.0f };
        for (int row = 0; row < 4; ++row)
        {
            for (int column = 0; column < 3; ++column)
            {
                result[column] += local[row] * matrix.Value[row][column];
            }
        }
        return AZ::Vector3(result[0], result[1], result[2]);
    }
}

TEST(EffekseerTransformUtils, TransformMatchesO3DEWorldTransform)
{
    const AZ::Transform transform = AZ::Transform::CreateFromQuaternionAndTranslation(
        AZ::Quaternion::CreateRotationZ(0.5f), AZ::Vector3(10.0f, -3.0f, 2.5f));
    AZ::Transform scaled = transform;
    scaled.MultiplyByUniformScale(2.5f);

    const Effekseer::Matrix43 converted = EffekseerGem::ToEffekseerMatrix(scaled);

    for (const AZ::Vector3& local : { AZ::Vector3(0.0f), AZ::Vector3(1.0f, 2.0f, 3.0f), AZ::Vector3(-0.5f, 4.0f, -8.0f) })
    {
        const AZ::Vector3 expected = scaled.TransformPoint(local);
        const AZ::Vector3 actual = TransformRowVector(converted, local);
        EXPECT_TRUE(expected.IsClose(actual, Tolerance))
            << "expected (" << expected.GetX() << ", " << expected.GetY() << ", " << expected.GetZ()
            << ") got (" << actual.GetX() << ", " << actual.GetY() << ", " << actual.GetZ() << ")";
    }
}

TEST(EffekseerTransformUtils, Matrix44IsTheTransposeOfTheO3DEMatrix)
{
    AZ::Matrix4x4 source = AZ::Matrix4x4::CreateIdentity();
    source.SetElement(0, 1, 2.0f);
    source.SetElement(1, 3, -4.0f);
    source.SetElement(3, 0, 7.0f);

    const Effekseer::Matrix44 converted = EffekseerGem::ToEffekseerMatrix(source);

    for (int row = 0; row < 4; ++row)
    {
        for (int column = 0; column < 4; ++column)
        {
            EXPECT_FLOAT_EQ(converted.Values[column][row], source.GetElement(row, column));
        }
    }
}

TEST(EffekseerTransformUtils, CoordinateSystemTransformMapsEffekseerYUpToO3DEZUp)
{
    const Effekseer::CoordinateSystemTransform transform = EffekseerGem::CreateO3DECoordinateSystemTransform();
    const Effekseer::CoordinateSystemConverter converter =
        Effekseer::CoordinateSystemConverter::FromMatrix(transform.ToExternal);

    ASSERT_TRUE(converter.IsValid());
    EXPECT_FALSE(converter.ReversesWinding());

    const Effekseer::Vector3D o3deUp = converter.ToExternalDirection(Effekseer::Vector3D(0.0f, 1.0f, 0.0f));
    EXPECT_NEAR(o3deUp.X, 0.0f, Tolerance);
    EXPECT_NEAR(o3deUp.Y, 0.0f, Tolerance);
    EXPECT_NEAR(o3deUp.Z, 1.0f, Tolerance);

    const Effekseer::Vector3D effekseerUp = converter.ToInternalDirection(Effekseer::Vector3D(0.0f, 0.0f, 1.0f));
    EXPECT_NEAR(effekseerUp.X, 0.0f, Tolerance);
    EXPECT_NEAR(effekseerUp.Y, 1.0f, Tolerance);
    EXPECT_NEAR(effekseerUp.Z, 0.0f, Tolerance);
}

TEST(EffekseerTransformUtils, ColorConvertsAndClamps)
{
    const Effekseer::Color full = EffekseerGem::ToEffekseerColor(AZ::Color(1.0f, 1.0f, 1.0f, 1.0f));
    EXPECT_EQ(full.R, 255);
    EXPECT_EQ(full.G, 255);
    EXPECT_EQ(full.B, 255);
    EXPECT_EQ(full.A, 255);

    const Effekseer::Color half = EffekseerGem::ToEffekseerColor(AZ::Color(0.5f, 0.25f, 0.0f, 0.5f));
    EXPECT_EQ(half.R, 128);
    EXPECT_EQ(half.G, 64);
    EXPECT_EQ(half.B, 0);
    EXPECT_EQ(half.A, 128);

    const Effekseer::Color clamped = EffekseerGem::ToEffekseerColor(AZ::Color(2.0f, -1.0f, 0.5f, 1.0f));
    EXPECT_EQ(clamped.R, 255);
    EXPECT_EQ(clamped.G, 0);
    EXPECT_EQ(clamped.B, 128);
}

TEST(EffekseerTransformUtils, DetectsReverseDepthProjection)
{
    AZ::Matrix4x4 reverseDepth;
    AZ::MakePerspectiveFovMatrixRH(reverseDepth, 1.0f, 16.0f / 9.0f, 0.1f, 1000.0f, true);
    EXPECT_TRUE(EffekseerGem::IsReverseDepthProjection(reverseDepth));

    AZ::Matrix4x4 forwardDepth;
    AZ::MakePerspectiveFovMatrixRH(forwardDepth, 1.0f, 16.0f / 9.0f, 0.1f, 1000.0f, false);
    EXPECT_FALSE(EffekseerGem::IsReverseDepthProjection(forwardDepth));

    AZ::Matrix4x4 orthographic;
    AZ::MakeOrthographicMatrixRH(orthographic, -1.0f, 1.0f, -1.0f, 1.0f, 0.1f, 100.0f, true);
    EXPECT_TRUE(EffekseerGem::IsReverseDepthProjection(orthographic));
}

TEST(EffekseerTransformUtils, ExtractsNearFarFromPerspectiveProjections)
{
    constexpr float nearDistance = 0.1f;
    constexpr float farDistance = 1000.0f;

    for (const bool reverseDepth : { true, false })
    {
        AZ::Matrix4x4 projection;
        AZ::MakePerspectiveFovMatrixRH(projection, 1.0f, 16.0f / 9.0f, nearDistance, farDistance, reverseDepth);

        float extractedNear = 0.0f;
        float extractedFar = 0.0f;
        ASSERT_TRUE(EffekseerGem::ExtractNearFar(projection, extractedNear, extractedFar));
        EXPECT_NEAR(extractedNear, nearDistance, 1e-4f);
        EXPECT_NEAR(extractedFar, farDistance, 0.5f);
    }
}

TEST(EffekseerTransformUtils, DoesNotExtractNearFarFromOrthographicProjections)
{
    AZ::Matrix4x4 orthographic;
    AZ::MakeOrthographicMatrixRH(orthographic, -1.0f, 1.0f, -1.0f, 1.0f, 0.1f, 100.0f, true);

    float nearDistance = 0.0f;
    float farDistance = 0.0f;
    EXPECT_FALSE(EffekseerGem::ExtractNearFar(orthographic, nearDistance, farDistance));
}
