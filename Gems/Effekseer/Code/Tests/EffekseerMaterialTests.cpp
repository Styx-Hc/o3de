/*
 * Copyright (c) Contributors to the Open 3D Engine Project.
 * For complete copyright and license terms please see the LICENSE at the root of this distribution.
 *
 * SPDX-License-Identifier: Apache-2.0 OR MIT
 *
 */

#include <AzTest/AzTest.h>

#include <Effekseer/EffekseerMaterialAsset.h>
#include <Material/EffekseerMaterialDocument.h>
#include <EffekseerTestUtils.h>

#include <AzCore/IO/ByteContainerStream.h>
#include <AzCore/Component/ComponentApplicationBus.h>
#include <AzCore/Serialization/SerializeContext.h>
#include <AzCore/Serialization/Utils.h>
#include <AzCore/std/containers/vector.h>
#include <AzCore/std/string/string.h>

#include <algorithm>
#include <filesystem>
#include <fstream>
#include <set>
#include <string>
#include <vector>

namespace
{
    namespace Material = EffekseerGem::Material;
    namespace fs = std::filesystem;

    AZStd::string GemAssetPath(const char* relative)
    {
        return EffekseerGemTest::FindGemAsset(relative);
    }

    bool LoadGemMaterial(const char* relative, Material::Document& document, std::string& error)
    {
        const AZStd::string path = GemAssetPath(relative);
        if (path.empty())
        {
            error = "sample asset not found";
            return false;
        }
        return document.LoadFile(path.c_str(), error);
    }

    std::string ReadTextFile(const fs::path& path)
    {
        std::ifstream stream(path, std::ios::binary);
        if (!stream)
        {
            return {};
        }
        return std::string(std::istreambuf_iterator<char>(stream), std::istreambuf_iterator<char>());
    }

    std::vector<fs::path> FindShippedMaterials()
    {
        std::vector<fs::path> materials;
        const fs::path root = fs::path(EFFEKSEER_GEM_SOURCE_DIR) / "Assets";
        std::error_code error;
        for (fs::recursive_directory_iterator iterator(root, error), end; iterator != end; iterator.increment(error))
        {
            if (error)
            {
                break;
            }
            if (!iterator->is_regular_file(error) || iterator->path().extension() != ".efkmat")
            {
                continue;
            }
            const bool generated = std::any_of(iterator->path().begin(), iterator->path().end(),
                [](const fs::path& part) { return part == Material::GeneratedShaderFolder; });
            if (!generated)
            {
                materials.push_back(iterator->path());
            }
        }
        return materials;
    }

    void AppendU32(std::vector<uint8_t>& bytes, uint32_t value)
    {
        const uint8_t* raw = reinterpret_cast<const uint8_t*>(&value);
        bytes.insert(bytes.end(), raw, raw + sizeof(value));
    }

    void AppendU64(std::vector<uint8_t>& bytes, uint64_t value)
    {
        const uint8_t* raw = reinterpret_cast<const uint8_t*>(&value);
        bytes.insert(bytes.end(), raw, raw + sizeof(value));
    }
}

TEST(EffekseerMaterial, ParsesUnlitSampleMaterial)
{
    Material::Document document;
    std::string error;
    ASSERT_TRUE(LoadGemMaterial("Effekseer/Sample/00_MaterialBasic/Materials/Unlit.efkmat", document, error))
        << error;

    EXPECT_EQ(document.m_version, 3);
    EXPECT_EQ(document.m_shadingModel, 1);
    EXPECT_FALSE(document.m_hasRefraction);
    ASSERT_EQ(document.m_textures.size(), 1u);
    EXPECT_EQ(document.m_textures[0].m_name, "efk_texture_266");
    EXPECT_EQ(document.m_textures[0].m_wrap, 0);
    EXPECT_TRUE(document.m_uniforms.empty());
    EXPECT_NE(document.m_genericCode.find("$TEX_P0$"), std::string::npos);

    std::string reason;
    EXPECT_TRUE(document.IsSupportedByGenerator(reason)) << reason;
}

