/*
 * Copyright (c) Contributors to the Open 3D Engine Project.
 * For complete copyright and license terms please see the LICENSE at the root of this distribution.
 *
 * SPDX-License-Identifier: Apache-2.0 OR MIT
 *
 */

#include <AzTest/AzTest.h>

#include <EffekseerTestUtils.h>

#include <Asset/EffekseerModelUtils.h>
#include <Rendering/EffekseerAtomRenderer.h>
#include <Runtime/EffekseerAtomModelLoader.h>

#include <Effekseer.h>

#include <AzCore/Memory/SystemAllocator.h>

#include <cstring>

namespace
{
    static_assert(sizeof(Effekseer::Model::Vertex) == 68, "Effekseer::Model::Vertex layout changed");
    static_assert(sizeof(EffekseerGem::Rendering::AtomModelVertex) == 36, "AtomModelVertex layout changed");

    const char* const SampleModelPaths[] = {
        "Effekseer/Sample/00_Basic/Model/Arrow.efkmodel",
        "Effekseer/Sample/00_MaterialBasic/Models/Sphare.efkmodel",
        "Effekseer/Sample/00_MaterialBasic/Models/MergedSphere.efkmodel",
        "Effekseer/Sample/01_Pierre02/Model/LongSword_Blade.efkmodel",
        "Effekseer/Sample/01_Pierre02/Model/LongSword_Handle.efkmodel",
        "Effekseer/Sample/01_Pierre02/Model/ShortLance.efkmodel",
        "Effekseer/Sample/01_Suzuki01/001_magma_effect/mqo/ball2.efkmodel",
        "Effekseer/Sample/02_Tktk03/Parts/AuraTubeModel.efkmodel",
        "Effekseer/Sample/02_Tktk03/Parts/Impact.efkmodel",
        "Effekseer/Sample/02_Tktk03/Parts/Round.efkmodel",
        "Effekseer/Sample/02_Tktk03/Parts/Tube.efkmodel",
    };

    void AppendBytes(AZStd::vector<AZ::u8>& out, const void* data, size_t size)
    {
        const size_t offset = out.size();
        out.resize(offset + size);
        memcpy(out.data() + offset, data, size);
    }

    template <typename T>
    void AppendValue(AZStd::vector<AZ::u8>& out, T value)
    {
        AppendBytes(out, &value, sizeof(value));
    }

    AZStd::vector<AZ::u8> MakeVersion6Model()
    {
        AZStd::vector<AZ::u8> bytes;

        AppendValue<AZ::s32>(bytes, 6);
        AppendValue<float>(bytes, 1.0f);
        AppendValue<AZ::s32>(bytes, 1);
        AppendValue<AZ::s32>(bytes, 1);
        AppendValue<AZ::s32>(bytes, 3);

        for (int i = 0; i < 3; ++i)
        {
            Effekseer::Model::Vertex vertex;
            memset(&vertex, 0, sizeof(vertex));
            vertex.Position = Effekseer::Vector3D(static_cast<float>(i), 0.0f, 0.0f);
            vertex.Normal = Effekseer::Vector3D(0.0f, 0.0f, 1.0f);
            vertex.Binormal = Effekseer::Vector3D(0.0f, 1.0f, 0.0f);
            vertex.Tangent = Effekseer::Vector3D(1.0f, 0.0f, 0.0f);
            vertex.UV1 = Effekseer::Vector2D(0.0f, 0.0f);
            vertex.UV2 = Effekseer::Vector2D(0.0f, 0.0f);
            vertex.VColor = Effekseer::Color(
                static_cast<uint8_t>(255), static_cast<uint8_t>(128),
                static_cast<uint8_t>(64), static_cast<uint8_t>(255));
            AppendBytes(bytes, &vertex, sizeof(vertex));
        }

        AppendValue<AZ::s32>(bytes, 1);
        AppendValue<AZ::s32>(bytes, 0);
        AppendValue<AZ::s32>(bytes, 1);
        AppendValue<AZ::s32>(bytes, 2);

        return bytes;
    }
}

