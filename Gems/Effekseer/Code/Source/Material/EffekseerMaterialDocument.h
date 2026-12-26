/*
 * Copyright (c) Contributors to the Open 3D Engine Project.
 * For complete copyright and license terms please see the LICENSE at the root of this distribution.
 *
 * SPDX-License-Identifier: Apache-2.0 OR MIT
 *
 */

#pragma once

#include <array>
#include <cstdint>
#include <string>
#include <vector>

namespace EffekseerGem::Material
{
    enum class UniformType : int32_t
    {
        Float = 0,
        Float2 = 1,
        Float3 = 2,
        Float4 = 3,
    };

    struct TextureSlot
    {
        std::string m_name;
        std::string m_path;
        int32_t m_index = 0;
        int32_t m_colorType = 0;
        int32_t m_wrap = 0;
    };

    struct UniformSlot
    {
        std::string m_name;
        int32_t m_offset = 0;
        UniformType m_type = UniformType::Float;
        float m_defaults[4] = { 0.0f, 0.0f, 0.0f, 0.0f };
    };

    struct GradientColorKey
    {
        float m_position = 0.0f;
        float m_color[3] = { 0.0f, 0.0f, 0.0f };
        float m_intensity = 1.0f;
    };

    struct GradientAlphaKey
    {
        float m_position = 0.0f;
        float m_alpha = 1.0f;
    };

    struct GradientSlot
    {
        std::string m_name;
        int32_t m_colorCount = 0;
        std::array<GradientColorKey, 8> m_colors;
        int32_t m_alphaCount = 0;
        std::array<GradientAlphaKey, 8> m_alphas;
    };

    struct Document
    {
        uint64_t m_guid = 0;
        int32_t m_version = 0;

        int32_t m_shadingModel = 0;
        bool m_hasNormal = false;
        bool m_hasRefraction = false;
        bool m_isSimpleVertex = false;
        int32_t m_customData1Count = 0;
        int32_t m_customData2Count = 0;

        std::vector<TextureSlot> m_textures;
        std::vector<UniformSlot> m_uniforms;

        std::vector<GradientSlot> m_gradients;
        std::vector<GradientSlot> m_fixedGradients;

        std::vector<int32_t> m_requiredMethods;

        std::string m_genericCode;

        bool Load(const uint8_t* data, size_t size, std::string& error);

        bool LoadFile(const std::string& path, std::string& error);

        bool IsSupportedByGenerator(std::string& reason) const;
    };

    struct GeneratedShader
    {
        std::string m_azsl;
        std::string m_shaderJson;
        std::string m_stem;
        std::vector<std::string> m_warnings;

        std::string m_refractionStem;
        std::string m_refractionAzsl;
        std::string m_refractionShaderJson;
    };

    std::string MakeShaderStem(const std::string& materialStem, uint64_t guid);

    inline constexpr const char* GeneratedShaderFolder = "MaterialShaders";

    std::string MakeShaderSourcePath(const std::string& materialSourcePath, uint64_t guid);

    std::string MakeShaderProductPath(const std::string& materialSourcePath, uint64_t guid);

    std::string MakeRefractionShaderSourcePath(const std::string& materialSourcePath, uint64_t guid);
    std::string MakeRefractionShaderProductPath(const std::string& materialSourcePath, uint64_t guid);

    bool GenerateShader(const Document& document, const std::string& shaderStem, GeneratedShader& out,
        std::string& error);
}