TEST(EffekseerMaterial, ParsesUniformsAndMultipleTextures)
{
    Material::Document document;
    std::string error;
    ASSERT_TRUE(LoadGemMaterial("Effekseer/Sample/00_MaterialBasic/Materials/Dissolve.efkmat", document, error))
        << error;

    ASSERT_EQ(document.m_textures.size(), 2u);
    ASSERT_EQ(document.m_uniforms.size(), 1u);
    EXPECT_EQ(document.m_uniforms[0].m_name, "efk_uniform_572");
    EXPECT_EQ(static_cast<int>(document.m_uniforms[0].m_type), static_cast<int>(Material::UniformType::Float3));
    EXPECT_FLOAT_EQ(document.m_uniforms[0].m_defaults[0], 2.0f);
    EXPECT_EQ(document.m_customData1Count, 1);
}

TEST(EffekseerMaterial, ParsesVersion1610Material)
{
    Material::Document document;
    std::string error;
    ASSERT_TRUE(LoadGemMaterial(
        "Effekseer/Sample/03_Hanmado01/Material/mat_eff_hit_himatsu.efkmat", document, error)) << error;

    EXPECT_EQ(document.m_version, 1610);
    ASSERT_EQ(document.m_textures.size(), 3u);
    EXPECT_EQ(document.m_textures[0].m_wrap, 1);
    ASSERT_EQ(document.m_uniforms.size(), 2u);
    EXPECT_EQ(static_cast<int>(document.m_uniforms[1].m_type), static_cast<int>(Material::UniformType::Float3));
}

TEST(EffekseerMaterial, ParsesCompiledMaterialContainer)
{
    Material::Document source;
    std::string error;
    ASSERT_TRUE(LoadGemMaterial("Effekseer/Sample/00_MaterialBasic/Materials/Unlit.efkmat", source, error))
        << error;

    const AZStd::string path = GemAssetPath("Effekseer/Sample/00_MaterialBasic/Materials/Unlit.efkmat");
    ASSERT_FALSE(path.empty());
    AZStd::vector<AZ::u8> efkm;
    ASSERT_TRUE(EffekseerGemTest::ReadFileBytes(path, efkm));

    std::vector<uint8_t> emcb;
    emcb.insert(emcb.end(), { 'e', 'M', 'C', 'B' });
    AppendU32(emcb, 1612);
    AppendU64(emcb, 0x1122334455667788ull);
    AppendU32(emcb, 2);
    AppendU32(emcb, 3);
    AppendU32(emcb, 30);
    AppendU32(emcb, static_cast<uint32_t>(efkm.size()));
    emcb.insert(emcb.end(), efkm.begin(), efkm.end());

    Material::Document compiled;
    ASSERT_TRUE(compiled.Load(emcb.data(), emcb.size(), error)) << error;
    EXPECT_EQ(compiled.m_genericCode, source.m_genericCode);
    EXPECT_EQ(compiled.m_guid, source.m_guid);
}

TEST(EffekseerMaterial, RejectsGarbage)
{
    Material::Document document;
    std::string error;
    const uint8_t garbage[8] = { 'n', 'o', 't', 'a', 'm', 'a', 't', 0 };
    EXPECT_FALSE(document.Load(garbage, sizeof(garbage), error));
    EXPECT_FALSE(error.empty());

    EXPECT_FALSE(document.Load(garbage, 0, error));
    EXPECT_FALSE(error.empty());
}

TEST(EffekseerMaterial, GeneratesUnlitShader)
{
    Material::Document document;
    std::string error;
    ASSERT_TRUE(LoadGemMaterial("Effekseer/Sample/00_MaterialBasic/Materials/Unlit.efkmat", document, error))
        << error;

    const std::string stem = Material::MakeShaderStem("Unlit", document.m_guid);
    Material::GeneratedShader generated;
    ASSERT_TRUE(Material::GenerateShader(document, stem, generated, error)) << error;

    EXPECT_EQ(generated.m_stem, stem);
    EXPECT_NE(generated.m_azsl.find("DrawSrg::m_texture_0.Sample"), std::string::npos);
    EXPECT_NE(generated.m_azsl.find("float4(emissive, opacity)"), std::string::npos);
    EXPECT_EQ(generated.m_azsl.find("calcLightingGGX"), std::string::npos);
    EXPECT_NE(generated.m_azsl.find("worldPos = worldPos + worldPositionOffset"), std::string::npos);
    EXPECT_NE(generated.m_shaderJson.find("\"Source\": \"" + stem + ".azsl\""), std::string::npos);
    EXPECT_NE(generated.m_shaderJson.find("\"DrawList\": \"effekseer\""), std::string::npos);
}

