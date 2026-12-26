/*
 * Copyright (c) Contributors to the Open 3D Engine Project.
 * For complete copyright and license terms please see the LICENSE at the root of this distribution.
 *
 * SPDX-License-Identifier: Apache-2.0 OR MIT
 *
 */

#include <Material/EffekseerMaterialDocument.h>

#include <algorithm>
#include <cstdarg>
#include <cstdio>
#include <cstring>
#include <fstream>
#include <map>
#include <set>
#include <sstream>

namespace EffekseerGem::Material
{
    namespace
    {
        constexpr int32_t MaterialVersionOldest = 0;
        constexpr int32_t MaterialVersionLatest = 1810;
        constexpr int32_t MaterialVersion17Alpha4 = 1703;

        constexpr int32_t CountMax = 1024;
        constexpr int32_t StringMax = 1024 * 1024;
        constexpr int32_t ChunkMax = 256 * 1024 * 1024;

        class Reader
        {
        public:
            Reader(const uint8_t* data, size_t size)
                : m_data(data)
                , m_size(size)
            {
            }

            explicit Reader(const std::vector<uint8_t>& data)
                : Reader(data.data(), data.size())
            {
            }

            bool Read(void* destination, size_t size)
            {
                if (size > Remaining())
                {
                    return false;
                }
                std::memcpy(destination, m_data + m_pos, size);
                m_pos += size;
                return true;
            }

            bool ReadI32(int32_t& value, int32_t minimum = INT32_MIN, int32_t maximum = INT32_MAX)
            {
                int32_t raw = 0;
                if (!Read(&raw, sizeof(raw)) || raw < minimum || raw > maximum)
                {
                    return false;
                }
                value = raw;
                return true;
            }

            bool ReadU64(uint64_t& value)
            {
                return Read(&value, sizeof(value));
            }

            bool ReadF32(float& value)
            {
                return Read(&value, sizeof(value));
            }

            bool ReadString(std::string& value)
            {
                int32_t length = 0;
                if (!ReadI32(length, 1, StringMax) || static_cast<size_t>(length) > Remaining())
                {
                    return false;
                }
                const uint8_t* bytes = m_data + m_pos;
                if (bytes[length - 1] != '\0')
                {
                    return false;
                }
                value.assign(reinterpret_cast<const char*>(bytes), static_cast<size_t>(length - 1));
                m_pos += static_cast<size_t>(length);
                return true;
            }

            bool Skip(size_t size)
            {
                if (size > Remaining())
                {
                    return false;
                }
                m_pos += size;
                return true;
            }

            size_t Remaining() const
            {
                return m_size - m_pos;
            }

            const uint8_t* Current() const
            {
                return m_data + m_pos;
            }

        private:
            const uint8_t* m_data = nullptr;
            size_t m_size = 0;
            size_t m_pos = 0;
        };

        bool IsIdentifierCharacter(char character)
        {
            return (character >= 'a' && character <= 'z') || (character >= 'A' && character <= 'Z') ||
                (character >= '0' && character <= '9') || character == '_';
        }

        bool IsValidHlslIdentifier(const std::string& value)
        {
            if (value.empty())
            {
                return false;
            }
            const char first = value.front();
            const bool firstIsValid =
                (first >= 'a' && first <= 'z') || (first >= 'A' && first <= 'Z') || first == '_';
            if (!firstIsValid)
            {
                return false;
            }
            for (size_t i = 1; i < value.size(); ++i)
            {
                if (!IsIdentifierCharacter(value[i]))
                {
                    return false;
                }
            }
            return true;
        }

        void AppendFormatted(std::string& dest, const char* format, ...)
        {
            va_list args;
            va_start(args, format);
            va_list argsCopy;
            va_copy(argsCopy, args);
            const int needed = std::vsnprintf(nullptr, 0, format, argsCopy);
            va_end(argsCopy);
            if (needed > 0)
            {
                std::vector<char> buffer(static_cast<size_t>(needed) + 1, '\0');
                std::vsnprintf(buffer.data(), buffer.size(), format, args);
                dest.append(buffer.data(), static_cast<size_t>(needed));
            }
            va_end(args);
        }

        bool ReadGradient(Reader& reader, GradientSlot& gradient)
        {
            int32_t colorCount = 0;
            if (!reader.ReadI32(colorCount, 0, 8))
            {
                return false;
            }
            gradient.m_colorCount = colorCount;
            for (int32_t i = 0; i < colorCount; ++i)
            {
                GradientColorKey& key = gradient.m_colors[static_cast<size_t>(i)];
                if (!reader.ReadF32(key.m_position) || !reader.ReadF32(key.m_color[0]) ||
                    !reader.ReadF32(key.m_color[1]) || !reader.ReadF32(key.m_color[2]) ||
                    !reader.ReadF32(key.m_intensity))
                {
                    return false;
                }
            }
            int32_t alphaCount = 0;
            if (!reader.ReadI32(alphaCount, 0, 8))
            {
                return false;
            }
            gradient.m_alphaCount = alphaCount;
            for (int32_t i = 0; i < alphaCount; ++i)
            {
                GradientAlphaKey& key = gradient.m_alphas[static_cast<size_t>(i)];
                if (!reader.ReadF32(key.m_position) || !reader.ReadF32(key.m_alpha))
                {
                    return false;
                }
            }
            return true;
        }