TEST(EffekseerModel, RejectsEmptyAndMalformedBuffers)
{
    EffekseerGem::EfkModelSummary summary;
    AZStd::string error;

    EXPECT_FALSE(EffekseerGem::ParseEfkModel(nullptr, 0, summary, error));
    EXPECT_FALSE(error.empty());

    const AZ::u8 garbage[] = { 0x01, 0x00, 0x00, 0x00 };
    EXPECT_FALSE(EffekseerGem::ParseEfkModel(garbage, sizeof(garbage), summary, error));
    EXPECT_FALSE(error.empty());

    AZ::s32 unsupportedVersion = 99;
    EXPECT_FALSE(EffekseerGem::ParseEfkModel(&unsupportedVersion, sizeof(unsupportedVersion), summary, error));
    EXPECT_NE(error.find("99"), AZStd::string::npos) << error.c_str();

    AZStd::vector<AZ::u8> truncated = MakeVersion6Model();
    truncated.resize(truncated.size() / 2);
    EXPECT_FALSE(EffekseerGem::ParseEfkModel(truncated.data(), truncated.size(), summary, error));
    EXPECT_FALSE(error.empty());
}

TEST(EffekseerModel, ParsesTheShippedSamplesWithValidGeometry)
{
    size_t parsedCount = 0;

    for (const char* path : SampleModelPaths)
    {
        const AZStd::string fullPath = EffekseerGemTest::FindGemAsset(path);
        if (fullPath.empty())
        {
            continue;
        }

        AZStd::vector<AZ::u8> bytes;
        ASSERT_TRUE(EffekseerGemTest::ReadFileBytes(fullPath, bytes)) << path;

        EffekseerGem::EfkModelSummary summary;
        AZStd::string error;
        EXPECT_TRUE(EffekseerGem::ParseEfkModel(bytes.data(), bytes.size(), summary, error))
            << path << ": " << error.c_str();

        EXPECT_GE(summary.m_formatVersion, 0) << path;
        EXPECT_LE(summary.m_formatVersion, 6) << path;
        EXPECT_GE(summary.m_frameCount, 1) << path;
        EXPECT_GT(summary.m_vertexCount, 0) << path;
        EXPECT_GT(summary.m_faceCount, 0) << path;
        ++parsedCount;
    }

    if (parsedCount == 0)
    {
        GTEST_SKIP() << "The gem's sample assets are not reachable from this test runner.";
    }
}

TEST(EffekseerModel, ParsesVersion6VertexRecords)
{
    const AZStd::vector<AZ::u8> bytes = MakeVersion6Model();

    EffekseerGem::EfkModelSummary summary;
    AZStd::string error;
    ASSERT_TRUE(EffekseerGem::ParseEfkModel(bytes.data(), bytes.size(), summary, error)) << error.c_str();

    EXPECT_EQ(summary.m_formatVersion, 6);
    EXPECT_EQ(summary.m_frameCount, 1);
    EXPECT_EQ(summary.m_vertexCount, 3);
    EXPECT_EQ(summary.m_faceCount, 1);
}

TEST(EffekseerModel, LoaderUploadsGeometryForRenderingAndSpawning)
{
    EffekseerGem::AtomModelLoader loader(
        Effekseer::Backend::GraphicsDeviceRef(aznew EffekseerGem::Rendering::AtomGraphicsDevice()));

    const AZStd::vector<AZ::u8> bytes = MakeVersion6Model();
    Effekseer::ModelRef model = loader.Load(bytes.data(), static_cast<int32_t>(bytes.size()));
    ASSERT_NE(model, nullptr);
    ASSERT_TRUE(model->GetIsValid());

    EXPECT_EQ(model->GetFrameCount(), 1);
    EXPECT_EQ(model->GetVertexCount(0), 3);
    EXPECT_EQ(model->GetFaceCount(0), 1);
    EXPECT_NE(model->GetVertexes(0), nullptr);
    EXPECT_NE(model->GetFaces(0), nullptr);

    EXPECT_NE(model->GetVertexBuffer(0).Get(), nullptr);
    EXPECT_NE(model->GetIndexBuffer(0).Get(), nullptr);

    EXPECT_TRUE(model->GetIsWireIndexBufferGenerated());
    EXPECT_NE(model->GetWireIndexBuffer(0).Get(), nullptr);

    const Effekseer::Model::Face* faces = model->GetFaces(0);
    ASSERT_NE(faces, nullptr);
    for (int i = 0; i < 3; ++i)
    {
        EXPECT_GE(faces[0].Indexes[i], 0);
        EXPECT_LT(faces[0].Indexes[i], model->GetVertexCount(0));
    }
}