TEST(EffekseerMaterial, GeneratesLitShaderWithEffekseerLighting)
{
    Material::Document document;
    std::string error;
    ASSERT_TRUE(LoadGemMaterial("Effekseer/Sample/00_MaterialBasic/Materials/Unlit.efkmat", document, error))
        << error;

    document.m_shadingModel = 0;

    Material::GeneratedShader generated;
    ASSERT_TRUE(Material::GenerateShader(document, "LitMaterial", generated, error)) << error;

    EXPECT_NE(generated.m_azsl.find("calcLightingGGX"), std::string::npos);
    EXPECT_NE(generated.m_azsl.find("calcDirectionalLightDiffuseColor"), std::string::npos);
    EXPECT_NE(generated.m_azsl.find("DrawSrg::m_lightAmbient"), std::string::npos);
    EXPECT_EQ(generated.m_azsl.find("float4(emissive, opacity)"), std::string::npos);
}

TEST(EffekseerMaterial, GeneratesRefractionVariantForRefractionMaterials)
{
    Material::Document document;
    std::string error;
    ASSERT_TRUE(LoadGemMaterial("Effekseer/Sample/03_Hanmado01/Material/mat_eff_yugami.efkmat", document, error))
        << error;
    ASSERT_TRUE(document.m_hasRefraction);

    const std::string stem = Material::MakeShaderStem("mat_eff_yugami", document.m_guid);
    Material::GeneratedShader generated;
    ASSERT_TRUE(Material::GenerateShader(document, stem, generated, error)) << error;

    EXPECT_TRUE(generated.m_warnings.empty());

    ASSERT_EQ(generated.m_refractionStem, stem + "_refraction");
    ASSERT_FALSE(generated.m_refractionAzsl.empty());
    ASSERT_FALSE(generated.m_refractionShaderJson.empty());

    EXPECT_NE(generated.m_refractionAzsl.find("DrawSrg::m_texture_0.Sample"), std::string::npos);
    EXPECT_NE(generated.m_refractionAzsl.find("Texture2D m_background;"), std::string::npos);
    EXPECT_NE(generated.m_refractionAzsl.find("Sampler m_backgroundSampler"), std::string::npos);
    EXPECT_NE(generated.m_refractionAzsl.find("row_major float4x4 m_cameraToView;"), std::string::npos);
    EXPECT_NE(generated.m_refractionAzsl.find("float4 m_posP : TEXCOORD6;"), std::string::npos);
    EXPECT_NE(generated.m_refractionAzsl.find("output.m_posP = output.m_position;"), std::string::npos);
    EXPECT_NE(generated.m_refractionAzsl.find("(refraction - airRefraction)"), std::string::npos);
    EXPECT_NE(generated.m_refractionAzsl.find("DrawSrg::m_background.Sample(DrawSrg::m_backgroundSampler, distortUV)"),
        std::string::npos);
    EXPECT_EQ(generated.m_refractionAzsl.find("float4(emissive, opacity)"), std::string::npos);
    EXPECT_EQ(generated.m_refractionAzsl.find("calcLightingGGX"), std::string::npos);
    EXPECT_NE(generated.m_refractionShaderJson.find("\"Source\": \"" + generated.m_refractionStem + ".azsl\""),
        std::string::npos);
}

TEST(EffekseerMaterial, EmitsNoRefractionVariantWithoutRefraction)
{
    Material::Document document;
    std::string error;
    ASSERT_TRUE(LoadGemMaterial("Effekseer/Sample/00_MaterialBasic/Materials/Unlit.efkmat", document, error))
        << error;
    ASSERT_FALSE(document.m_hasRefraction);

    Material::GeneratedShader generated;
    ASSERT_TRUE(Material::GenerateShader(document, "Unlit", generated, error)) << error;

    EXPECT_TRUE(generated.m_refractionStem.empty());
    EXPECT_TRUE(generated.m_refractionAzsl.empty());
    EXPECT_TRUE(generated.m_refractionShaderJson.empty());
}