        bool ParseEfkm(const uint8_t* data, size_t size, Document& document, std::string& error)
        {
            Reader reader(data, size);

            char prefix[4] = {};
            if (!reader.Read(prefix, 4) || std::memcmp(prefix, "EFKM", 4) != 0)
            {
                error = "not an Effekseer material file (missing 'EFKM' prefix)";
                return false;
            }

            int32_t version = 0;
            uint64_t guid = 0;
            if (!reader.ReadI32(version, MaterialVersionOldest, MaterialVersionLatest) || !reader.ReadU64(guid))
            {
                error = "truncated material header";
                return false;
            }

            document.m_version = version;
            document.m_guid = guid;

            bool sawParameters = false;
            while (reader.Remaining() > 0)
            {
                char chunk[4] = {};
                int32_t chunkSize = 0;
                if (!reader.Read(chunk, 4) || !reader.ReadI32(chunkSize, 0, ChunkMax) ||
                    static_cast<size_t>(chunkSize) > reader.Remaining())
                {
                    error = "truncated material chunk header";
                    return false;
                }

                Reader body(reader.Current(), static_cast<size_t>(chunkSize));
                if (!reader.Skip(static_cast<size_t>(chunkSize)))
                {
                    error = "truncated material chunk";
                    return false;
                }

                if (std::memcmp(chunk, "PRM_", 4) == 0)
                {
                    sawParameters = true;
                    int32_t hasNormal = 0;
                    int32_t hasRefraction = 0;
                    if (!body.ReadI32(document.m_shadingModel) || !body.ReadI32(hasNormal) ||
                        !body.ReadI32(hasRefraction) || !body.ReadI32(document.m_customData1Count, 0, 4) ||
                        !body.ReadI32(document.m_customData2Count, 0, 4))
                    {
                        error = "truncated material parameters";
                        return false;
                    }
                    document.m_hasNormal = hasNormal > 0;
                    document.m_hasRefraction = hasRefraction > 0;

                    if (version >= MaterialVersion17Alpha4)
                    {
                        int32_t requiredCount = 0;
                        if (!body.ReadI32(requiredCount, 0, CountMax))
                        {
                            error = "truncated required-method list";
                            return false;
                        }
                        for (int32_t i = 0; i < requiredCount; ++i)
                        {
                            int32_t method = 0;
                            if (!body.ReadI32(method))
                            {
                                error = "truncated required-method entry";
                                return false;
                            }
                            document.m_requiredMethods.push_back(method);
                        }
                    }

                    int32_t textureCount = 0;
                    if (!body.ReadI32(textureCount, 0, CountMax))
                    {
                        error = "truncated texture list";
                        return false;
                    }
                    for (int32_t i = 0; i < textureCount; ++i)
                    {
                        TextureSlot texture;
                        std::string ignored;
                        if (!body.ReadString(texture.m_name) || (version >= 3 && !body.ReadString(texture.m_name)) ||
                            !body.ReadString(texture.m_path))
                        {
                            error = "truncated texture entry";
                            return false;
                        }
                        int32_t priority = 0;
                        int32_t parameter = 0;
                        if (!body.ReadI32(texture.m_index) || !body.ReadI32(priority) || !body.ReadI32(parameter) ||
                            !body.ReadI32(texture.m_colorType) || !body.ReadI32(texture.m_wrap))
                        {
                            error = "truncated texture parameters";
                            return false;
                        }
                        document.m_textures.push_back(std::move(texture));
                    }

                    int32_t uniformCount = 0;
                    if (!body.ReadI32(uniformCount, 0, CountMax))
                    {
                        error = "truncated uniform list";
                        return false;
                    }
                    for (int32_t i = 0; i < uniformCount; ++i)
                    {
                        UniformSlot uniform;
                        if (!body.ReadString(uniform.m_name) || (version >= 3 && !body.ReadString(uniform.m_name)))
                        {
                            error = "truncated uniform entry";
                            return false;
                        }
                        int32_t priority = 0;
                        int32_t type = 0;
                        if (!body.ReadI32(uniform.m_offset) || !body.ReadI32(priority) || !body.ReadI32(type) ||
                            !body.ReadF32(uniform.m_defaults[0]) || !body.ReadF32(uniform.m_defaults[1]) ||
                            !body.ReadF32(uniform.m_defaults[2]) || !body.ReadF32(uniform.m_defaults[3]))
                        {
                            error = "truncated uniform parameters";
                            return false;
                        }
                        if (type < 0 || type > 3)
                        {
                            error = "uniform '" + uniform.m_name + "' has an unknown type";
                            return false;
                        }
                        uniform.m_type = static_cast<UniformType>(type);
                        document.m_uniforms.push_back(std::move(uniform));
                    }

                    if (version >= MaterialVersion17Alpha4)
                    {
                        const auto readGradients = [&body, &error](std::vector<GradientSlot>& destination) -> bool
                        {
                            int32_t count = 0;
                            if (!body.ReadI32(count, 0, CountMax))
                            {
                                error = "truncated gradient list";
                                return false;
                            }
                            for (int32_t i = 0; i < count; ++i)
                            {
                                GradientSlot gradient;
                                std::string ignoredName;
                                int32_t offset = 0;
                                int32_t priority = 0;
                                if (!body.ReadString(ignoredName) || !body.ReadString(gradient.m_name) ||
                                    !body.ReadI32(offset) || !body.ReadI32(priority) || !ReadGradient(body, gradient))
                                {
                                    error = "truncated gradient entry";
                                    return false;
                                }
                                if (!IsValidHlslIdentifier(gradient.m_name))
                                {
                                    error = "gradient name '" + gradient.m_name + "' is not a valid HLSL identifier";
                                    return false;
                                }
                                if (std::any_of(destination.begin(), destination.end(),
                                        [&gradient](const GradientSlot& existing)
                                        {
                                            return existing.m_name == gradient.m_name;
                                        }))
                                {
                                    error = "duplicate gradient name '" + gradient.m_name + "'";
                                    return false;
                                }
                                destination.push_back(std::move(gradient));
                            }
                            return true;
                        };

                        if (!readGradients(document.m_gradients) || !readGradients(document.m_fixedGradients))
                        {
                            return false;
                        }
                    }
                }
                else if (std::memcmp(chunk, "GENE", 4) == 0)
                {
                    if (!body.ReadString(document.m_genericCode))
                    {
                        error = "truncated generic code";
                        return false;
                    }
                }
            }

            if (!sawParameters)
            {
                error = "material has no parameter chunk";
                return false;
            }
            if (document.m_genericCode.empty())
            {
                error = "material has no generated code";
                return false;
            }
            return true;
        }

        bool ParseEmcb(const uint8_t* data, size_t size, Document& document, std::string& error)
        {
            Reader reader(data, size);
            char prefix[4] = {};
            int32_t version = 0;
            uint64_t guid = 0;
            int32_t platformCount = 0;
            if (!reader.Read(prefix, 4) || std::memcmp(prefix, "eMCB", 4) != 0 ||
                !reader.ReadI32(version) || !reader.ReadU64(guid) ||
                !reader.ReadI32(platformCount, 0, 256) ||
                !reader.Skip(sizeof(uint32_t) * static_cast<size_t>(platformCount)))
            {
                error = "truncated compiled material header";
                return false;
            }

            int32_t originalSize = 0;
            if (!reader.ReadI32(originalSize, 0, ChunkMax) || static_cast<size_t>(originalSize) > reader.Remaining())
            {
                error = "truncated compiled material payload";
                return false;
            }

            if (!ParseEfkm(reader.Current(), static_cast<size_t>(originalSize), document, error))
            {
                return false;
            }
            if (document.m_guid == 0)
            {
                document.m_guid = guid;
            }
            return true;
        }