TEST(EffekseerModel, RendererCreatesAModelRenderer)
{
    EffekseerRenderer::RendererRef renderer = EffekseerGem::Rendering::AtomRenderer::Create(64);
    if (renderer == nullptr)
    {
        GTEST_SKIP() << "The renderer could not be created in this environment (no RHI device).";
    }

    auto* atomRenderer = static_cast<EffekseerGem::Rendering::AtomRenderer*>(renderer.Get());
    Effekseer::ModelRendererRef modelRenderer = atomRenderer->CreateModelRenderer();
    EXPECT_NE(modelRenderer, nullptr);

    EXPECT_FALSE(atomRenderer->HasModelRenderTarget());
}

TEST(EffekseerModel, RenderModeSwitchesWithoutADrawContext)
{
    EffekseerRenderer::RendererRef renderer = EffekseerGem::Rendering::AtomRenderer::Create(64);
    if (renderer == nullptr)
    {
        GTEST_SKIP() << "The renderer could not be created in this environment (no RHI device).";
    }

    EXPECT_EQ(renderer->GetRenderMode(), Effekseer::RenderMode::Normal);
    renderer->SetRenderMode(Effekseer::RenderMode::Wireframe);
    EXPECT_EQ(renderer->GetRenderMode(), Effekseer::RenderMode::Wireframe);
    renderer->SetRenderMode(Effekseer::RenderMode::Wireframe);
    EXPECT_EQ(renderer->GetRenderMode(), Effekseer::RenderMode::Wireframe);
    renderer->SetRenderMode(Effekseer::RenderMode::Normal);
    EXPECT_EQ(renderer->GetRenderMode(), Effekseer::RenderMode::Normal);
}

TEST(EffekseerModel, ComposesTheParticleTransformInRowVectorOrder)
{
    Effekseer::Matrix44 model;
    model.Indentity();
    model.RotationX(0.0f);
    model.RotationY(0.7f);
    model.Values[3][0] = 1.5f;
    model.Values[3][1] = -0.25f;
    model.Values[3][2] = 3.0f;

    Effekseer::Matrix44 cameraProjection;
    cameraProjection.Indentity();
    cameraProjection.PerspectiveFovRH(1.0f, 1.7777778f, 0.1f, 100.0f);

    const auto transformRowVector = [](const Effekseer::Matrix44& matrix, const float in[4], float out[4])
    {
        for (int column = 0; column < 4; ++column)
        {
            out[column] = in[0] * matrix.Values[0][column] + in[1] * matrix.Values[1][column] +
                in[2] * matrix.Values[2][column] + in[3] * matrix.Values[3][column];
        }
    };

    const float local[4] = { 0.3f, -0.2f, 1.4f, 1.0f };
    float inModel[4];
    float inClip[4];
    transformRowVector(model, local, inModel);
    transformRowVector(cameraProjection, inModel, inClip);

    const AZ::Matrix4x4 composed =
        EffekseerGem::Rendering::ComposeModelWorldToClip(cameraProjection, model);
    const AZ::Vector4 actual = composed * AZ::Vector4(local[0], local[1], local[2], local[3]);

    EXPECT_NEAR(actual.GetX(), inClip[0], 1e-3f);
    EXPECT_NEAR(actual.GetY(), inClip[1], 1e-3f);
    EXPECT_NEAR(actual.GetZ(), inClip[2], 1e-3f);
    EXPECT_NEAR(actual.GetW(), inClip[3], 1e-3f);
}