TEST(EffekseerMaterial, RejectsUnknownCodeTokens)
{
    Material::Document document;
    std::string error;
    ASSERT_TRUE(LoadGemMaterial("Effekseer/Sample/00_MaterialBasic/Materials/Unlit.efkmat", document, error))
        << error;

    document.m_genericCode += "\n$F4$ val99 = $UNSUPPORTED_TOKEN$;\n";

    Material::GeneratedShader generated;
    error.clear();
    EXPECT_FALSE(Material::GenerateShader(document, "Broken", generated, error));
    EXPECT_NE(error.find("$UNSUPPORTED_TOKEN$"), std::string::npos);
}

TEST(EffekseerMaterial, GeneratesGradientMaterials)
{
    Material::Document document;
    std::string error;
    ASSERT_TRUE(LoadGemMaterial("Effekseer/Sample/00_MaterialBasic/Materials/Unlit.efkmat", document, error))
        << error;

    Material::GradientSlot dynamic;
    dynamic.m_name = "efk_gradient_900";
    dynamic.m_colorCount = 2;
    dynamic.m_colors[0] = { 0.0f, { 1.0f, 0.0f, 0.0f }, 1.0f };
    dynamic.m_colors[1] = { 1.0f, { 0.0f, 0.0f, 1.0f }, 2.0f };
    dynamic.m_alphaCount = 1;
    dynamic.m_alphas[0] = { 0.5f, 0.25f };
    document.m_gradients.push_back(dynamic);

    Material::GradientSlot fixed;
    fixed.m_name = "efk_gradient_901";
    fixed.m_colorCount = 1;
    fixed.m_colors[0] = { 0.25f, { 0.5f, 0.5f, 0.5f }, 1.0f };
    document.m_fixedGradients.push_back(fixed);

    document.m_genericCode +=
        "\n$F4$ val90 = SampleGradient(GradientParameter(efk_gradient_900_0, efk_gradient_900_1,"
        " efk_gradient_900_2, efk_gradient_900_3, efk_gradient_900_4, efk_gradient_900_5,"
        " efk_gradient_900_6, efk_gradient_900_7, efk_gradient_900_8, efk_gradient_900_9,"
        " efk_gradient_900_10, efk_gradient_900_11, efk_gradient_900_12), 0.5);"
        "\n$F4$ val91 = SampleGradient(efk_gradient_901(), 0.5);\n";

    std::string reason;
    EXPECT_TRUE(document.IsSupportedByGenerator(reason)) << reason;

    Material::GeneratedShader generated;
    error.clear();
    ASSERT_TRUE(Material::GenerateShader(document, "Gradients", generated, error)) << error;

    EXPECT_NE(generated.m_azsl.find("float4 efk_gradient_900_0;"), std::string::npos);
    EXPECT_NE(generated.m_azsl.find("float4 efk_gradient_900_12;"), std::string::npos);
    EXPECT_NE(generated.m_azsl.find("DrawSrg::efk_gradient_900_0"), std::string::npos);
    EXPECT_NE(generated.m_azsl.find("Gradient efk_gradient_901()"), std::string::npos);
    EXPECT_EQ(generated.m_azsl.find("DrawSrg::efk_gradient_901"), std::string::npos);
    EXPECT_NE(generated.m_azsl.find("g.colors[0] = float4(0.5, 0.5, 0.5, 0.25);"), std::string::npos);
    EXPECT_NE(generated.m_azsl.find("g.colors[1] = float4(0.5, 0.5, 0.5, 1.25);"), std::string::npos);
    EXPECT_NE(generated.m_azsl.find("g.alphas[0] = float2(1.0, 0.0);"), std::string::npos);
    EXPECT_NE(generated.m_azsl.find("float4 SampleGradient(Gradient gradient, float t)"), std::string::npos);
}