        std::string Sanitize(const std::string& value)
        {
            std::string result;
            result.reserve(value.size());
            for (char character : value)
            {
                const bool valid = (character >= 'a' && character <= 'z') || (character >= 'A' && character <= 'Z') ||
                    (character >= '0' && character <= '9') || character == '_';
                result.push_back(valid ? character : '_');
            }
            return result.empty() ? std::string("material") : result;
        }

        bool TranslateGenericCode(
            const std::string& source,
            bool vertexStage,
            const Document& document,
            std::string& output,
            std::vector<int32_t>& usedTextures,
            std::vector<std::string>& usedUniforms,
            std::string& error)
        {
            size_t position = 0;
            while (position < source.size())
            {
                const char character = source[position];
                if (character != '$')
                {
                    if (source.compare(position, 12, "efk_uniform_") == 0)
                    {
                        size_t end = position + 12;
                        while (end < source.size() && IsIdentifierCharacter(source[end]))
                        {
                            ++end;
                        }
                        const std::string identifier = source.substr(position, end - position);
                        if (identifier == "efk_uniform_")
                        {
                            error = "the generic code references 'efk_uniform_' without a uniform name";
                            return false;
                        }
                        output += "DrawSrg::";
                        output += identifier;
                        if (std::find(usedUniforms.begin(), usedUniforms.end(), identifier) == usedUniforms.end())
                        {
                            usedUniforms.push_back(identifier);
                        }
                        position = end;
                        continue;
                    }

                    if (source.compare(position, 13, "efk_gradient_") == 0)
                    {
                        size_t end = position + 13;
                        while (end < source.size() && IsIdentifierCharacter(source[end]))
                        {
                            ++end;
                        }
                        const std::string identifier = source.substr(position, end - position);
                        if (identifier == "efk_gradient_")
                        {
                            error = "the generic code references 'efk_gradient_' without a gradient name";
                            return false;
                        }
                        const bool isFixed = std::any_of(
                            document.m_fixedGradients.begin(), document.m_fixedGradients.end(),
                            [&identifier](const GradientSlot& gradient) { return gradient.m_name == identifier; });
                        if (!isFixed)
                        {
                            output += "DrawSrg::";
                        }
                        output += identifier;
                        position = end;
                        continue;
                    }

                    output.push_back(character);
                    ++position;
                    continue;
                }

                if (source.compare(position, 4, "$MOD") == 0)
                {
                    output += "fmod";
                    position += 4;
                    continue;
                }

                const size_t closing = source.find('$', position + 1);
                if (closing == std::string::npos)
                {
                    error = "unterminated '$' token in the generic code";
                    return false;
                }

                const std::string token = source.substr(position + 1, closing - position - 1);
                if (token == "F1")
                {
                    output += "float";
                }
                else if (token == "F2")
                {
                    output += "float2";
                }
                else if (token == "F3")
                {
                    output += "float3";
                }
                else if (token == "F4")
                {
                    output += "float4";
                }
                else if (token == "TIME")
                {
                    output += "DrawSrg::m_predefined.x";
                }
                else if (token == "PTIME")
                {
                    output += "particleTime.x";
                }
                else if (token == "EFFECTSCALE")
                {
                    output += "DrawSrg::m_predefined.y";
                }
                else if (token == "LOCALTIME")
                {
                    output += "DrawSrg::m_predefined.w";
                }
                else if (token == "PARTICLE_TIME_NORMALIZED")
                {
                    output += "particleTime.x";
                }
                else if (token == "PARTICLE_TIME_SECONDS")
                {
                    output += "particleTime.y";
                }
                else if (token == "UV")
                {
                    if (closing + 1 >= source.size())
                    {
                        error = "$UV$ is not followed by a UV set number";
                        return false;
                    }
                    const char set = source[closing + 1];
                    if (set == '1')
                    {
                        output += "uv1";
                    }
                    else if (set == '2')
                    {
                        output += "uv2";
                    }
                    else
                    {
                        error = std::string("unsupported UV set '") + set + "'";
                        return false;
                    }
                    position = closing + 2;
                    continue;
                }
                else if (token.rfind("TEX_P", 0) == 0)
                {
                    const std::string indexText = token.substr(5);
                    if (indexText.empty() || indexText.find_first_not_of("0123456789") != std::string::npos)
                    {
                        error = "malformed texture slot token $" + token + "$";
                        return false;
                    }
                    const int32_t textureIndex = std::stoi(indexText);
                    if (textureIndex < 0 || static_cast<size_t>(textureIndex) >= document.m_textures.size())
                    {
                        error = "the generic code samples texture slot " + indexText + ", but the material declares " +
                            std::to_string(document.m_textures.size()) + " texture(s)";
                        return false;
                    }

                    const std::string closingToken = "$TEX_S" + indexText + "$";
                    const size_t sampleEnd = source.find(closingToken, closing + 1);
                    if (sampleEnd == std::string::npos)
                    {
                        error = "texture slot " + indexText + " has no matching $TEX_S" + indexText + "$ token";
                        return false;
                    }

                    const std::string uvExpression = source.substr(closing + 1, sampleEnd - closing - 1);
                    std::string translatedUv;
                    if (!TranslateGenericCode(uvExpression, vertexStage, document, translatedUv, usedTextures, usedUniforms, error))
                    {
                        return false;
                    }

                    output += "DrawSrg::m_texture_";
                    output += indexText;
                    output += vertexStage ? ".SampleLevel(DrawSrg::m_sampler_" : ".Sample(DrawSrg::m_sampler_";
                    output += indexText;
                    output += ", ";
                    output += translatedUv;
                    output += vertexStage ? ", 0.0f)" : ")";

                    if (std::find(usedTextures.begin(), usedTextures.end(), textureIndex) == usedTextures.end())
                    {
                        usedTextures.push_back(textureIndex);
                    }
                    position = sampleEnd + closingToken.size();
                    continue;
                }
                else
                {
                    error = "unsupported material code token $" + token + "$";
                    return false;
                }

                position = closing + 1;
            }
            return true;
        }

        const char* WrapAddressMode(int32_t wrap)
        {
            switch (wrap)
            {
            case 1:
                return "Clamp";
            case 2:
                return "Mirror";
            default:
                return "Wrap";
            }
        }