TEST(EffekseerMaterial, RejectsInvalidGradientNamesAndCounts)
{
    Material::Document document;
    std::string error;
    ASSERT_TRUE(LoadGemMaterial("Effekseer/Sample/00_MaterialBasic/Materials/Unlit.efkmat", document, error))
        << error;

    Material::GeneratedShader generated;
    std::string reason;

    Material::GradientSlot spaced;
    spaced.m_name = "efk_gradient_bad name";
    document.m_fixedGradients.push_back(spaced);
    EXPECT_FALSE(document.IsSupportedByGenerator(reason));
    EXPECT_NE(reason.find("efk_gradient_bad name"), std::string::npos);
    error.clear();
    EXPECT_FALSE(Material::GenerateShader(document, "BadGradientName", generated, error));
    document.m_fixedGradients.clear();

    Material::GradientSlot leadingDigit;
    leadingDigit.m_name = "9bad";
    document.m_gradients.push_back(leadingDigit);
    EXPECT_FALSE(document.IsSupportedByGenerator(reason));
    document.m_gradients.clear();

    Material::GradientSlot duplicate;
    duplicate.m_name = "efk_gradient_dup";
    document.m_fixedGradients.push_back(duplicate);
    document.m_fixedGradients.push_back(duplicate);
    EXPECT_FALSE(document.IsSupportedByGenerator(reason));
    EXPECT_NE(reason.find("efk_gradient_dup"), std::string::npos);
    document.m_fixedGradients.clear();

    Material::GradientSlot overfull;
    overfull.m_name = "efk_gradient_over";
    overfull.m_colorCount = 9;
    document.m_fixedGradients.push_back(overfull);
    EXPECT_FALSE(document.IsSupportedByGenerator(reason));
    document.m_fixedGradients.clear();

    Material::GradientSlot negative;
    negative.m_name = "efk_gradient_negative";
    negative.m_alphaCount = -1;
    document.m_gradients.push_back(negative);
    EXPECT_FALSE(document.IsSupportedByGenerator(reason));
    document.m_gradients.clear();

    EXPECT_TRUE(document.IsSupportedByGenerator(reason)) << reason;
}

TEST(EffekseerMaterial, RejectsBareUniformAndGradientPrefixes)
{
    Material::Document document;
    std::string error;
    ASSERT_TRUE(LoadGemMaterial("Effekseer/Sample/00_MaterialBasic/Materials/Unlit.efkmat", document, error))
        << error;

    document.m_genericCode += "\n$F4$ val95 = efk_uniform_ + 1.0;\n";

    Material::GeneratedShader generated;
    error.clear();
    EXPECT_FALSE(Material::GenerateShader(document, "BareUniform", generated, error));
    EXPECT_NE(error.find("efk_uniform_"), std::string::npos);

    Material::Document gradientDocument;
    ASSERT_TRUE(
        LoadGemMaterial("Effekseer/Sample/00_MaterialBasic/Materials/Unlit.efkmat", gradientDocument, error))
        << error;
    gradientDocument.m_genericCode += "\n$F4$ val96 = efk_gradient_();\n";
    error.clear();
    EXPECT_FALSE(Material::GenerateShader(gradientDocument, "BareGradient", generated, error));
    EXPECT_NE(error.find("efk_gradient_"), std::string::npos);
}

TEST(EffekseerMaterial, GeneratesDefaultsForGradientsWithoutKeys)
{
    Material::Document document;
    std::string error;
    ASSERT_TRUE(LoadGemMaterial("Effekseer/Sample/00_MaterialBasic/Materials/Unlit.efkmat", document, error))
        << error;

    Material::GradientSlot empty;
    empty.m_name = "efk_gradient_empty";
    document.m_fixedGradients.push_back(empty);

    Material::GeneratedShader generated;
    ASSERT_TRUE(Material::GenerateShader(document, "EmptyGradient", generated, error)) << error;

    EXPECT_NE(generated.m_azsl.find("Gradient efk_gradient_empty()"), std::string::npos);
    EXPECT_NE(generated.m_azsl.find("g.colorCount = 0;"), std::string::npos);
    EXPECT_NE(generated.m_azsl.find("g.alphaCount = 0;"), std::string::npos);
    EXPECT_NE(generated.m_azsl.find("g.colors[0] = float4(1.0, 1.0, 1.0, 0.0);"), std::string::npos);
    EXPECT_NE(generated.m_azsl.find("g.colors[7] = float4(1.0, 1.0, 1.0, 0.0);"), std::string::npos);
    EXPECT_NE(generated.m_azsl.find("g.alphas[0] = float2(1.0, 0.0);"), std::string::npos);
    EXPECT_NE(generated.m_azsl.find("g.alphas[7] = float2(1.0, 0.0);"), std::string::npos);
}

TEST(EffekseerMaterial, TranslatesPredefinedTokens)
{
    Material::Document document;
    std::string error;
    ASSERT_TRUE(LoadGemMaterial("Effekseer/Sample/00_MaterialBasic/Materials/Unlit.efkmat", document, error))
        << error;

    document.m_genericCode +=
        "\n$F1$ val91 = $LOCALTIME$ + $EFFECTSCALE$ + $PARTICLE_TIME_NORMALIZED$"
        " + $PARTICLE_TIME_SECONDS$;"
        "\n$F1$ val92 = $MOD(val91, 2.0);\n";

    Material::GeneratedShader generated;
    error.clear();
    ASSERT_TRUE(Material::GenerateShader(document, "Tokens", generated, error)) << error;

    EXPECT_NE(generated.m_azsl.find("DrawSrg::m_predefined.w"), std::string::npos);
    EXPECT_NE(generated.m_azsl.find("DrawSrg::m_predefined.y"), std::string::npos);
    EXPECT_NE(generated.m_azsl.find("particleTime.x"), std::string::npos);
    EXPECT_NE(generated.m_azsl.find("particleTime.y"), std::string::npos);
    EXPECT_NE(generated.m_azsl.find("fmod(val91, 2.0)"), std::string::npos);
}

TEST(EffekseerMaterial, SimpleVertexSkipsVertexStageCode)
{
    Material::Document document;
    std::string error;
    ASSERT_TRUE(LoadGemMaterial("Effekseer/Sample/00_MaterialBasic/Materials/Unlit.efkmat", document, error))
        << error;

    document.m_isSimpleVertex = true;

    std::string reason;
    EXPECT_TRUE(document.IsSupportedByGenerator(reason)) << reason;

    Material::GeneratedShader generated;
    error.clear();
    ASSERT_TRUE(Material::GenerateShader(document, "Simple", generated, error)) << error;

    EXPECT_EQ(generated.m_azsl.find("worldPos + worldPositionOffset"), std::string::npos);
    EXPECT_NE(generated.m_azsl.find("m_texture_0.Sample"), std::string::npos);
}

TEST(EffekseerMaterial, GeneratesEveryShippedMaterial)
{
    const std::vector<fs::path> materials = FindShippedMaterials();
    ASSERT_GE(materials.size(), 18u);

    for (const fs::path& path : materials)
    {
        Material::Document document;
        std::string error;
        ASSERT_TRUE(document.LoadFile(path.string(), error)) << path.string() << ": " << error;

        const std::string stem = Material::MakeShaderStem(path.stem().string(), document.m_guid);
        Material::GeneratedShader generated;
        EXPECT_TRUE(Material::GenerateShader(document, stem, generated, error))
            << path.string() << ": " << error;
    }
}

TEST(EffekseerMaterial, GeneratedSourcesAreUpToDate)
{
    const std::vector<fs::path> materials = FindShippedMaterials();
    ASSERT_GE(materials.size(), 18u);

    for (const fs::path& path : materials)
    {
        Material::Document document;
        std::string error;
        ASSERT_TRUE(document.LoadFile(path.string(), error)) << path.string() << ": " << error;

        const std::string stem = Material::MakeShaderStem(path.stem().string(), document.m_guid);
        Material::GeneratedShader generated;
        ASSERT_TRUE(Material::GenerateShader(document, stem, generated, error))
            << path.string() << ": " << error;

        const fs::path folder = path.parent_path() / Material::GeneratedShaderFolder;
        EXPECT_EQ(ReadTextFile(folder / (stem + ".azsl")), generated.m_azsl)
            << "generated shader out of date for " << path.string()
            << "; run Scripts/generate_material_shaders.py";
        EXPECT_EQ(ReadTextFile(folder / (stem + ".shader")), generated.m_shaderJson)
            << "generated shader out of date for " << path.string();
        if (!generated.m_refractionAzsl.empty())
        {
            EXPECT_EQ(ReadTextFile(folder / (generated.m_refractionStem + ".azsl")), generated.m_refractionAzsl)
                << "generated refraction shader out of date for " << path.string()
                << "; run Scripts/generate_material_shaders.py";
            EXPECT_EQ(ReadTextFile(folder / (generated.m_refractionStem + ".shader")), generated.m_refractionShaderJson)
                << "generated refraction shader descriptor out of date for " << path.string();
        }
    }
}