        const char* LitLightingFunctions = R"(
#define lightScale 3.14

float calcD_GGX(float roughness, float dotNH)
{
    float alpha = roughness * roughness;
    float alphaSqr = alpha * alpha;
    float pi = 3.14159;
    float denom = dotNH * dotNH * (alphaSqr - 1.0) + 1.0;
    return (alpha / denom) * (alpha / denom) / pi;
}

float calcF(float F0, float dotLH)
{
    float dotLH5 = pow(1.0 - dotLH, 5.0);
    return F0 + (1.0 - F0) * dotLH5;
}

float calcG_Schlick(float roughness, float dotNV, float dotNL)
{
    float k = (roughness + 1.0) * (roughness + 1.0) / 8.0;
    float gV = dotNV * (1.0 - k) + k;
    float gL = dotNL * (1.0 - k) + k;
    return 1.0 / (gV * gL);
}

float calcLightingGGX(float3 N, float3 V, float3 L, float roughness, float F0)
{
    float3 H = normalize(V + L);
    float dotNL = saturate(dot(N, L));
    float dotLH = saturate(dot(L, H));
    float dotNH = saturate(dot(N, H)) - 0.001;
    float dotNV = saturate(dot(N, V)) + 0.001;
    float D = calcD_GGX(roughness, dotNH);
    float F = calcF(F0, dotLH);
    float G = calcG_Schlick(roughness, dotNV, dotNL);
    return dotNL * D * F * G / 4.0;
}

float3 calcDirectionalLightDiffuseColor(float3 diffuseColor, float3 normal, float3 lightDir, float ao)
{
    float3 color = float3(0.0, 0.0, 0.0);
    float NoL = dot(normal, lightDir);
    color.xyz = DrawSrg::m_lightColor.xyz * lightScale * max(NoL, 0.0) * ao / 3.14;
    color.xyz = color.xyz * diffuseColor.xyz;
    return color;
}
)";

        const char* PredefinedFunctions = R"(
float LinearStep(float s, float e, float v)
{
    return clamp((v - s) / (e - s), 0.0, 1.0);
}

struct Gradient
{
    int colorCount;
    int alphaCount;
    int reserved1;
    int reserved2;
    float4 colors[8];
    float2 alphas[8];
};

float4 SampleGradient(Gradient gradient, float t)
{
    float t_clamp = clamp(t, 0.0, 1.0);
    float3 color = gradient.colors[0].xyz;
    for (int i = 1; i < 8; i++)
    {
        float ratio = LinearStep(gradient.colors[i - 1].w, gradient.colors[i].w, t_clamp);
        color = LERP(color, gradient.colors[i].xyz, ratio);
    }

    float alpha = gradient.alphas[0].x;
    for (int i = 1; i < 8; i++)
    {
        float ratio = LinearStep(gradient.alphas[i - 1].y, gradient.alphas[i].y, t_clamp);
        alpha = LERP(alpha, gradient.alphas[i].x, ratio);
    }
    return float4(color, alpha);
}

Gradient GradientParameter(
    float4 param_v,
    float4 param_c1, float4 param_c2, float4 param_c3, float4 param_c4,
    float4 param_c5, float4 param_c6, float4 param_c7, float4 param_c8,
    float4 param_a1, float4 param_a2, float4 param_a3, float4 param_a4)
{
    Gradient g;
    g.colorCount = int(param_v.x);
    g.alphaCount = int(param_v.y);
    g.reserved1 = int(param_v.z);
    g.reserved2 = int(param_v.w);
    g.colors[0] = param_c1;
    g.colors[1] = param_c2;
    g.colors[2] = param_c3;
    g.colors[3] = param_c4;
    g.colors[4] = param_c5;
    g.colors[5] = param_c6;
    g.colors[6] = param_c7;
    g.colors[7] = param_c8;
    g.alphas[0].xy = param_a1.xy;
    g.alphas[1].xy = param_a1.zw;
    g.alphas[2].xy = param_a2.xy;
    g.alphas[3].xy = param_a2.zw;
    g.alphas[4].xy = param_a3.xy;
    g.alphas[5].xy = param_a3.zw;
    g.alphas[6].xy = param_a4.xy;
    g.alphas[7].xy = param_a4.zw;
    return g;
}

float Rand2(float2 n)
{
    return FRAC(sin(dot(n, float2(12.9898, 78.233))) * 43758.5453123);
}

float SimpleNoise_Block(float2 uv)
{
    int2 uvi = int2(floor(uv));
    float2 uvf = FRAC(uv);
    uvf = uvf * uvf * (3.0 - 2.0 * uvf);
    float x0 = LERP(Rand2(float2(uvi + int2(0, 0))), Rand2(float2(uvi + int2(1, 0))), uvf.x);
    float x1 = LERP(Rand2(float2(uvi + int2(0, 1))), Rand2(float2(uvi + int2(1, 1))), uvf.x);
    return LERP(x0, x1, uvf.y);
}

float SimpleNoise(float2 uv, float scale)
{
    const int iter = 3;
    float ret = 0.0;
    for (int i = 0; i < iter; i++)
    {
        float duration = pow(2.0, float(i));
        float intensity = pow(0.5, float(iter - i));
        ret += SimpleNoise_Block(uv * scale / duration) * intensity;
    }
    return ret;
}

float CellularNoise(float2 uv, float scale)
{
    uv *= scale;
    float2 iuv = floor(uv);
    float2 fuv = FRAC(uv);
    float dist = 5.0;
    for (int y = -1; y <= 1; y++)
    {
        for (int x = -1; x <= 1; x++)
        {
            float2 neighbor = float2(x, y);
            float2 diff = neighbor + Rand2(iuv + neighbor) - fuv;
            dist = min(dist, length(diff));
        }
    }
    return dist;
}

float3 RGBToHSV(float3 rgb)
{
    float4 K = float4(0.0, -1.0 / 3.0, 2.0 / 3.0, -1.0);
    float4 P = LERP(float4(rgb.bg, K.wz), float4(rgb.gb, K.xy), step(rgb.b, rgb.g));
    float4 Q = LERP(float4(P.xyw, rgb.r), float4(rgb.r, P.yzx), step(P.x, rgb.r));
    float D = Q.x - min(Q.w, Q.y);
    float E = 1e-10;
    return float3(abs(Q.z + (Q.w - Q.y) / (6.0 * D + E)), D / (Q.x + E), Q.x);
}

float3 HSVToRGB(float3 hsv)
{
    float4 K = float4(1.0, 2.0 / 3.0, 1.0 / 3.0, 3.0);
    float3 P = abs(FRAC(hsv.xxx + K.xyz) * 6.0 - K.www);
    return hsv.z * LERP(K.xxx, clamp(P - K.xxx, 0.0, 1.0), hsv.y);
}
)";

        const char* LightFunctionsFromSrg = R"(