TEST(EffekseerMaterial, ShaderPathsAreDerivedFromTheMaterialPath)
{
    const std::string source = "Effekseer/Sample/00_MaterialBasic/Materials/Unlit.efkmat";
    const std::string stem = Material::MakeShaderStem("Unlit", 0xABCDEF);
    EXPECT_EQ(Material::MakeShaderSourcePath(source, 0xABCDEF),
        "Effekseer/Sample/00_MaterialBasic/Materials/MaterialShaders/" + stem + ".shader");
    EXPECT_EQ(Material::MakeShaderProductPath(source, 0xABCDEF),
        "Effekseer/Sample/00_MaterialBasic/Materials/MaterialShaders/" + stem + ".azshader");
    EXPECT_EQ(Material::MakeRefractionShaderSourcePath(source, 0xABCDEF),
        "Effekseer/Sample/00_MaterialBasic/Materials/MaterialShaders/" + stem + "_refraction.shader");
    EXPECT_EQ(Material::MakeRefractionShaderProductPath(source, 0xABCDEF),
        "Effekseer/Sample/00_MaterialBasic/Materials/MaterialShaders/" + stem + "_refraction.azshader");
}

TEST(EffekseerMaterial, AssetReflectsAndSerializes)
{
    EffekseerGemTest::ScopedGenericClassInfoCleanup genericClassInfoCleanup;
    AZ::SerializeContext* serializeContext = nullptr;
    AZ::ComponentApplicationBus::BroadcastResult(
        serializeContext, &AZ::ComponentApplicationRequests::GetSerializeContext);

    AZStd::unique_ptr<AZ::SerializeContext> privateContext;
    if (serializeContext == nullptr)
    {
        privateContext = AZStd::make_unique<AZ::SerializeContext>();
        serializeContext = privateContext.get();
    }

    EffekseerGem::EffekseerMaterialAsset::Reflect(serializeContext);
    AZ::Data::AssetData::Reflect(serializeContext);
    ASSERT_NE(serializeContext->FindClassData(azrtti_typeid<EffekseerGem::EffekseerMaterialAsset>()), nullptr);

    EffekseerGem::EffekseerMaterialAsset asset;
    asset.m_sourcePath = "Materials/Foo.efkmat";
    asset.m_shaderPath = "Materials/MaterialShaders/Foo.azshader";
    asset.m_shadingModel = 1;
    asset.m_customData1Count = 2;
    asset.m_supported = true;
    EffekseerGem::EffekseerMaterialAsset::TextureSlot texture;
    texture.m_name = "efk_texture_1";
    texture.m_index = 3;
    texture.m_wrap = 1;
    asset.m_textures.push_back(texture);
    EffekseerGem::EffekseerMaterialAsset::UniformSlot uniform;
    uniform.m_name = "efk_uniform_2";
    uniform.m_type = 2;
    uniform.m_defaults = { 1.0f, 2.0f, 3.0f, 4.0f };
    asset.m_uniforms.push_back(uniform);

    AZStd::vector<AZ::u8> buffer;
    AZ::IO::ByteContainerStream<AZStd::vector<AZ::u8>> stream(&buffer);
    ASSERT_TRUE(AZ::Utils::SaveObjectToStream(stream, AZ::DataStream::ST_BINARY, &asset, serializeContext));

    AZ::IO::ByteContainerStream<AZStd::vector<AZ::u8>> readStream(&buffer);
    EffekseerGem::EffekseerMaterialAsset* loaded =
        AZ::Utils::LoadObjectFromStream<EffekseerGem::EffekseerMaterialAsset>(readStream, serializeContext);
    ASSERT_NE(loaded, nullptr);

    EXPECT_EQ(loaded->m_sourcePath, "Materials/Foo.efkmat");
    EXPECT_EQ(loaded->m_shaderPath, "Materials/MaterialShaders/Foo.azshader");
    EXPECT_EQ(loaded->m_shadingModel, 1u);
    EXPECT_TRUE(loaded->m_supported);
    ASSERT_EQ(loaded->m_textures.size(), 1u);
    EXPECT_EQ(loaded->m_textures[0].m_index, 3u);
    EXPECT_EQ(loaded->m_textures[0].m_wrap, 1u);
    ASSERT_EQ(loaded->m_uniforms.size(), 1u);
    EXPECT_FLOAT_EQ(loaded->m_uniforms[0].m_defaults[3], 4.0f);

    delete loaded;
}