float3 GetLightDirection()
{
    return DrawSrg::m_lightDirection.xyz;
}

float3 GetLightColor()
{
    return DrawSrg::m_lightColor.xyz;
}

float3 GetLightAmbientColor()
{
    return DrawSrg::m_lightAmbient.xyz;
}
)";

        const char* LightFunctionsZero = R"(
float3 GetLightDirection()
{
    return float3(0.0, 0.0, 0.0);
}

float3 GetLightColor()
{
    return float3(0.0, 0.0, 0.0);
}

float3 GetLightAmbientColor()
{
    return float3(0.0, 0.0, 0.0);
}
)";

        std::string MakeFixedGradientFunction(const GradientSlot& gradient)
        {
            const auto fmt = [](float value)
            {
                char text[32];
                std::snprintf(text, sizeof(text), "%.9g", value);
                std::string result(text);
                if (result.find_first_of(".eE") == std::string::npos)
                {
                    result += ".0";
                }
                return result;
            };

            std::string function;
            function.reserve(1024);
            AppendFormatted(function,
                "Gradient %s()\n{\n    Gradient g;\n"
                "    g.colorCount = %d;\n"
                "    g.alphaCount = %d;\n"
                "    g.reserved1 = 0;\n"
                "    g.reserved2 = 0;\n",
                gradient.m_name.c_str(), gradient.m_colorCount, gradient.m_alphaCount);

            for (int32_t i = 0; i < 8; ++i)
            {
                GradientColorKey key;
                if (gradient.m_colorCount == 0)
                {
                    key.m_color[0] = key.m_color[1] = key.m_color[2] = 1.0f;
                }
                else if (i < gradient.m_colorCount)
                {
                    key = gradient.m_colors[static_cast<size_t>(i)];
                }
                else
                {
                    key = gradient.m_colors[static_cast<size_t>(gradient.m_colorCount - 1)];
                    key.m_position += static_cast<float>(i);
                }
                AppendFormatted(function, "    g.colors[%d] = float4(%s, %s, %s, %s);\n", i,
                    fmt(key.m_color[0] * key.m_intensity).c_str(), fmt(key.m_color[1] * key.m_intensity).c_str(),
                    fmt(key.m_color[2] * key.m_intensity).c_str(), fmt(key.m_position).c_str());
            }
            for (int32_t i = 0; i < 8; ++i)
            {
                GradientAlphaKey key;
                if (gradient.m_alphaCount > 0)
                {
                    if (i < gradient.m_alphaCount)
                    {
                        key = gradient.m_alphas[static_cast<size_t>(i)];
                    }
                    else
                    {
                        key = gradient.m_alphas[static_cast<size_t>(gradient.m_alphaCount - 1)];
                        key.m_position += static_cast<float>(i);
                    }
                }
                AppendFormatted(function, "    g.alphas[%d] = float2(%s, %s);\n", i, fmt(key.m_alpha).c_str(),
                    fmt(key.m_position).c_str());
            }
            function += "    return g;\n}\n";
            return function;
        }
    }

    std::string MakeShaderStem(const std::string& materialStem, uint64_t guid)
    {
        char guidText[24] = {};
        std::snprintf(guidText, sizeof(guidText), "%016llx", static_cast<unsigned long long>(guid));
        return "EffekseerMaterial_" + Sanitize(materialStem) + "_" + guidText;
    }

    std::string MakeShaderSourcePath(const std::string& materialSourcePath, uint64_t guid)
    {
        const size_t lastSeparator = materialSourcePath.find_last_of("/\\");
        const std::string folder =
            lastSeparator == std::string::npos ? std::string() : materialSourcePath.substr(0, lastSeparator + 1);
        std::string fileName =
            lastSeparator == std::string::npos ? materialSourcePath : materialSourcePath.substr(lastSeparator + 1);
        const size_t dot = fileName.find_last_of('.');
        if (dot != std::string::npos)
        {
            fileName.resize(dot);
        }

        return folder + GeneratedShaderFolder + "/" + MakeShaderStem(fileName, guid) + ".shader";
    }

    std::string MakeShaderProductPath(const std::string& materialSourcePath, uint64_t guid)
    {
        std::string path = MakeShaderSourcePath(materialSourcePath, guid);
        if (path.size() >= 7 && path.compare(path.size() - 7, 7, ".shader") == 0)
        {
            path.resize(path.size() - 7);
        }
        return path + ".azshader";
    }

    std::string MakeRefractionShaderStem(const std::string& shaderStem)
    {
        return shaderStem + "_refraction";
    }

    std::string MakeRefractionShaderSourcePath(const std::string& materialSourcePath, uint64_t guid)
    {
        std::string path = MakeShaderSourcePath(materialSourcePath, guid);
        constexpr const char* extension = ".shader";
        if (path.size() >= 7 && path.compare(path.size() - 7, 7, extension) == 0)
        {
            path.resize(path.size() - 7);
        }
        return path + "_refraction" + extension;
    }

    std::string MakeRefractionShaderProductPath(const std::string& materialSourcePath, uint64_t guid)
    {
        std::string path = MakeRefractionShaderSourcePath(materialSourcePath, guid);
        if (path.size() >= 7 && path.compare(path.size() - 7, 7, ".shader") == 0)
        {
            path.resize(path.size() - 7);
        }
        return path + ".azshader";
    }

    bool Document::Load(const uint8_t* data, size_t size, std::string& error)
    {
        if (data == nullptr || size < 8)
        {
            error = "file is too small to be an Effekseer material";
            return false;
        }

        if (std::memcmp(data, "EFKM", 4) == 0)
        {
            return ParseEfkm(data, size, *this, error);
        }
        if (std::memcmp(data, "eMCB", 4) == 0)
        {
            return ParseEmcb(data, size, *this, error);
        }

        error = "unrecognized material header (expected 'EFKM' or 'eMCB')";
        return false;
    }

    bool Document::LoadFile(const std::string& path, std::string& error)
    {
        std::ifstream stream(path, std::ios::binary);
        if (!stream)
        {
            error = "could not open '" + path + "'";
            return false;
        }
        stream.seekg(0, std::ios::end);
        const std::streamoff length = stream.tellg();
        stream.seekg(0, std::ios::beg);
        if (length <= 0)
        {
            error = "'" + path + "' is empty";
            return false;
        }
        std::vector<uint8_t> bytes(static_cast<size_t>(length));
        if (!stream.read(reinterpret_cast<char*>(bytes.data()), length))
        {
            error = "could not read '" + path + "'";
            return false;
        }
        return Load(bytes.data(), bytes.size(), error);
    }

    bool Document::IsSupportedByGenerator(std::string& reason) const
    {
        if (m_genericCode.empty())
        {
            reason = "the material has no generated node code";
            return false;
        }

        const auto validateGradients =
            [](const std::vector<GradientSlot>& gradients, const char* kind, std::string& reason) -> bool
        {
            for (size_t i = 0; i < gradients.size(); ++i)
            {
                const GradientSlot& gradient = gradients[i];
                if (!IsValidHlslIdentifier(gradient.m_name))
                {
                    reason = std::string(kind) + " gradient name '" + gradient.m_name +
                        "' is not a valid HLSL identifier";
                    return false;
                }
                const int32_t keyCapacity = static_cast<int32_t>(gradient.m_colors.size());
                if (gradient.m_colorCount < 0 || gradient.m_colorCount > keyCapacity ||
                    gradient.m_alphaCount < 0 || gradient.m_alphaCount > keyCapacity)
                {
                    reason = std::string(kind) + " gradient '" + gradient.m_name +
                        "' declares a key count outside 0.." + std::to_string(keyCapacity);
                    return false;
                }
                for (size_t j = i + 1; j < gradients.size(); ++j)
                {
                    if (gradients[j].m_name == gradient.m_name)
                    {
                        reason =
                            std::string(kind) + " gradient name '" + gradient.m_name + "' is declared more than once";
                        return false;
                    }
                }
            }
            return true;
        };
        if (!validateGradients(m_gradients, "dynamic", reason) ||
            !validateGradients(m_fixedGradients, "fixed", reason))
        {
            return false;
        }
        return true;
    }

    bool GenerateShader(const Document& document, const std::string& shaderStem, GeneratedShader& out, std::string& error)
    {
        std::string reason;
        if (!document.IsSupportedByGenerator(reason))
        {
            error = reason;
            return false;
        }

        std::vector<int32_t> usedTextures;
        std::vector<std::string> usedUniforms;
        std::string vertexCode;
        std::string pixelCode;
        if (!TranslateGenericCode(document.m_genericCode, true, document, vertexCode, usedTextures, usedUniforms, error))
        {
            error = "vertex stage: " + error;
            return false;
        }
        if (!TranslateGenericCode(document.m_genericCode, false, document, pixelCode, usedTextures, usedUniforms, error))
        {
            error = "pixel stage: " + error;
            return false;
        }

        const bool lit = document.m_shadingModel == 0;

        const auto emitUniformAndTextureSlots = [&](std::ostringstream& stream)
        {
            for (const std::string& uniform : usedUniforms)
            {
                stream << "    float4 " << uniform << ";\n";
            }
            for (const GradientSlot& gradient : document.m_gradients)
            {
                for (int32_t slot = 0; slot < 13; ++slot)
                {
                    stream << "    float4 " << gradient.m_name << "_" << slot << ";\n";
                }
            }
            for (int32_t textureIndex : usedTextures)
            {
                const TextureSlot& texture = document.m_textures[static_cast<size_t>(textureIndex)];
                stream << "    Texture2D m_texture_" << textureIndex << ";\n"
                       << "    Sampler m_sampler_" << textureIndex << "\n"
                       << "    {\n"
                       << "        MinFilter = Linear;\n"
                       << "        MagFilter = Linear;\n"
                       << "        MipFilter = Linear;\n"
                       << "        AddressU = " << WrapAddressMode(texture.m_wrap) << ";\n"
                       << "        AddressV = " << WrapAddressMode(texture.m_wrap) << ";\n"
                       << "        AddressW = " << WrapAddressMode(texture.m_wrap) << ";\n"
                       << "    };\n";
            }
        };

        const auto emitVertexStage = [&](std::ostringstream& stream, bool withPosP, bool simpleVertex)
        {
            stream << "struct VSInput\n"
                   << "{\n"
                   << "    float3 m_position : POSITION;\n"
                   << "    float4 m_color : COLOR0;\n"
                   << "    float4 m_normal : NORMAL;\n"
                   << "    float4 m_tangent : TANGENT;\n"
                   << "    float2 m_uv1 : TEXCOORD0;\n"
                   << "    float2 m_uv2 : TEXCOORD1;\n"
                   << "    float2 m_particleTime : TEXCOORD2;\n"
                   << "    float4 m_customData1 : TEXCOORD3;\n"
                   << "    float4 m_customData2 : TEXCOORD4;\n"
                   << "};\n"
                   << "\n"
                   << "struct VSOutput\n"
                   << "{\n"
                   << "    float4 m_position : SV_Position;\n"
                   << "    float3 m_worldPos : TEXCOORD0;\n"
                   << "    float4 m_color : COLOR0;\n"
                   << "    float4 m_normal : NORMAL;\n"
                   << "    float4 m_tangent : TANGENT;\n"
                   << "    float2 m_uv1 : TEXCOORD1;\n"
                   << "    float2 m_uv2 : TEXCOORD2;\n"
                   << "    float2 m_particleTime : TEXCOORD3;\n"
                   << "    float4 m_customData1 : TEXCOORD4;\n"
                   << "    float4 m_customData2 : TEXCOORD5;\n";
            if (withPosP)
            {
                stream << "    float4 m_posP : TEXCOORD6;\n";
            }
            stream << "};\n"
                   << "\n"
                   << "struct PSOutput\n"
                   << "{\n"
                   << "    float4 m_color : SV_Target0;\n"
                   << "};\n"
                   << "\n"
                   << "VSOutput MainVS(VSInput input)\n"
                   << "{\n"
                   << "    float3 worldPos = input.m_position;\n"
                   << "    float3 worldNormal = (input.m_normal.xyz - 0.5f) * 2.0f;\n"
                   << "    float3 worldTangent = (input.m_tangent.xyz - 0.5f) * 2.0f;\n"
                   << "    float tangentHandedness = input.m_tangent.w * 2.0f - 1.0f;\n"
                   << "    float3 worldBinormal = cross(worldNormal, worldTangent) * tangentHandedness;\n"
                   << "    float3 objectScale = float3(1.0f, 1.0f, 1.0f);\n"
                   << "    float3 pixelNormalDir = worldNormal;\n"
                   << "    float4 vcolor = input.m_color;\n"
                   << "    float2 uv1 = input.m_uv1;\n"
                   << "    float2 uv2 = input.m_uv2;\n"
                   << "    float2 particleTime = input.m_particleTime;\n"
                   << "    float4 customData1 = input.m_customData1;\n"
                   << "    float4 customData2 = input.m_customData2;\n"
                   << "    float4 cameraPosition = DrawSrg::m_cameraPosition;\n"
                   << "\n";
            if (!simpleVertex)
            {
                stream << vertexCode << "\n"
                       << "\n"
                       << "    worldPos = worldPos + worldPositionOffset;\n"
                       << "\n";
            }
            stream
                   << "    VSOutput output;\n"
                   << "    output.m_position = mul(DrawSrg::m_worldToClip, float4(worldPos, 1.0f));\n"
                   << "    output.m_worldPos = worldPos;\n"
                   << "    output.m_color = input.m_color;\n"
                   << "    output.m_normal = input.m_normal;\n"
                   << "    output.m_tangent = input.m_tangent;\n"
                   << "    output.m_uv1 = input.m_uv1;\n"
                   << "    output.m_uv2 = input.m_uv2;\n"
                   << "    output.m_particleTime = input.m_particleTime;\n"
                   << "    output.m_customData1 = input.m_customData1;\n"
                   << "    output.m_customData2 = input.m_customData2;\n";
            if (withPosP)
            {
                stream << "    output.m_posP = output.m_position;\n";
            }
            stream << "    return output;\n"
                   << "}\n"
                   << "\n";
        };

        std::ostringstream azsl;
        azsl << "// Generated by the Effekseer gem's material shader generator. Do not edit.\n"
             << "// Material GUID: " << document.m_guid << ", shading model: " << (lit ? "lit" : "unlit") << "\n"
             << "\n"
             << "#include <Atom/Features/SrgSemantics.azsli>\n"
             << "\n"
             << "#define FRAC frac\n"
             << "#define LERP lerp\n"
             << "#define MOD fmod\n"
             << "\n"
             << "ShaderResourceGroup DrawSrg : SRG_PerDraw\n"
             << "{\n"
             << "    row_major float4x4 m_worldToClip;\n"
             << "    float4 m_uvInversed;\n"
             << "    float4 m_predefined;\n"
             << "    float4 m_cameraPosition;\n"
             << "    float4 m_lightDirection;\n"
             << "    float4 m_lightColor;\n"
             << "    float4 m_lightAmbient;\n";

        emitUniformAndTextureSlots(azsl);

        azsl << "};\n"
             << "\n";
        azsl << PredefinedFunctions << "\n";
        for (const GradientSlot& gradient : document.m_fixedGradients)
        {
            azsl << MakeFixedGradientFunction(gradient) << "\n";
        }
        azsl << LightFunctionsFromSrg << "\n";

        emitVertexStage(azsl, false, document.m_isSimpleVertex);

        if (lit)
        {
            azsl << LitLightingFunctions << "\n";
        }

        azsl << "PSOutput MainPS(VSOutput input)\n"
             << "{\n"
             << "    float3 worldPos = input.m_worldPos;\n"
             << "    float3 worldNormal = (input.m_normal.xyz - 0.5f) * 2.0f;\n"
             << "    float3 worldTangent = (input.m_tangent.xyz - 0.5f) * 2.0f;\n"
             << "    float tangentHandedness = input.m_tangent.w * 2.0f - 1.0f;\n"
             << "    float3 worldBinormal = cross(worldNormal, worldTangent) * tangentHandedness;\n"
             << "    float3 objectScale = float3(1.0f, 1.0f, 1.0f);\n"
             << "    float3 pixelNormalDir = worldNormal;\n"
             << "    float4 vcolor = input.m_color;\n"
             << "    float2 uv1 = input.m_uv1;\n"
             << "    float2 uv2 = input.m_uv2;\n"
             << "    float2 particleTime = input.m_particleTime;\n"
             << "    float4 customData1 = input.m_customData1;\n"
             << "    float4 customData2 = input.m_customData2;\n"
             << "    float4 cameraPosition = DrawSrg::m_cameraPosition;\n"
             << "\n"
             << pixelCode << "\n"
             << "\n"
             << "    if (opacityMask <= 0.0f)\n"
             << "    {\n"
             << "        discard;\n"
             << "    }\n"
             << "    if (opacity <= 0.0f)\n"
             << "    {\n"
             << "        discard;\n"
             << "    }\n"
             << "\n";

        if (lit)
        {
            azsl << "    float3 viewDir = normalize(DrawSrg::m_cameraPosition.xyz - worldPos);\n"
                 << "    float3 lightDirection = normalize(DrawSrg::m_lightDirection.xyz);\n"
                 << "    float3 diffuse = calcDirectionalLightDiffuseColor(baseColor, pixelNormalDir, lightDirection, ambientOcclusion);\n"
                 << "    float3 specular = DrawSrg::m_lightColor.xyz * lightScale * calcLightingGGX(pixelNormalDir, viewDir, lightDirection, roughness, 0.9);\n"
                 << "    float3 shaded = metallic * specular + (1.0 - metallic) * diffuse + baseColor * DrawSrg::m_lightAmbient.xyz * ambientOcclusion + emissive;\n"
                 << "    float4 color = float4(shaded, opacity);\n";
        }
        else
        {
            azsl << "    float4 color = float4(emissive, opacity);\n";
        }

        azsl << "\n"
             << "    PSOutput output;\n"
             << "    output.m_color = color;\n"
             << "    return output;\n"
             << "}\n";

        out.m_azsl = azsl.str();
        out.m_stem = shaderStem;
        out.m_shaderJson = "{\n"
            "    \"Source\": \"" + shaderStem + ".azsl\",\n"
            "\n"
            "    \"DepthStencilState\": {\n"
            "        \"Depth\": {\n"
            "            \"Enable\": true,\n"
            "            \"WriteMask\": \"All\",\n"
            "            \"CompareFunc\": \"GreaterEqual\"\n"
            "        }\n"
            "    },\n"
            "\n"
            "    \"RasterState\": {\n"
            "        \"CullMode\": \"None\",\n"
            "        \"DepthClipEnable\": true\n"
            "    },\n"
            "\n"
            "    \"GlobalTargetBlendState\": {\n"
            "        \"Enable\": true,\n"
            "        \"BlendSource\": \"AlphaSource\",\n"
            "        \"BlendDest\": \"AlphaSourceInverse\",\n"
            "        \"BlendOp\": \"Add\"\n"
            "    },\n"
            "\n"
            "    \"DrawList\": \"effekseer\",\n"
            "\n"
            "    \"ProgramSettings\":\n"
            "    {\n"
            "        \"EntryPoints\":\n"
            "        [\n"
            "            {\n"
            "                \"name\": \"MainVS\",\n"
            "                \"type\": \"Vertex\"\n"
            "            },\n"
            "            {\n"
            "                \"name\": \"MainPS\",\n"
            "                \"type\": \"Fragment\"\n"
            "            }\n"
            "        ]\n"
            "    }\n"
            "}\n";

        if (document.m_hasRefraction)
        {
            out.m_refractionStem = MakeRefractionShaderStem(shaderStem);

            std::ostringstream refraction;
            refraction << "// Generated by the Effekseer gem's material shader generator. Do not edit.\n"
                       << "// Material GUID: " << document.m_guid << ", shading model: " << (lit ? "lit" : "unlit")
                       << ", refraction pass\n"
                       << "// Writes the background sampled through the material's distortion; the standard\n"
                       << "// variant of this shader draws the material's own colour on top.\n"
                       << "\n"
                       << "#include <Atom/Features/SrgSemantics.azsli>\n"
                       << "\n"
                       << "#define FRAC frac\n"
                       << "#define LERP lerp\n"
                       << "#define MOD fmod\n"
                       << "\n"
                       << "ShaderResourceGroup DrawSrg : SRG_PerDraw\n"
                       << "{\n"
                       << "    row_major float4x4 m_worldToClip;\n"
                       << "    row_major float4x4 m_cameraToView;\n"
                       << "    float4 m_uvInversed;\n"
                       << "    float4 m_predefined;\n"
                       << "    float4 m_cameraPosition;\n";

            emitUniformAndTextureSlots(refraction);

            refraction << "    Texture2D m_background;\n"
                       << "    Sampler m_backgroundSampler\n"
                       << "    {\n"
                       << "        MinFilter = Linear;\n"
                       << "        MagFilter = Linear;\n"
                       << "        MipFilter = Linear;\n"
                       << "        AddressU = Clamp;\n"
                       << "        AddressV = Clamp;\n"
                       << "        AddressW = Clamp;\n"
                       << "    };\n"
                       << "};\n"
                       << "\n";
            refraction << PredefinedFunctions << "\n";
            for (const GradientSlot& gradient : document.m_fixedGradients)
            {
                refraction << MakeFixedGradientFunction(gradient) << "\n";
            }
            refraction << LightFunctionsZero << "\n";

            emitVertexStage(refraction, true, document.m_isSimpleVertex);

            refraction << "PSOutput MainPS(VSOutput input)\n"
                       << "{\n"
                       << "    float3 worldPos = input.m_worldPos;\n"
                       << "    float3 worldNormal = (input.m_normal.xyz - 0.5f) * 2.0f;\n"
                       << "    float3 worldTangent = (input.m_tangent.xyz - 0.5f) * 2.0f;\n"
                       << "    float tangentHandedness = input.m_tangent.w * 2.0f - 1.0f;\n"
                       << "    float3 worldBinormal = cross(worldNormal, worldTangent) * tangentHandedness;\n"
                       << "    float3 objectScale = float3(1.0f, 1.0f, 1.0f);\n"
                       << "    float3 pixelNormalDir = worldNormal;\n"
                       << "    float4 vcolor = input.m_color;\n"
                       << "    float2 uv1 = input.m_uv1;\n"
                       << "    float2 uv2 = input.m_uv2;\n"
                       << "    float2 particleTime = input.m_particleTime;\n"
                       << "    float4 customData1 = input.m_customData1;\n"
                       << "    float4 customData2 = input.m_customData2;\n"
                       << "    float4 cameraPosition = DrawSrg::m_cameraPosition;\n"
                       << "    float2 screenUV = input.m_posP.xy / input.m_posP.w;\n"
                       << "    float meshZ = input.m_posP.z / input.m_posP.w;\n"
                       << "    screenUV.xy = float2(screenUV.x + 1.0, 1.0 - screenUV.y) * 0.5f;\n"
                       << "\n"
                       << pixelCode << "\n"
                       << "\n"
                       << "    if (opacityMask <= 0.0f)\n"
                       << "    {\n"
                       << "        discard;\n"
                       << "    }\n"
                       << "    if (opacity <= 0.0f)\n"
                       << "    {\n"
                       << "        discard;\n"
                       << "    }\n"
                       << "\n"
                       << "    float airRefraction = 1.0f;\n"
                       << "    float3 dir = mul((float3x3)DrawSrg::m_cameraToView, pixelNormalDir);\n"
                       << "    dir.y = -dir.y;\n"
                       << "    float2 distortUV = dir.xy * (refraction - airRefraction);\n"
                       << "    distortUV += screenUV;\n"
                       << "    distortUV.y = DrawSrg::m_uvInversed.z + DrawSrg::m_uvInversed.w * distortUV.y;\n"
                       << "    float4 color = DrawSrg::m_background.Sample(DrawSrg::m_backgroundSampler, distortUV);\n"
                       << "\n"
                       << "    PSOutput output;\n"
                       << "    output.m_color = color;\n"
                       << "    return output;\n"
                       << "}\n";

            out.m_refractionAzsl = refraction.str();
            out.m_refractionShaderJson = "{\n"
                "    \"Source\": \"" + out.m_refractionStem + ".azsl\",\n"
                "\n"
                "    \"DepthStencilState\": {\n"
                "        \"Depth\": {\n"
                "            \"Enable\": true,\n"
                "            \"WriteMask\": \"All\",\n"
                "            \"CompareFunc\": \"GreaterEqual\"\n"
                "        }\n"
                "    },\n"
                "\n"
                "    \"RasterState\": {\n"
                "        \"CullMode\": \"None\",\n"
                "        \"DepthClipEnable\": true\n"
                "    },\n"
                "\n"
                "    \"GlobalTargetBlendState\": {\n"
                "        \"Enable\": true,\n"
                "        \"BlendSource\": \"AlphaSource\",\n"
                "        \"BlendDest\": \"AlphaSourceInverse\",\n"
                "        \"BlendOp\": \"Add\"\n"
                "    },\n"
                "\n"
                "    \"DrawList\": \"effekseer\",\n"
                "\n"
                "    \"ProgramSettings\":\n"
                "    {\n"
                "        \"EntryPoints\":\n"
                "        [\n"
                "            {\n"
                "                \"name\": \"MainVS\",\n"
                "                \"type\": \"Vertex\"\n"
                "            },\n"
                "            {\n"
                "                \"name\": \"MainPS\",\n"
                "                \"type\": \"Fragment\"\n"
                "            }\n"
                "        ]\n"
                "    }\n"
                "}\n";
        }

        return true;
    }
}
