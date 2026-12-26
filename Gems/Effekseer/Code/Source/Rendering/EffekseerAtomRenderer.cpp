/*
 * Copyright (c) Contributors to the Open 3D Engine Project.
 * For complete copyright and license terms please see the LICENSE at the root of this distribution.
 *
 * SPDX-License-Identifier: Apache-2.0 OR MIT
 *
 */

#include <Rendering/EffekseerAtomRenderer.h>

#include <Rendering/EffekseerGpuParticles.h>
#include <Rendering/EffekseerModelRenderer.h>
#include <Runtime/EffekseerPlaybackTime.h>

#include <EffekseerInternal.h>

#include <Atom/RHI.Reflect/SamplerState.h>
#include <Atom/RPI.Public/Image/ImageSystemInterface.h>
#include <Atom/RPI.Reflect/Image/Image.h>

#include <EffekseerRendererCommon/EffekseerRenderer.ModelRendererBase.h>
#include <EffekseerRendererCommon/EffekseerRenderer.RibbonRendererBase.h>
#include <EffekseerRendererCommon/EffekseerRenderer.RingRendererBase.h>
#include <EffekseerRendererCommon/EffekseerRenderer.SpriteRendererBase.h>
#include <EffekseerRendererCommon/EffekseerRenderer.TrackRendererBase.h>

#include <AzCore/Debug/Trace.h>

#include <cstring>

namespace EffekseerGem::Rendering
{
    namespace
    {
        AZ::RHI::AddressMode ToAddressMode(Effekseer::TextureWrapType wrap)
        {
            switch (wrap)
            {
            case Effekseer::TextureWrapType::Repeat:
                return AZ::RHI::AddressMode::Wrap;
            case Effekseer::TextureWrapType::Mirror:
                return AZ::RHI::AddressMode::Mirror;
            case Effekseer::TextureWrapType::Clamp:
            default:
                return AZ::RHI::AddressMode::Clamp;
            }
        }

        AZ::RHI::SamplerState MakeSamplerState(Effekseer::TextureFilterType filter, Effekseer::TextureWrapType wrap)
        {
            const AZ::RHI::FilterMode mode = filter == Effekseer::TextureFilterType::Nearest
                ? AZ::RHI::FilterMode::Point
                : AZ::RHI::FilterMode::Linear;

            AZ::RHI::SamplerState samplerState;
            samplerState.m_filterMin = mode;
            samplerState.m_filterMag = mode;
            samplerState.m_filterMip = mode;
            samplerState.m_addressU = ToAddressMode(wrap);
            samplerState.m_addressV = ToAddressMode(wrap);
            samplerState.m_addressW = ToAddressMode(wrap);
            return samplerState;
        }

        AZ::RHI::TargetBlendState MakeBlendState(Effekseer::AlphaBlendType blend)
        {
            AZ::RHI::TargetBlendState state;
            state.m_writeMask = static_cast<uint32_t>(AZ::RHI::WriteChannelMask::ColorWriteMaskAll);
            state.m_enable = 1;
            state.m_blendOp = AZ::RHI::BlendOp::Add;
            state.m_blendAlphaOp = AZ::RHI::BlendOp::Add;
            state.m_blendSource = AZ::RHI::BlendFactor::One;
            state.m_blendDest = AZ::RHI::BlendFactor::Zero;
            state.m_blendAlphaSource = AZ::RHI::BlendFactor::One;
            state.m_blendAlphaDest = AZ::RHI::BlendFactor::Zero;

            switch (blend)
            {
            case Effekseer::AlphaBlendType::Opacity:
                state.m_enable = 0;
                break;
            case Effekseer::AlphaBlendType::Blend:
                state.m_blendSource = AZ::RHI::BlendFactor::AlphaSource;
                state.m_blendDest = AZ::RHI::BlendFactor::AlphaSourceInverse;
                state.m_blendAlphaSource = AZ::RHI::BlendFactor::One;
                state.m_blendAlphaDest = AZ::RHI::BlendFactor::AlphaSourceInverse;
                break;
            case Effekseer::AlphaBlendType::Add:
                state.m_blendSource = AZ::RHI::BlendFactor::AlphaSource;
                state.m_blendDest = AZ::RHI::BlendFactor::One;
                state.m_blendAlphaSource = AZ::RHI::BlendFactor::Zero;
                state.m_blendAlphaDest = AZ::RHI::BlendFactor::One;
                break;
            case Effekseer::AlphaBlendType::Sub:
                state.m_blendSource = AZ::RHI::BlendFactor::AlphaSource;
                state.m_blendDest = AZ::RHI::BlendFactor::One;
                state.m_blendOp = AZ::RHI::BlendOp::SubtractReverse;
                state.m_blendAlphaSource = AZ::RHI::BlendFactor::Zero;
                state.m_blendAlphaDest = AZ::RHI::BlendFactor::One;
                break;
            case Effekseer::AlphaBlendType::Mul:
                state.m_blendSource = AZ::RHI::BlendFactor::Zero;
                state.m_blendDest = AZ::RHI::BlendFactor::ColorSource;
                state.m_blendAlphaSource = AZ::RHI::BlendFactor::Zero;
                state.m_blendAlphaDest = AZ::RHI::BlendFactor::One;
                break;
            default:
                break;
            }

            return state;
        }

        AZ::RHI::CullMode ToCullMode(Effekseer::CullingType culling)
        {
            switch (culling)
            {
            case Effekseer::CullingType::Front:
                return AZ::RHI::CullMode::Front;
            case Effekseer::CullingType::Back:
                return AZ::RHI::CullMode::Back;
            case Effekseer::CullingType::Double:
            default:
                return AZ::RHI::CullMode::None;
            }
        }

        void StoreNormal(AtomParticleVertex& vertex, const EffekseerRenderer::VertexColor& packed)
        {
            vertex.m_normal[0] = packed.R;
            vertex.m_normal[1] = packed.G;
            vertex.m_normal[2] = packed.B;
            vertex.m_normal[3] = 255;
        }

        void StoreTangent(AtomParticleVertex& vertex, const EffekseerRenderer::VertexColor& packed)
        {
            vertex.m_tangent[0] = packed.R;
            vertex.m_tangent[1] = packed.G;
            vertex.m_tangent[2] = packed.B;
            vertex.m_tangent[3] = packed.A;
        }

        void StoreDefaultNormal(AtomParticleVertex& vertex)
        {
            vertex.m_normal[0] = 128;
            vertex.m_normal[1] = 128;
            vertex.m_normal[2] = 255;
            vertex.m_normal[3] = 255;
        }

        void StoreColor(AtomParticleVertex& vertex, const EffekseerRenderer::VertexColor& color)
        {
            vertex.m_color[0] = color.R;
            vertex.m_color[1] = color.G;
            vertex.m_color[2] = color.B;
            vertex.m_color[3] = color.A;
        }

        AZ::Matrix4x4 ToO3DEMatrix(const Effekseer::Matrix44& matrix)
        {
            AZ::Matrix4x4 result;
            for (int row = 0; row < 4; ++row)
            {
                result.SetRow(row, AZ::Vector4(
                    matrix.Values[0][row],
                    matrix.Values[1][row],
                    matrix.Values[2][row],
                    matrix.Values[3][row]));
            }
            return result;
        }

        template <typename VertexConstantBufferType>
        void StoreModelConstants(const void* buffer, AtomModelDrawUniforms& outUniforms)
        {
            const auto* constants = static_cast<const VertexConstantBufferType*>(buffer);
            outUniforms.m_cameraProjection = constants->CameraMatrix;
            outUniforms.m_modelToWorld = constants->ModelMatrix[0];
            memcpy(outUniforms.m_color, constants->ModelColor[0], sizeof(outUniforms.m_color));
            memcpy(outUniforms.m_uvRect, constants->ModelUV[0], sizeof(outUniforms.m_uvRect));
            memcpy(outUniforms.m_lightDirection, constants->LightDirection, sizeof(outUniforms.m_lightDirection));
            memcpy(outUniforms.m_lightColor, constants->LightColor, sizeof(outUniforms.m_lightColor));
            memcpy(outUniforms.m_lightAmbient, constants->LightAmbientColor, sizeof(outUniforms.m_lightAmbient));
        }

        void UpdateMirror(AZStd::vector<AZ::u8>& mirror, const void* src, int32_t size, int32_t offset)
        {
            if (src == nullptr || size <= 0 || offset < 0)
            {
                return;
            }

            const size_t end = static_cast<size_t>(offset) + static_cast<size_t>(size);
            if (mirror.size() < end)
            {
                mirror.resize(end, 0);
            }
            memcpy(mirror.data() + offset, src, static_cast<size_t>(size));
        }

        void BuildQuadIndices(AZStd::vector<AZ::u32>& indices, int32_t spriteCount, bool wireframe)
        {
            indices.resize(static_cast<size_t>(spriteCount) * (wireframe ? 8 : 6));
            for (int32_t i = 0; i < spriteCount; ++i)
            {
                const AZ::u32 base = static_cast<AZ::u32>(i * 4);
                if (wireframe)
                {
                    indices[i * 8 + 0] = base + 0;
                    indices[i * 8 + 1] = base + 1;
                    indices[i * 8 + 2] = base + 2;
                    indices[i * 8 + 3] = base + 3;
                    indices[i * 8 + 4] = base + 0;
                    indices[i * 8 + 5] = base + 2;
                    indices[i * 8 + 6] = base + 1;
                    indices[i * 8 + 7] = base + 3;
                }
                else
                {
                    indices[i * 6 + 0] = base + 3;
                    indices[i * 6 + 1] = base + 1;
                    indices[i * 6 + 2] = base + 0;
                    indices[i * 6 + 3] = base + 3;
                    indices[i * 6 + 4] = base + 0;
                    indices[i * 6 + 5] = base + 2;
                }
            }
        }

        void CopyToConstantBuffer(void* dst, int32_t dstSize, const void* data, int32_t size, int32_t dstOffset)
        {
            if (dst == nullptr || data == nullptr || size <= 0 || dstOffset < 0 || dstOffset + size > dstSize)
            {
                return;
            }
            memcpy(static_cast<AZ::u8*>(dst) + dstOffset, data, static_cast<size_t>(size));
        }

        bool VertexBufferCovers(
            const Effekseer::Backend::VertexBufferRef& buffer, int32_t stride, int32_t vertexCount, int32_t vertexOffset)
        {
            const auto* data = static_cast<const AtomVertexBuffer*>(buffer.Get());
            if (data != nullptr && data->GetSize() >= (vertexOffset + vertexCount) * stride)
            {
                return true;
            }

            AZ_WarningOnce(LogWindow, false,
                "Effekseer draw requested %d vertices at offset %d but the vertex buffer only holds %d bytes. "
                "The batch is skipped.",
                vertexCount, vertexOffset, data != nullptr ? data->GetSize() : 0);
            return false;
        }

        void DumpSrgLayoutInputs(const AZ::RHI::ShaderResourceGroupLayout* layout)
        {
            if (layout == nullptr)
            {
                return;
            }
            for (const AZ::RHI::ShaderInputConstantDescriptor& input : layout->GetShaderInputListForConstants())
            {
                AZ_Error(LogWindow, false, "  constant: %s", input.m_name.GetCStr());
            }
            for (const AZ::RHI::ShaderInputImageDescriptor& input : layout->GetShaderInputListForImages())
            {
                AZ_Error(LogWindow, false, "  image: %s", input.m_name.GetCStr());
            }
            for (const AZ::RHI::ShaderInputSamplerDescriptor& input : layout->GetShaderInputListForSamplers())
            {
                AZ_Error(LogWindow, false, "  sampler: %s", input.m_name.GetCStr());
            }
        }
    }

    AZ::Matrix4x4 ComposeModelWorldToClip(
        const Effekseer::Matrix44& cameraProjection, const Effekseer::Matrix44& modelToWorld)
    {
        return ToO3DEMatrix(cameraProjection) * ToO3DEMatrix(modelToWorld);
    }

    AtomTexture::AtomTexture(AZ::Data::Instance<AZ::RPI::Image> image, const AZ::RHI::ImageView* imageView)
        : m_image(AZStd::move(image))
        , m_imageView(imageView)
    {
        param_.Format = Effekseer::Backend::TextureFormatType::R8G8B8A8_UNORM;
        param_.Size = { 1, 1, 1 };
        param_.MipLevelCount = 1;
    }

    const AZ::RHI::ImageView* AtomTexture::GetImageView() const
    {
        return m_imageView;
    }

    AtomVertexBuffer::AtomVertexBuffer(int32_t size, const void* initialData)
    {
        if (size > 0)
        {
            m_data.resize(static_cast<size_t>(size), 0);
            if (initialData != nullptr)
            {
                memcpy(m_data.data(), initialData, static_cast<size_t>(size));
            }
        }
    }

    void AtomVertexBuffer::UpdateData(const void* src, int32_t size, int32_t offset)
    {
        UpdateMirror(m_data, src, size, offset);
    }

    const AZ::u8* AtomVertexBuffer::GetData() const
    {
        return m_data.data();
    }

    int32_t AtomVertexBuffer::GetSize() const
    {
        return static_cast<int32_t>(m_data.size());
    }

    AtomIndexBuffer::AtomIndexBuffer(int32_t elementCount, const void* initialData, Effekseer::Backend::IndexBufferStrideType stride)
    {
        strideType_ = stride;
        elementCount_ = elementCount;

        const size_t strideBytes = stride == Effekseer::Backend::IndexBufferStrideType::Stride2 ? 2 : 4;
        if (elementCount > 0)
        {
            m_data.resize(static_cast<size_t>(elementCount) * strideBytes, 0);
            if (initialData != nullptr)
            {
                memcpy(m_data.data(), initialData, m_data.size());
            }
        }
    }

    void AtomIndexBuffer::UpdateData(const void* src, int32_t size, int32_t offset)
    {
        UpdateMirror(m_data, src, size, offset);
    }

    const AZ::u8* AtomIndexBuffer::GetData() const
    {
        return m_data.data();
    }

    int32_t AtomIndexBuffer::GetSize() const
    {
        return static_cast<int32_t>(m_data.size());
    }

    Effekseer::Backend::VertexBufferRef AtomGraphicsDevice::CreateVertexBuffer(int32_t size, const void* initialData, bool)
    {
        return Effekseer::Backend::VertexBufferRef(aznew AtomVertexBuffer(size, initialData));
    }

    Effekseer::Backend::IndexBufferRef AtomGraphicsDevice::CreateIndexBuffer(
        int32_t elementCount, const void* initialData, Effekseer::Backend::IndexBufferStrideType stride)
    {
        return Effekseer::Backend::IndexBufferRef(aznew AtomIndexBuffer(elementCount, initialData, stride));
    }

    bool AtomGraphicsDevice::UpdateVertexBuffer(Effekseer::Backend::VertexBufferRef& buffer, int32_t size, int32_t offset, const void* data)
    {
        if (buffer == nullptr)
        {
            return false;
        }

        auto* atomBuffer = static_cast<AtomVertexBuffer*>(buffer.Get());
        atomBuffer->UpdateData(data, size, offset);
        return true;
    }

    bool AtomGraphicsDevice::UpdateIndexBuffer(Effekseer::Backend::IndexBufferRef& buffer, int32_t size, int32_t offset, const void* data)
    {
        if (buffer == nullptr)
        {
            return false;
        }

        auto* atomBuffer = static_cast<AtomIndexBuffer*>(buffer.Get());
        atomBuffer->UpdateData(data, size, offset);
        return true;
    }

    std::string AtomGraphicsDevice::GetDeviceName() const
    {
        return "O3DE Atom RHI";
    }

    AtomGraphicsDevice::AtomGraphicsDevice()
        : m_gpuParticles(AZStd::make_unique<GpuParticleBackend>())
    {
    }

    AtomGraphicsDevice::~AtomGraphicsDevice() = default;

    Effekseer::Backend::UniformBufferRef AtomGraphicsDevice::CreateUniformBuffer(int32_t size, const void* initialData)
    {
        return m_gpuParticles->CreateUniformBuffer(size, initialData);
    }

    bool AtomGraphicsDevice::UpdateUniformBuffer(
        Effekseer::Backend::UniformBufferRef& buffer, int32_t size, int32_t offset, const void* data)
    {
        return m_gpuParticles->UpdateUniformBuffer(buffer, size, offset, data);
    }

    Effekseer::Backend::StorageBufferRef AtomGraphicsDevice::CreateStorageBuffer(
        int32_t elementCount, int32_t elementSize, const void* initialData, Effekseer::Backend::StorageBufferUsage usage)
    {
        return m_gpuParticles->CreateStorageBuffer(elementCount, elementSize, initialData, usage);
    }

    Effekseer::Backend::TextureRef AtomGraphicsDevice::CreateTexture(
        const Effekseer::Backend::TextureParameter& param, const Effekseer::CustomVector<uint8_t>& initialData)
    {
        return m_gpuParticles->CreateTexture(param, initialData);
    }

    Effekseer::Backend::VertexLayoutRef AtomGraphicsDevice::CreateVertexLayout(
        const Effekseer::Backend::VertexLayoutElement* elements, int32_t elementCount)
    {
        return m_gpuParticles->CreateVertexLayout(elements, elementCount);
    }

    Effekseer::Backend::PipelineStateRef AtomGraphicsDevice::CreatePipelineState(const Effekseer::Backend::PipelineStateParameter& param)
    {
        return m_gpuParticles->CreatePipelineState(param);
    }

    void AtomGraphicsDevice::Dispatch(const Effekseer::Backend::DispatchParameter& param)
    {
        m_gpuParticles->Dispatch(param);
    }

    void AtomGraphicsDevice::Draw(const Effekseer::Backend::DrawParameter& param)
    {
        m_gpuParticles->Draw(param);
    }

    GpuParticleBackend* AtomGraphicsDevice::GetGpuParticles() const
    {
        return m_gpuParticles.get();
    }

    AtomShader::AtomShader(EffekseerRenderer::RendererShaderType type)
        : m_type(type)
    {
        m_vertexConstants.resize(sizeof(EffekseerRenderer::StandardRendererVertexBuffer), 0);
        m_pixelConstants.resize(sizeof(EffekseerRenderer::PixelConstantBuffer), 0);
    }

    void AtomShader::SetVertexConstantBufferSize(int32_t size)
    {
        if (size > 0)
        {
            m_vertexConstants.resize(static_cast<size_t>(size), 0);
        }
    }

    void AtomShader::SetPixelConstantBufferSize(int32_t size)
    {
        if (size > 0)
        {
            m_pixelConstants.resize(static_cast<size_t>(size), 0);
        }
    }

    void* AtomShader::GetVertexConstantBuffer()
    {
        return m_vertexConstants.data();
    }

    void* AtomShader::GetPixelConstantBuffer()
    {
        return m_pixelConstants.data();
    }

    void AtomShader::SetConstantBuffer()
    {
    }

    EffekseerRenderer::RendererShaderType AtomShader::GetType() const
    {
        return m_type;
    }

    bool AtomShader::IsLit() const
    {
        return m_type == EffekseerRenderer::RendererShaderType::Lit
            || m_type == EffekseerRenderer::RendererShaderType::AdvancedLit;
    }

    int32_t AtomShader::GetVertexConstantBufferSize() const
    {
        return static_cast<int32_t>(m_vertexConstants.size());
    }

    int32_t AtomShader::GetPixelConstantBufferSize() const
    {
        return static_cast<int32_t>(m_pixelConstants.size());
    }

    namespace
    {
        constexpr size_t MaterialVsPredefinedOffset = 144;
        constexpr size_t MaterialVsCameraPositionOffset = 160;
        constexpr size_t MaterialVsUniformOffset = 176;
        constexpr size_t MaterialModelVsModelMatrixOffset = 64;
        constexpr size_t MaterialModelVsModelUVOffset = 128;
        constexpr size_t MaterialModelVsModelColorOffset = 144;
        constexpr size_t MaterialModelVsParticleTimeOffset = 160;
        constexpr size_t MaterialModelVsPredefinedOffset = 192;
        constexpr size_t MaterialModelVsUniformBase = 224;
        constexpr size_t MaterialPsUvInversedOffset = 0;
        constexpr size_t MaterialPsCameraPositionOffset = 32;
        constexpr size_t MaterialPsLightDirectionOffset = 80;
        constexpr size_t MaterialPsUniformOffset = 128;
        constexpr int32_t MaterialGradientConstantCount = 13;

        AZ::Vector4 ReadFloat4(const void* constants, size_t constantSize, size_t offset)
        {
            if (constants == nullptr || offset + sizeof(float) * 4 > constantSize)
            {
                return AZ::Vector4::CreateZero();
            }

            float values[4];
            memcpy(values, static_cast<const AZ::u8*>(constants) + offset, sizeof(values));
            return AZ::Vector4(values[0], values[1], values[2], values[3]);
        }
    }

    AtomMaterialShader::AtomMaterialShader(
        const AZ::Data::Instance<AZ::RPI::Shader>& materialShader,
        const AZ::Data::Asset<EffekseerMaterialAsset>& materialAsset,
        bool lit,
        bool isRefractionVariant)
        : AtomShader(lit ? EffekseerRenderer::RendererShaderType::AdvancedLit
                         : EffekseerRenderer::RendererShaderType::AdvancedUnlit)
        , m_materialShader(materialShader)
        , m_materialAsset(materialAsset)
        , m_isRefractionVariant(isRefractionVariant)
    {
        const int32_t uniformCount = materialAsset ? static_cast<int32_t>(materialAsset->m_uniforms.size()) : 0;
        const int32_t gradientCount =
            materialAsset ? static_cast<int32_t>(materialAsset->m_gradientNames.size()) : 0;
        const size_t modelUniformBase = MaterialModelVsUniformBase +
            (materialAsset && materialAsset->m_customData1Count > 0 ? 16 : 0) +
            (materialAsset && materialAsset->m_customData2Count > 0 ? 16 : 0);
        const size_t gradientBytes = 16 * MaterialGradientConstantCount * static_cast<size_t>(gradientCount);
        SetVertexConstantBufferSize(
            static_cast<int32_t>(AZStd::max(MaterialVsUniformOffset, modelUniformBase) + 16 * uniformCount +
                                   gradientBytes));
        SetPixelConstantBufferSize(
            static_cast<int32_t>(MaterialPsUniformOffset) + 16 * uniformCount +
            static_cast<int32_t>(gradientBytes));
    }

    const AZ::Data::Instance<AZ::RPI::Shader>& AtomMaterialShader::GetMaterialShader() const
    {
        return m_materialShader;
    }

    const AZ::Data::Asset<EffekseerMaterialAsset>& AtomMaterialShader::GetMaterialAsset() const
    {
        return m_materialAsset;
    }

    const AtomMaterialShader::SrgIndices* AtomMaterialShader::GetSrgIndices()
    {
        if (m_indicesResolved)
        {
            return m_indices.m_valid ? &m_indices : nullptr;
        }
        m_indicesResolved = true;

        if (m_materialShader.get() == nullptr || !m_materialAsset.GetId().IsValid())
        {
            return nullptr;
        }

        const AZ::RHI::Ptr<AZ::RHI::ShaderResourceGroupLayout>& layout =
            m_materialShader->FindShaderResourceGroupLayout(AZ::RPI::SrgBindingSlot::Draw);
        if (layout == nullptr)
        {
            return nullptr;
        }

        m_indices.m_worldToClip = layout->FindShaderInputConstantIndex(AZ::Name("m_worldToClip"));
        m_indices.m_uvInversed = layout->FindShaderInputConstantIndex(AZ::Name("m_uvInversed"));
        m_indices.m_predefined = layout->FindShaderInputConstantIndex(AZ::Name("m_predefined"));
        m_indices.m_cameraPosition = layout->FindShaderInputConstantIndex(AZ::Name("m_cameraPosition"));
        m_indices.m_lightDirection = layout->FindShaderInputConstantIndex(AZ::Name("m_lightDirection"));
        m_indices.m_lightColor = layout->FindShaderInputConstantIndex(AZ::Name("m_lightColor"));
        m_indices.m_lightAmbient = layout->FindShaderInputConstantIndex(AZ::Name("m_lightAmbient"));

        m_indices.m_cameraToView = layout->FindShaderInputConstantIndex(AZ::Name("m_cameraToView"));
        m_indices.m_background = layout->FindShaderInputImageIndex(AZ::Name("m_background"));
        m_indices.m_backgroundSampler = layout->FindShaderInputSamplerIndex(AZ::Name("m_backgroundSampler"));

        for (const EffekseerMaterialAsset::UniformSlot& uniform : m_materialAsset->m_uniforms)
        {
            m_indices.m_uniforms.push_back(layout->FindShaderInputConstantIndex(AZ::Name(uniform.m_name.c_str())));
        }
        for (const AZStd::string& gradientName : m_materialAsset->m_gradientNames)
        {
            for (int32_t slot = 0; slot < MaterialGradientConstantCount; ++slot)
            {
                const AZStd::string slotName = AZStd::string::format("%s_%d", gradientName.c_str(), slot);
                m_indices.m_gradientConstants.push_back(
                    layout->FindShaderInputConstantIndex(AZ::Name(slotName.c_str())));
            }
        }
        for (size_t index = 0; index < m_materialAsset->m_textures.size(); ++index)
        {
            const AZStd::string textureName = AZStd::string::format("m_texture_%zu", index);
            const AZStd::string samplerName = AZStd::string::format("m_sampler_%zu", index);
            m_indices.m_textures.push_back(layout->FindShaderInputImageIndex(AZ::Name(textureName.c_str())));
            m_indices.m_samplers.push_back(layout->FindShaderInputSamplerIndex(AZ::Name(samplerName.c_str())));
        }

        m_indices.m_valid = m_indices.m_worldToClip.IsValid();
        return m_indices.m_valid ? &m_indices : nullptr;
    }

    void AtomRenderState::Update(bool)
    {
    }

    AtomRenderer::AtomRenderer() = default;

    AtomRenderer::~AtomRenderer() = default;

    EffekseerRenderer::RendererRef AtomRenderer::Create(int32_t squareMaxCount)
    {
        AtomRenderer* renderer = aznew AtomRenderer();
        if (!renderer->Initialize(squareMaxCount))
        {
            renderer->Release();
            return nullptr;
        }

        return EffekseerRenderer::RendererRef(renderer);
    }

    bool AtomRenderer::Initialize(int32_t squareMaxCount)
    {
        if (m_initialized)
        {
            return true;
        }

        if (squareMaxCount <= 0)
        {
            AZ_Error(LogWindow, false, "Effekseer renderer requested with %d sprites; the maximum must be positive.", squareMaxCount);
            return false;
        }

        m_squareMaxCount = squareMaxCount;
        m_graphicsDevice = Effekseer::Backend::GraphicsDeviceRef(new AtomGraphicsDevice());
        if (m_graphicsDevice == nullptr)
        {
            return false;
        }

        m_renderState = AZStd::make_unique<AtomRenderState>();

        const int32_t maxVertexSize = EffekseerRenderer::GetMaximumVertexSizeInAllTypes();
        GetImpl()->InternalVertexBuffer = std::make_shared<EffekseerRenderer::VertexBufferRing>(
            m_graphicsDevice,
            maxVertexSize * squareMaxCount * 4,
            3,
            EffekseerRenderer::VertexBufferRingMode::ExpandableForCommandList);

        if (!GetImpl()->InternalVertexBuffer->GetIsValid())
        {
            AZ_Error(LogWindow, false, "Failed to allocate the Effekseer internal vertex ring buffer (%d sprites).", squareMaxCount);
            GetImpl()->InternalVertexBuffer = nullptr;
            return false;
        }

        {
            AZStd::vector<AZ::u32> indices;
            BuildQuadIndices(indices, squareMaxCount, false);
            m_indexBuffer = m_graphicsDevice->CreateIndexBuffer(
                squareMaxCount * 6, indices.data(), Effekseer::Backend::IndexBufferStrideType::Stride4);
            if (m_indexBuffer == nullptr)
            {
                return false;
            }
        }

        GetImpl()->ShaderUnlit = std::make_unique<AtomShader>(EffekseerRenderer::RendererShaderType::Unlit);
        GetImpl()->ShaderLit = std::make_unique<AtomShader>(EffekseerRenderer::RendererShaderType::Lit);
        GetImpl()->ShaderAdUnlit = std::make_unique<AtomShader>(EffekseerRenderer::RendererShaderType::AdvancedUnlit);
        GetImpl()->ShaderAdLit = std::make_unique<AtomShader>(EffekseerRenderer::RendererShaderType::AdvancedLit);
        GetImpl()->ShaderDistortion =
            std::make_unique<AtomShader>(EffekseerRenderer::RendererShaderType::BackDistortion);
        GetImpl()->ShaderAdDistortion =
            std::make_unique<AtomShader>(EffekseerRenderer::RendererShaderType::AdvancedBackDistortion);

        for (EffekseerRenderer::ShaderBase* shader : {
                 GetImpl()->ShaderUnlit.get(),
                 GetImpl()->ShaderLit.get(),
                 GetImpl()->ShaderAdUnlit.get(),
                 GetImpl()->ShaderAdLit.get(),
                 GetImpl()->ShaderDistortion.get(),
                 GetImpl()->ShaderAdDistortion.get() })
        {
            shader->SetVertexConstantBufferSize(sizeof(EffekseerRenderer::StandardRendererVertexBuffer));
            shader->SetPixelConstantBufferSize(sizeof(EffekseerRenderer::PixelConstantBuffer));
        }

        m_standardRenderer = AZStd::make_unique<EffekseerRenderer::StandardRenderer<AtomRenderer, AtomShader>>(this);

        GetImpl()->CreateProxyTextures(this);

        GetImpl()->isSoftParticleEnabled = false;
        GetImpl()->isDepthReversed = m_depthIsReversed;

        m_initialized = true;
        return true;
    }

    void AtomRenderer::SetRenderTarget(AZ::RPI::DynamicDrawContext* drawContext)
    {
        m_drawContext = drawContext;
    }

    void AtomRenderer::SetMaterialContextProvider(MaterialContextProvider provider)
    {
        m_materialContextProvider = AZStd::move(provider);
    }

    void AtomRenderer::SetModelRenderTarget(AZ::RPI::DynamicDrawContext* drawContext)
    {
        m_modelDrawContext = drawContext;
        if (drawContext == nullptr)
        {
            m_modelSrgIndicesValid = false;
        }
    }

    bool AtomRenderer::HasModelRenderTarget() const
    {
        return m_modelDrawContext != nullptr && m_modelDrawContext->IsReady();
    }

    void AtomRenderer::SetViewport(uint32_t x, uint32_t y, uint32_t width, uint32_t height)
    {
        if (width == 0 || height == 0)
        {
            m_hasViewport = false;
            return;
        }

        m_viewport = AZ::RHI::Viewport(
            static_cast<float>(x),
            static_cast<float>(x + width),
            static_cast<float>(y),
            static_cast<float>(y + height));
        m_hasViewport = true;
    }

    void AtomRenderer::SetWorldToClipMatrix(const AZ::Matrix4x4& worldToClip)
    {
        m_worldToClip = worldToClip;
    }

    void AtomRenderer::SetViewMatrix(const AZ::Matrix4x4& view)
    {
        m_view = view;
    }

    void AtomRenderer::SetDepthIsReversed(bool reversed)
    {
        m_depthIsReversed = reversed;
        GetImpl()->isDepthReversed = reversed;
    }

    void AtomRenderer::SetDepthImageView(const AZ::RHI::ImageView* imageView)
    {
        m_depthImageView = imageView;
    }

    int32_t AtomRenderer::GetDrawCallCount() const
    {
        return m_drawCallCount;
    }

    AZ::RPI::DynamicDrawContext* AtomRenderer::GetRenderTarget() const
    {
        return m_drawContext;
    }

    void AtomRenderer::OnLostDevice()
    {
        m_hasViewport = false;
        m_depthImageView = nullptr;
    }

    void AtomRenderer::OnResetDevice()
    {
        m_hasViewport = false;
        m_depthImageView = nullptr;
    }

    void AtomRenderer::SetRestorationOfStatesFlag(bool)
    {
    }

    bool AtomRenderer::BeginRendering()
    {
        if (m_drawContext == nullptr || !m_drawContext->IsReady())
        {
            return false;
        }

        GetImpl()->CalculateCameraProjectionMatrix();
        GetRenderState()->GetActiveState().Reset();
        m_standardRenderer->ResetAndRenderingIfRequired();

        if (GetImpl()->InternalVertexBuffer != nullptr)
        {
            GetImpl()->InternalVertexBuffer->BeginWriteForCommandList();
        }

        m_drawCallCount = 0;
        return true;
    }

    bool AtomRenderer::EndRendering()
    {
        if (m_standardRenderer)
        {
            m_standardRenderer->ResetAndRenderingIfRequired();
        }

        m_currentTexture = nullptr;
        m_vertexBuffer = nullptr;
        m_modelIndexBuffer = nullptr;
        m_currentShader = nullptr;
        return true;
    }

    void AtomRenderer::SetRenderMode(Effekseer::RenderMode renderMode)
    {
        if (renderMode != GetRenderMode() && m_standardRenderer)
        {
            m_standardRenderer->ResetAndRenderingIfRequired();
        }
        EffekseerRenderer::Renderer::SetRenderMode(renderMode);
    }

    int32_t AtomRenderer::GetSquareMaxCount() const
    {
        return m_squareMaxCount;
    }

    Effekseer::SpriteRendererRef AtomRenderer::CreateSpriteRenderer()
    {
        return Effekseer::SpriteRendererRef(aznew EffekseerRenderer::SpriteRendererBase<AtomRenderer, false>(this));
    }

    Effekseer::RibbonRendererRef AtomRenderer::CreateRibbonRenderer()
    {
        return Effekseer::RibbonRendererRef(aznew EffekseerRenderer::RibbonRendererBase<AtomRenderer, false>(this));
    }

    Effekseer::RingRendererRef AtomRenderer::CreateRingRenderer()
    {
        return Effekseer::RingRendererRef(aznew EffekseerRenderer::RingRendererBase<AtomRenderer, false>(this));
    }

    Effekseer::ModelRendererRef AtomRenderer::CreateModelRenderer()
    {
        return Effekseer::ModelRendererRef(aznew ModelRenderer(this));
    }

    Effekseer::TrackRendererRef AtomRenderer::CreateTrackRenderer()
    {
        return Effekseer::TrackRendererRef(aznew EffekseerRenderer::TrackRendererBase<AtomRenderer, false>(this));
    }

    Effekseer::TextureLoaderRef AtomRenderer::CreateTextureLoader(Effekseer::FileInterfaceRef)
    {
        return nullptr;
    }

    Effekseer::ModelLoaderRef AtomRenderer::CreateModelLoader(Effekseer::FileInterfaceRef)
    {
        return nullptr;
    }

    Effekseer::MaterialLoaderRef AtomRenderer::CreateMaterialLoader(Effekseer::FileInterfaceRef)
    {
        return nullptr;
    }

    void AtomRenderer::ResetRenderState()
    {
        if (m_renderState)
        {
            m_renderState->GetActiveState().Reset();
        }
    }

    EffekseerRenderer::DistortingCallback* AtomRenderer::GetDistortingCallback()
    {
        return m_distortingCallback;
    }

    void AtomRenderer::SetDistortingCallback(EffekseerRenderer::DistortingCallback* callback)
    {
        m_distortingCallback = callback;
    }

    Effekseer::Backend::TextureRef AtomRenderer::CreateProxyTexture(EffekseerRenderer::ProxyTextureType)
    {
        AZ::RPI::ImageSystemInterface* imageSystem = AZ::RPI::ImageSystemInterface::Get();
        if (imageSystem == nullptr)
        {
            return nullptr;
        }

        const AZ::Data::Instance<AZ::RPI::Image>& image = imageSystem->GetSystemImage(AZ::RPI::SystemImage::White);
        if (image.get() == nullptr)
        {
            return nullptr;
        }

        return Effekseer::Backend::TextureRef(aznew AtomTexture(image, image->GetImageView()));
    }

    void AtomRenderer::DeleteProxyTexture(Effekseer::Backend::TextureRef& texture)
    {
        texture = nullptr;
    }

    Effekseer::Backend::GraphicsDeviceRef AtomRenderer::GetGraphicsDevice() const
    {
        return m_graphicsDevice;
    }

    GpuParticleBackend* AtomRenderer::GetGpuParticles() const
    {
        auto* device = static_cast<AtomGraphicsDevice*>(m_graphicsDevice.Get());
        return device != nullptr ? device->GetGpuParticles() : nullptr;
    }

    EffekseerRenderer::RenderStateBase* AtomRenderer::GetRenderState()
    {
        return m_renderState.get();
    }

    EffekseerRenderer::StandardRenderer<AtomRenderer, AtomShader>* AtomRenderer::GetStandardRenderer()
    {
        return m_standardRenderer.get();
    }

    Effekseer::Backend::IndexBufferRef AtomRenderer::GetIndexBuffer()
    {
        return m_indexBuffer;
    }

    void AtomRenderer::SetVertexBuffer(const Effekseer::Backend::VertexBufferRef& vertexBuffer, int32_t stride)
    {
        m_vertexBuffer = vertexBuffer;
        m_vertexStride = stride;
    }

    void AtomRenderer::SetIndexBuffer(const Effekseer::Backend::IndexBufferRef& indexBuffer)
    {
        m_modelIndexBuffer = indexBuffer;
    }

    void AtomRenderer::SetDrawPhase(DrawPhase phase)
    {
        m_drawPhase = phase;
    }

    bool AtomRenderer::IsCurrentBatchRefraction() const
    {
        if (m_currentShader == nullptr)
        {
            return false;
        }
        if (m_currentShader->IsMaterialShader())
        {
            const auto* materialShader = static_cast<const AtomMaterialShader*>(m_currentShader);
            const AZ::Data::Asset<EffekseerMaterialAsset>& materialAsset = materialShader->GetMaterialAsset();
            return materialAsset.GetId().IsValid() && materialAsset->m_hasRefraction;
        }
        const EffekseerRenderer::RendererShaderType type = m_currentShader->GetType();
        return type == EffekseerRenderer::RendererShaderType::BackDistortion ||
            type == EffekseerRenderer::RendererShaderType::AdvancedBackDistortion;
    }

    bool AtomRenderer::ShouldDrawCurrentBatch() const
    {
        if (m_drawPhase == DrawPhase::All)
        {
            return true;
        }
        return IsCurrentBatchRefraction() == (m_drawPhase == DrawPhase::Refraction);
    }

    void AtomRenderer::SetLayout(AtomShader* shader)
    {
        m_currentShader = shader;
    }

    void AtomRenderer::BeginShader(AtomShader* shader)
    {
        m_currentShader = shader;
    }

    void AtomRenderer::EndShader(AtomShader*)
    {
        m_currentShader = nullptr;
    }

    void AtomRenderer::SetVertexBufferToShader(const void* data, int32_t size, int32_t dstOffset)
    {
        if (m_currentShader != nullptr)
        {
            CopyToConstantBuffer(
                m_currentShader->GetVertexConstantBuffer(), m_currentShader->GetVertexConstantBufferSize(),
                data, size, dstOffset);
        }
    }

    void AtomRenderer::SetPixelBufferToShader(const void* data, int32_t size, int32_t dstOffset)
    {
        if (m_currentShader != nullptr)
        {
            CopyToConstantBuffer(
                m_currentShader->GetPixelConstantBuffer(), m_currentShader->GetPixelConstantBufferSize(),
                data, size, dstOffset);
        }
    }

    void AtomRenderer::SetTextures(AtomShader*, Effekseer::Backend::TextureRef* textures, int32_t count)
    {
        m_currentTexture = (textures != nullptr && count > 0) ? textures[0] : nullptr;

        m_currentTextures.clear();
        if (textures != nullptr && count > 0)
        {
            m_currentTextures.assign(textures, textures + count);
        }
    }

    void AtomRenderer::CacheShaderInputIndices(AZ::Data::Instance<AZ::RPI::ShaderResourceGroup>& srg)
    {
        m_worldToClipIndex = srg->FindShaderInputConstantIndex(AZ::Name("m_worldToClip"));
        m_uvInversedIndex = srg->FindShaderInputConstantIndex(AZ::Name("m_uvInversed"));
        m_lightDirectionIndex = srg->FindShaderInputConstantIndex(AZ::Name("m_lightDirection"));
        m_lightColorIndex = srg->FindShaderInputConstantIndex(AZ::Name("m_lightColor"));
        m_lightAmbientIndex = srg->FindShaderInputConstantIndex(AZ::Name("m_lightAmbient"));
        m_modeIndex = srg->FindShaderInputConstantIndex(AZ::Name("m_mode"));
        m_edgeColorIndex = srg->FindShaderInputConstantIndex(AZ::Name("m_edgeColor"));
        m_edgeParamsIndex = srg->FindShaderInputConstantIndex(AZ::Name("m_edgeParams"));
        m_uvDistortionParamsIndex = srg->FindShaderInputConstantIndex(AZ::Name("m_uvDistortionParams"));
        m_uvDistortionTextureIndex = srg->FindShaderInputImageIndex(AZ::Name("m_uvDistortionTexture"));
        m_uvDistortionSamplerIndex = srg->FindShaderInputSamplerIndex(AZ::Name("m_uvDistortionSampler"));
        m_blendParamsIndex = srg->FindShaderInputConstantIndex(AZ::Name("m_blendParams"));
        m_alphaTextureIndex = srg->FindShaderInputImageIndex(AZ::Name("m_alphaTexture"));
        m_blendTextureIndex = srg->FindShaderInputImageIndex(AZ::Name("m_blendTexture"));
        m_blendAlphaTextureIndex = srg->FindShaderInputImageIndex(AZ::Name("m_blendAlphaTexture"));
        m_blendUVDistortionTextureIndex = srg->FindShaderInputImageIndex(AZ::Name("m_blendUVDistortionTexture"));
        m_alphaSamplerIndex = srg->FindShaderInputSamplerIndex(AZ::Name("m_alphaSampler"));
        m_blendSamplerIndex = srg->FindShaderInputSamplerIndex(AZ::Name("m_blendSampler"));
        m_blendAlphaSamplerIndex = srg->FindShaderInputSamplerIndex(AZ::Name("m_blendAlphaSampler"));
        m_blendUVDistortionSamplerIndex = srg->FindShaderInputSamplerIndex(AZ::Name("m_blendUVDistortionSampler"));
        m_flipbookParamsIndex = srg->FindShaderInputConstantIndex(AZ::Name("m_flipbookParams"));
        m_flipbookParams2Index = srg->FindShaderInputConstantIndex(AZ::Name("m_flipbookParams2"));
        m_flipbookInterpIndex = srg->FindShaderInputConstantIndex(AZ::Name("m_flipbookInterp"));
        m_softParticleParamsIndex = srg->FindShaderInputConstantIndex(AZ::Name("m_softParticleParams"));
        m_reconstruction1Index = srg->FindShaderInputConstantIndex(AZ::Name("m_reconstruction1"));
        m_reconstruction2Index = srg->FindShaderInputConstantIndex(AZ::Name("m_reconstruction2"));
        m_screenSizeIndex = srg->FindShaderInputConstantIndex(AZ::Name("m_screenSize"));
        m_depthSamplerIndex = srg->FindShaderInputSamplerIndex(AZ::Name("m_depthSampler"));
        m_depthTextureIndex = srg->FindShaderInputImageIndex(AZ::Name("m_depthTexture"));
        m_textureIndex = srg->FindShaderInputImageIndex(AZ::Name("m_texture"));
        m_samplerIndex = srg->FindShaderInputSamplerIndex(AZ::Name("m_sampler"));
        m_distortionParamsIndex = srg->FindShaderInputConstantIndex(AZ::Name("m_distortionParams"));
        m_backgroundTextureIndex = srg->FindShaderInputImageIndex(AZ::Name("m_backgroundTexture"));
        m_backgroundSamplerIndex = srg->FindShaderInputSamplerIndex(AZ::Name("m_backgroundSampler"));
        m_srgIndicesValid = m_worldToClipIndex.IsValid() && m_textureIndex.IsValid();

        if (!m_srgIndicesValid)
        {
            const AZ::RHI::ShaderResourceGroupLayout* layout = srg->GetLayout();
            AZ_Error(LogWindow, false,
                "The Effekseer particle shader does not expose the expected inputs (m_worldToClip / m_texture). "
                "Effects cannot be drawn. Draw SRG layout '%s':",
                layout != nullptr ? layout->GetName().GetCStr() : "(null)");
            DumpSrgLayoutInputs(layout);
        }
    }

    bool AtomRenderer::BindDrawSrg(AZ::Data::Instance<AZ::RPI::ShaderResourceGroup>& outSrg)
    {
        if (m_drawContext == nullptr)
        {
            return false;
        }

        const AZ::Data::Instance<AZ::RPI::Shader>& shader = m_drawContext->GetShader();
        if (shader.get() == nullptr)
        {
            return false;
        }

        const AZ::RHI::Ptr<AZ::RHI::ShaderResourceGroupLayout>& drawLayout =
            shader->FindShaderResourceGroupLayout(AZ::RPI::SrgBindingSlot::Draw);
        if (drawLayout.get() == nullptr)
        {
            AZ_Error(LogWindow, !m_loggedMissingDrawLayout,
                "The Effekseer particle shader '%s' has no Draw SRG layout; effects cannot be drawn.",
                shader->GetAsset().GetHint().c_str());
            m_loggedMissingDrawLayout = true;
            return false;
        }

        outSrg = m_drawContext->NewDrawSrg();
        if (outSrg.get() == nullptr)
        {
            return false;
        }

        if (!m_srgIndicesValid)
        {
            CacheShaderInputIndices(outSrg);
            if (!m_srgIndicesValid)
            {
                return false;
            }
        }

        auto* atomTexture = static_cast<AtomTexture*>(m_currentTexture.Get());
        if (atomTexture == nullptr || atomTexture->GetImageView() == nullptr)
        {
            AZ_WarningOnce(LogWindow, false,
                "Effekseer skipped a sprite batch: no colour texture is bound (the texture loader returned "
                "null or the image has no view). Check the effect's texture asset and its cooked image.");
            return false;
        }

        const auto* vertexConstants = static_cast<const EffekseerRenderer::StandardRendererVertexBuffer*>(
            m_currentShader->GetVertexConstantBuffer());
        const EffekseerRenderer::RendererShaderType shaderType = m_currentShader->GetType();
        const bool isDistortion = shaderType == EffekseerRenderer::RendererShaderType::BackDistortion ||
            shaderType == EffekseerRenderer::RendererShaderType::AdvancedBackDistortion;
        const auto* pixelConstants = static_cast<const EffekseerRenderer::PixelConstantBuffer*>(
            m_currentShader->GetPixelConstantBuffer());
        const auto* distortionConstants = static_cast<const EffekseerRenderer::PixelConstantBufferDistortion*>(
            m_currentShader->GetPixelConstantBuffer());
        const EffekseerRenderer::FlipbookParameter& flipbookParam =
            isDistortion ? distortionConstants->FlipbookParam : pixelConstants->FlipbookParam;
        const EffekseerRenderer::UVDistortionParameter& uvDistortionParam =
            isDistortion ? distortionConstants->UVDistortionParam : pixelConstants->UVDistortionParam;
        const EffekseerRenderer::BlendTextureParameter& blendTextureParam =
            isDistortion ? distortionConstants->BlendTextureParam : pixelConstants->BlendTextureParam;
        const EffekseerRenderer::SoftParticleParameter& softParticleParam =
            isDistortion ? distortionConstants->SoftParticleParam : pixelConstants->SoftParticleParam;

        outSrg->SetConstant(m_worldToClipIndex, m_worldToClip);
        outSrg->SetConstant(m_uvInversedIndex, AZ::Vector4(
            vertexConstants->uvInversed[0],
            vertexConstants->uvInversed[1],
            vertexConstants->uvInversed[2],
            vertexConstants->uvInversed[3]));

        if (!isDistortion)
        {
            outSrg->SetConstant(m_lightDirectionIndex, AZ::Vector4(
                pixelConstants->LightDirection[0],
                pixelConstants->LightDirection[1],
                pixelConstants->LightDirection[2],
                pixelConstants->LightDirection[3]));
            outSrg->SetConstant(m_lightColorIndex, AZ::Vector4(
                pixelConstants->LightColor[0],
                pixelConstants->LightColor[1],
                pixelConstants->LightColor[2],
                pixelConstants->LightColor[3]));
            outSrg->SetConstant(m_lightAmbientIndex, AZ::Vector4(
                pixelConstants->LightAmbientColor[0],
                pixelConstants->LightAmbientColor[1],
                pixelConstants->LightAmbientColor[2],
                pixelConstants->LightAmbientColor[3]));
        }

        outSrg->SetConstant(m_modeIndex, AZ::Vector4(m_currentShader->IsLit() ? 1.0f : 0.0f, 0.0f, 0.0f, 0.0f));

        if (!isDistortion && m_edgeColorIndex.IsValid())
        {
            outSrg->SetConstant(m_edgeColorIndex, AZ::Vector4(
                pixelConstants->EdgeParam.EdgeColor[0],
                pixelConstants->EdgeParam.EdgeColor[1],
                pixelConstants->EdgeParam.EdgeColor[2],
                pixelConstants->EdgeParam.EdgeColor[3]));
        }
        if (!isDistortion && m_edgeParamsIndex.IsValid())
        {
            outSrg->SetConstant(m_edgeParamsIndex, AZ::Vector4(
                pixelConstants->EdgeParam.Threshold, pixelConstants->EdgeParam.ColorScaling, 0.0f, 0.0f));
        }

        outSrg->SetImageView(m_textureIndex, atomTexture->GetImageView());

        const EffekseerRenderer::RenderStateBase::State& state = m_renderState->GetActiveState();
        if (m_samplerIndex.IsValid())
        {
            outSrg->SetSampler(
                m_samplerIndex,
                MakeSamplerState(state.TextureFilterTypes[0], state.TextureWrapTypes[0]));
        }

        if (m_distortionParamsIndex.IsValid())
        {
            const auto& backgroundRef = GetBackground();
            const auto* backgroundTexture = backgroundRef != nullptr
                ? static_cast<AtomTexture*>(backgroundRef.Get())
                : nullptr;
            const bool backgroundBound = isDistortion && backgroundTexture != nullptr &&
                backgroundTexture->GetImageView() != nullptr;
            outSrg->SetConstant(m_distortionParamsIndex, AZ::Vector4(
                isDistortion ? distortionConstants->DistortionIntencity[0] : 0.0f,
                isDistortion ? distortionConstants->UVInversedBack[0] : 0.0f,
                isDistortion ? distortionConstants->UVInversedBack[1] : 0.0f,
                backgroundBound ? 1.0f : 0.0f));
            if (backgroundBound && m_backgroundTextureIndex.IsValid())
            {
                outSrg->SetImageView(m_backgroundTextureIndex, backgroundTexture->GetImageView());
                if (m_backgroundSamplerIndex.IsValid())
                {
                    AZ::RHI::SamplerState backgroundSampler;
                    backgroundSampler.m_filterMin = AZ::RHI::FilterMode::Linear;
                    backgroundSampler.m_filterMag = AZ::RHI::FilterMode::Linear;
                    backgroundSampler.m_filterMip = AZ::RHI::FilterMode::Linear;
                    backgroundSampler.m_addressU = AZ::RHI::AddressMode::Clamp;
                    backgroundSampler.m_addressV = AZ::RHI::AddressMode::Clamp;
                    backgroundSampler.m_addressW = AZ::RHI::AddressMode::Clamp;
                    outSrg->SetSampler(m_backgroundSamplerIndex, backgroundSampler);
                }
            }
        }

        const auto bindOptionalSlot =
            [this, &outSrg, &state](
                size_t textureSlot,
                const AZ::RHI::ShaderInputImageIndex& imageIndex,
                const AZ::RHI::ShaderInputSamplerIndex& samplerIndex)
        {
            if (!imageIndex.IsValid() || m_currentTextures.size() <= textureSlot)
            {
                return false;
            }
            const auto* texture = static_cast<AtomTexture*>(m_currentTextures[textureSlot].Get());
            if (texture == nullptr || texture->GetImageView() == nullptr)
            {
                return false;
            }

            outSrg->SetImageView(imageIndex, texture->GetImageView());
            if (samplerIndex.IsValid())
            {
                outSrg->SetSampler(
                    samplerIndex,
                    MakeSamplerState(
                        state.TextureFilterTypes[textureSlot], state.TextureWrapTypes[textureSlot]));
            }
            return true;
        };

        const bool distortionBound = bindOptionalSlot(
            static_cast<size_t>(Effekseer::RendererTextureType::UVDistortion), m_uvDistortionTextureIndex,
            m_uvDistortionSamplerIndex);
        const bool alphaBound = bindOptionalSlot(
            static_cast<size_t>(Effekseer::RendererTextureType::Alpha), m_alphaTextureIndex, m_alphaSamplerIndex);
        const bool blendBound = bindOptionalSlot(
            static_cast<size_t>(Effekseer::RendererTextureType::Blend), m_blendTextureIndex, m_blendSamplerIndex);
        const bool blendAlphaBound = bindOptionalSlot(
            static_cast<size_t>(Effekseer::RendererTextureType::BlendAlpha), m_blendAlphaTextureIndex,
            m_blendAlphaSamplerIndex);
        const bool blendDistortionBound = bindOptionalSlot(
            static_cast<size_t>(Effekseer::RendererTextureType::BlendUVDistortion), m_blendUVDistortionTextureIndex,
            m_blendUVDistortionSamplerIndex);

        if (m_uvDistortionParamsIndex.IsValid())
        {
            outSrg->SetConstant(
                m_uvDistortionParamsIndex,
                AZ::Vector4(
                    uvDistortionParam.Intensity,
                    distortionBound ? 1.0f : 0.0f,
                    blendDistortionBound ? 1.0f : 0.0f,
                    blendAlphaBound ? 1.0f : 0.0f));
        }
        if (m_blendParamsIndex.IsValid())
        {
            outSrg->SetConstant(
                m_blendParamsIndex,
                AZ::Vector4(
                    blendTextureParam.BlendType,
                    uvDistortionParam.BlendIntensity,
                    blendBound ? 1.0f : 0.0f,
                    alphaBound ? 1.0f : 0.0f));
        }

        if (m_flipbookParamsIndex.IsValid())
        {
            outSrg->SetConstant(m_flipbookParamsIndex, AZ::Vector4(
                vertexConstants->flipbookParameter.enableInterpolation,
                vertexConstants->flipbookParameter.loopType,
                vertexConstants->flipbookParameter.divideX,
                vertexConstants->flipbookParameter.divideY));
            outSrg->SetConstant(m_flipbookParams2Index, AZ::Vector4(
                vertexConstants->flipbookParameter.onesizeX,
                vertexConstants->flipbookParameter.onesizeY,
                vertexConstants->flipbookParameter.offsetX,
                vertexConstants->flipbookParameter.offsetY));
            outSrg->SetConstant(m_flipbookInterpIndex, AZ::Vector4(
                flipbookParam.EnableInterpolation,
                flipbookParam.InterpolationType, 0.0f, 0.0f));
        }

        if (m_softParticleParamsIndex.IsValid())
        {
            Effekseer::Backend::TextureRef depthTexture;
            EffekseerRenderer::DepthReconstructionParameter reconstruction;
            GetDepth(depthTexture, reconstruction);
            const float depthEnabled = (depthTexture != nullptr && m_depthImageView != nullptr) ? 1.0f : 0.0f;
            outSrg->SetConstant(m_softParticleParamsIndex, AZ::Vector4(
                softParticleParam.softParticleParams[0],
                softParticleParam.softParticleParams[1],
                softParticleParam.softParticleParams[2],
                softParticleParam.softParticleParams[3] * depthEnabled));
            outSrg->SetConstant(m_reconstruction1Index, AZ::Vector4(
                softParticleParam.reconstructionParam1[0],
                softParticleParam.reconstructionParam1[1], 0.0f, 0.0f));
            outSrg->SetConstant(m_reconstruction2Index, AZ::Vector4(
                softParticleParam.reconstructionParam2[0],
                softParticleParam.reconstructionParam2[1],
                softParticleParam.reconstructionParam2[2],
                softParticleParam.reconstructionParam2[3]));
            if (depthEnabled > 0.0f && m_depthTextureIndex.IsValid())
            {
                outSrg->SetImageView(m_depthTextureIndex, m_depthImageView, 0);
            }
        }
        if (m_screenSizeIndex.IsValid())
        {
            outSrg->SetConstant(m_screenSizeIndex, AZ::Vector4(
                m_viewport.GetWidth(), m_viewport.GetHeight(), 0.0f, 0.0f));
        }
        if (m_depthSamplerIndex.IsValid())
        {
            AZ::RHI::SamplerState depthSampler;
            depthSampler.m_filterMin = AZ::RHI::FilterMode::Point;
            depthSampler.m_filterMag = AZ::RHI::FilterMode::Point;
            depthSampler.m_filterMip = AZ::RHI::FilterMode::Point;
            depthSampler.m_addressU = AZ::RHI::AddressMode::Clamp;
            depthSampler.m_addressV = AZ::RHI::AddressMode::Clamp;
            depthSampler.m_addressW = AZ::RHI::AddressMode::Clamp;
            outSrg->SetSampler(m_depthSamplerIndex, depthSampler);
        }

        outSrg->Compile();

        return true;
    }

    void AtomRenderer::RepackVertices(int32_t vertexCount, int32_t vertexOffset)
    {
        m_vertices.resize(static_cast<size_t>(vertexCount));

        const auto* buffer = static_cast<const AtomVertexBuffer*>(m_vertexBuffer.Get());
        if (buffer == nullptr || m_vertexStride <= 0)
        {
            return;
        }

        const AZ::u8* source = buffer->GetData() + static_cast<size_t>(vertexOffset) * m_vertexStride;
        const EffekseerRenderer::RendererShaderType type = m_currentShader->GetType();

        for (int32_t i = 0; i < vertexCount; ++i)
        {
            const void* rawVertex = source + static_cast<size_t>(i) * m_vertexStride;
            AtomParticleVertex& out = m_vertices[static_cast<size_t>(i)];
            memset(&out, 0, sizeof(out));
            StoreDefaultNormal(out);

            switch (type)
            {
            case EffekseerRenderer::RendererShaderType::Unlit:
            {
                const auto* vertex = static_cast<const EffekseerRenderer::SimpleVertex*>(rawVertex);
                out.m_position[0] = vertex->Pos.X;
                out.m_position[1] = vertex->Pos.Y;
                out.m_position[2] = vertex->Pos.Z;
                StoreColor(out, vertex->Col);
                out.m_uv[0] = vertex->UV[0];
                out.m_uv[1] = vertex->UV[1];
                break;
            }
            case EffekseerRenderer::RendererShaderType::Lit:
            case EffekseerRenderer::RendererShaderType::BackDistortion:
            {
                const auto* vertex = static_cast<const EffekseerRenderer::LightingVertex*>(rawVertex);
                out.m_position[0] = vertex->Pos.X;
                out.m_position[1] = vertex->Pos.Y;
                out.m_position[2] = vertex->Pos.Z;
                StoreColor(out, vertex->Col);
                StoreNormal(out, vertex->Normal);
                StoreTangent(out, vertex->Tangent);
                out.m_uv[0] = vertex->UV[0];
                out.m_uv[1] = vertex->UV[1];
                break;
            }
            case EffekseerRenderer::RendererShaderType::AdvancedUnlit:
            {
                const auto* vertex = static_cast<const EffekseerRenderer::AdvancedSimpleVertex*>(rawVertex);
                out.m_position[0] = vertex->Pos.X;
                out.m_position[1] = vertex->Pos.Y;
                out.m_position[2] = vertex->Pos.Z;
                StoreColor(out, vertex->Col);
                out.m_uv[0] = vertex->UV[0];
                out.m_uv[1] = vertex->UV[1];
                out.m_uvDistortion[0] = vertex->UVDistortionUV[0];
                out.m_uvDistortion[1] = vertex->UVDistortionUV[1];
                out.m_alphaThreshold = vertex->AlphaThreshold;
                out.m_alphaUV[0] = vertex->AlphaUV[0];
                out.m_alphaUV[1] = vertex->AlphaUV[1];
                out.m_blendUV[0] = vertex->BlendUV[0];
                out.m_blendUV[1] = vertex->BlendUV[1];
                out.m_blendAlphaUV[0] = vertex->BlendAlphaUV[0];
                out.m_blendAlphaUV[1] = vertex->BlendAlphaUV[1];
                out.m_blendUVDistortionUV[0] = vertex->BlendUVDistortionUV[0];
                out.m_blendUVDistortionUV[1] = vertex->BlendUVDistortionUV[1];
                break;
            }
            case EffekseerRenderer::RendererShaderType::AdvancedLit:
            case EffekseerRenderer::RendererShaderType::AdvancedBackDistortion:
            {
                const auto* vertex = static_cast<const EffekseerRenderer::AdvancedLightingVertex*>(rawVertex);
                out.m_position[0] = vertex->Pos.X;
                out.m_position[1] = vertex->Pos.Y;
                out.m_position[2] = vertex->Pos.Z;
                StoreColor(out, vertex->Col);
                StoreNormal(out, vertex->Normal);
                StoreTangent(out, vertex->Tangent);
                out.m_uv[0] = vertex->UV[0];
                out.m_uv[1] = vertex->UV[1];
                out.m_uvDistortion[0] = vertex->UVDistortionUV[0];
                out.m_uvDistortion[1] = vertex->UVDistortionUV[1];
                out.m_alphaThreshold = vertex->AlphaThreshold;
                out.m_alphaUV[0] = vertex->AlphaUV[0];
                out.m_alphaUV[1] = vertex->AlphaUV[1];
                out.m_blendUV[0] = vertex->BlendUV[0];
                out.m_blendUV[1] = vertex->BlendUV[1];
                out.m_blendAlphaUV[0] = vertex->BlendAlphaUV[0];
                out.m_blendAlphaUV[1] = vertex->BlendAlphaUV[1];
                out.m_blendUVDistortionUV[0] = vertex->BlendUVDistortionUV[0];
                out.m_blendUVDistortionUV[1] = vertex->BlendUVDistortionUV[1];
                out.m_flipbookIndexAndNextRate = vertex->FlipbookIndexAndNextRate;
                break;
            }
            case EffekseerRenderer::RendererShaderType::Material:
            {
                const auto* vertex = static_cast<const EffekseerRenderer::DynamicVertex*>(rawVertex);
                out.m_position[0] = vertex->Pos.X;
                out.m_position[1] = vertex->Pos.Y;
                out.m_position[2] = vertex->Pos.Z;
                StoreColor(out, vertex->Col);
                StoreNormal(out, vertex->Normal);
                out.m_uv[0] = vertex->UV[0];
                out.m_uv[1] = vertex->UV[1];
                break;
            }
            default:
                break;
            }
        }
    }

    void AtomRenderer::ApplyDrawStates(AZ::RPI::DynamicDrawContext& drawContext)
    {
        const EffekseerRenderer::RenderStateBase::State& state = m_renderState->GetActiveState();

        AZ::RHI::DepthState depthState;
        depthState.m_enable = state.DepthTest ? 1 : 0;
        depthState.m_writeMask = state.DepthWrite ? AZ::RHI::DepthWriteMask::All : AZ::RHI::DepthWriteMask::Zero;
        depthState.m_func = m_depthIsReversed ? AZ::RHI::ComparisonFunc::GreaterEqual : AZ::RHI::ComparisonFunc::LessEqual;
        drawContext.SetDepthState(depthState);

        drawContext.SetCullMode(ToCullMode(state.CullingType));
        drawContext.SetTarget0BlendState(MakeBlendState(state.AlphaBlend));
        drawContext.SetPrimitiveType(AZ::RHI::PrimitiveTopology::TriangleList);

        if (m_hasViewport)
        {
            drawContext.SetViewport(m_viewport);
        }
    }

    void AtomRenderer::DrawSprites(int32_t spriteCount, int32_t vertexOffset)
    {
        if (!ShouldDrawCurrentBatch())
        {
            return;
        }

        if (m_currentShader != nullptr && m_currentShader->IsMaterialShader())
        {
            DrawMaterialSprites(*static_cast<AtomMaterialShader*>(m_currentShader), spriteCount, vertexOffset);
            return;
        }

        if (m_drawContext == nullptr || m_currentShader == nullptr || m_vertexBuffer == nullptr || m_vertexStride <= 0)
        {
            return;
        }

        if (spriteCount <= 0 || vertexOffset < 0)
        {
            return;
        }

        const int32_t cappedSpriteCount = AZStd::min(spriteCount, m_squareMaxCount);
        const int32_t vertexCount = cappedSpriteCount * 4;
        const bool wireframe = GetRenderMode() == Effekseer::RenderMode::Wireframe;

        if (!VertexBufferCovers(m_vertexBuffer, m_vertexStride, vertexCount, vertexOffset))
        {
            return;
        }

        ApplyDrawStates(*m_drawContext);
        if (wireframe)
        {
            m_drawContext->SetPrimitiveType(AZ::RHI::PrimitiveTopology::LineList);
        }
        RepackVertices(vertexCount, vertexOffset);
        BuildQuadIndices(m_indices, cappedSpriteCount, wireframe);
        const int32_t indexCount = static_cast<int32_t>(m_indices.size());

        AZ::Data::Instance<AZ::RPI::ShaderResourceGroup> drawSrg;
        if (!BindDrawSrg(drawSrg))
        {
            return;
        }

        m_drawContext->DrawIndexed(
            m_vertices.data(),
            static_cast<uint32_t>(vertexCount),
            m_indices.data(),
            static_cast<uint32_t>(indexCount),
            AZ::RHI::IndexFormat::Uint32,
            drawSrg);

        ++m_drawCallCount;
        GetImpl()->drawcallCount++;
        GetImpl()->drawvertexCount += vertexCount;
    }

    void AtomRenderer::DrawMaterialSprites(AtomMaterialShader& shader, int32_t spriteCount, int32_t vertexOffset)
    {
        if (m_vertexBuffer == nullptr || m_vertexStride <= 0 || spriteCount <= 0 || vertexOffset < 0)
        {
            return;
        }

        if (!m_materialContextProvider)
        {
            AZ_WarningOnce(LogWindow, false,
                "An Effekseer material batch was submitted but no material draw-context provider is installed; "
                "material nodes are skipped.");
            return;
        }

        AZ::RPI::DynamicDrawContext* context = m_materialContextProvider(shader.GetMaterialShader());
        if (context == nullptr || !context->IsReady())
        {
            AZ_WarningOnce(LogWindow, false,
                "The Effekseer material draw context is not ready; material nodes are skipped.");
            return;
        }

        const bool isRefractionPass = shader.IsRefractionVariant();
        if (isRefractionPass)
        {
            const auto& materialAsset = shader.GetMaterialAsset();
            const size_t backgroundIndex = materialAsset ? materialAsset->m_textures.size() : 0;
            const auto* backgroundTexture = backgroundIndex < m_currentTextures.size()
                ? static_cast<const AtomTexture*>(m_currentTextures[backgroundIndex].Get())
                : nullptr;
            if (backgroundTexture == nullptr || backgroundTexture->GetImageView() == nullptr)
            {
                AZ_WarningOnce(LogWindow, false,
                    "An Effekseer refraction material drew without a captured background; the distortion pass "
                    "is skipped. Refraction needs a render pipeline with the Effekseer background copy pass.");
                return;
            }
        }

        const int32_t cappedSpriteCount = AZStd::min(spriteCount, m_squareMaxCount);
        const int32_t vertexCount = cappedSpriteCount * 4;
        const bool wireframe = GetRenderMode() == Effekseer::RenderMode::Wireframe;

        if (!VertexBufferCovers(m_vertexBuffer, m_vertexStride, vertexCount, vertexOffset))
        {
            return;
        }

        ApplyDrawStates(*context);
        if (isRefractionPass)
        {
            context->SetTarget0BlendState(MakeBlendState(Effekseer::AlphaBlendType::Blend));
        }
        if (wireframe)
        {
            context->SetPrimitiveType(AZ::RHI::PrimitiveTopology::LineList);
        }
        RepackMaterialVertices(vertexCount, vertexOffset,
            shader.GetMaterialAsset() && shader.GetMaterialAsset()->m_isSimpleVertex);
        BuildQuadIndices(m_indices, cappedSpriteCount, wireframe);
        const int32_t indexCount = static_cast<int32_t>(m_indices.size());

        AZ::Data::Instance<AZ::RPI::ShaderResourceGroup> drawSrg = context->NewDrawSrg();
        if (drawSrg.get() == nullptr ||
            !BindMaterialDrawSrg(shader, drawSrg, m_worldToClip, MaterialVsPredefinedOffset, MaterialVsUniformOffset))
        {
            return;
        }

        context->DrawIndexed(
            m_materialVertices.data(),
            static_cast<uint32_t>(vertexCount),
            m_indices.data(),
            static_cast<uint32_t>(indexCount),
            AZ::RHI::IndexFormat::Uint32,
            drawSrg);

        ++m_drawCallCount;
        GetImpl()->drawcallCount++;
        GetImpl()->drawvertexCount += vertexCount;
    }

    void AtomRenderer::RepackMaterialVertices(int32_t vertexCount, int32_t vertexOffset, bool simpleVertex)
    {
        m_materialVertices.resize(static_cast<size_t>(vertexCount));

        const auto* buffer = static_cast<const AtomVertexBuffer*>(m_vertexBuffer.Get());
        if (buffer == nullptr || m_vertexStride <= 0)
        {
            return;
        }

        const AZ::u8* source = buffer->GetData() + static_cast<size_t>(vertexOffset) * m_vertexStride;

        if (simpleVertex)
        {
            for (int32_t i = 0; i < vertexCount; ++i)
            {
                const auto* vertex = reinterpret_cast<const EffekseerRenderer::SimpleVertex*>(
                    source + static_cast<size_t>(i) * m_vertexStride);
                AtomMaterialVertex& out = m_materialVertices[static_cast<size_t>(i)];
                memset(&out, 0, sizeof(out));
                out.m_position[0] = vertex->Pos.X;
                out.m_position[1] = vertex->Pos.Y;
                out.m_position[2] = vertex->Pos.Z;
                memcpy(out.m_color, &vertex->Col, sizeof(out.m_color));
                out.m_uv1[0] = vertex->UV[0];
                out.m_uv1[1] = vertex->UV[1];
            }
            return;
        }

        const bool hasCustomData = m_vertexStride >= static_cast<int32_t>(sizeof(EffekseerRenderer::DynamicVertexWithCustomData));

        for (int32_t i = 0; i < vertexCount; ++i)
        {
            const void* rawVertex = source + static_cast<size_t>(i) * m_vertexStride;
            const auto* vertex = static_cast<const EffekseerRenderer::DynamicVertex*>(rawVertex);

            AtomMaterialVertex& out = m_materialVertices[static_cast<size_t>(i)];
            memset(&out, 0, sizeof(out));

            out.m_position[0] = vertex->Pos.X;
            out.m_position[1] = vertex->Pos.Y;
            out.m_position[2] = vertex->Pos.Z;
            memcpy(out.m_color, &vertex->Col, sizeof(out.m_color));
            memcpy(out.m_normal, &vertex->Normal, sizeof(out.m_normal));
            memcpy(out.m_tangent, &vertex->Tangent, sizeof(out.m_tangent));
            out.m_uv1[0] = vertex->UV[0];
            out.m_uv1[1] = vertex->UV[1];
            out.m_uv2[0] = vertex->UV2[0];
            out.m_uv2[1] = vertex->UV2[1];
            out.m_particleTime[0] = vertex->ParticleTimes[0];
            out.m_particleTime[1] = vertex->ParticleTimes[1];

            if (hasCustomData)
            {
                const auto* withCustomData = static_cast<const EffekseerRenderer::DynamicVertexWithCustomData*>(rawVertex);
                memcpy(out.m_customData1, withCustomData->CustomData1.data(), sizeof(out.m_customData1));
                memcpy(out.m_customData2, withCustomData->CustomData2.data(), sizeof(out.m_customData2));
            }
        }
    }

    bool AtomRenderer::BindMaterialDrawSrg(
        AtomMaterialShader& shader, AZ::Data::Instance<AZ::RPI::ShaderResourceGroup>& outSrg,
        const AZ::Matrix4x4& worldToClip, size_t predefinedOffset, size_t uniformBaseOffset)
    {
        const AtomMaterialShader::SrgIndices* indices = shader.GetSrgIndices();
        const AZ::Data::Asset<EffekseerMaterialAsset>& materialAsset = shader.GetMaterialAsset();
        if (indices == nullptr || !materialAsset.GetId().IsValid() || outSrg.get() == nullptr)
        {
            AZ_Error(LogWindow, !m_loggedMissingMaterialLayout,
                "An Effekseer material shader is missing its expected Draw SRG inputs (m_worldToClip, "
                "m_uvInversed, m_predefined, m_cameraPosition, m_light*). Material nodes will not draw.");
            m_loggedMissingMaterialLayout = true;
            return false;
        }

        const int32_t vsSize = shader.GetVertexConstantBufferSize();
        const int32_t psSize = shader.GetPixelConstantBufferSize();
        const void* vsData = shader.GetVertexConstantBuffer();
        const void* psData = shader.GetPixelConstantBuffer();

        outSrg->SetConstant(indices->m_worldToClip, worldToClip);

        if (indices->m_uvInversed.IsValid())
        {
            outSrg->SetConstant(indices->m_uvInversed,
                ReadFloat4(psData, static_cast<size_t>(psSize), MaterialPsUvInversedOffset));
        }
        if (indices->m_predefined.IsValid())
        {
            AZ::Vector4 predefined = ReadFloat4(vsData, static_cast<size_t>(vsSize), predefinedOffset);
            if (GetImpl()->CurrentHandleUserData != nullptr)
            {
                const auto* playback =
                    static_cast<const EffekseerInstancePlaybackTime*>(GetImpl()->CurrentHandleUserData);
                predefined.SetX(playback->m_playbackSeconds);
            }
            outSrg->SetConstant(indices->m_predefined, predefined);
        }
        if (indices->m_cameraPosition.IsValid())
        {
            outSrg->SetConstant(indices->m_cameraPosition,
                ReadFloat4(psData, static_cast<size_t>(psSize), MaterialPsCameraPositionOffset));
        }
        if (indices->m_lightDirection.IsValid())
        {
            outSrg->SetConstant(indices->m_lightDirection,
                ReadFloat4(psData, static_cast<size_t>(psSize), MaterialPsLightDirectionOffset));
        }
        if (indices->m_lightColor.IsValid())
        {
            outSrg->SetConstant(indices->m_lightColor,
                ReadFloat4(psData, static_cast<size_t>(psSize), MaterialPsLightDirectionOffset + 16));
        }
        if (indices->m_lightAmbient.IsValid())
        {
            outSrg->SetConstant(indices->m_lightAmbient,
                ReadFloat4(psData, static_cast<size_t>(psSize), MaterialPsLightDirectionOffset + 32));
        }

        for (size_t index = 0; index < indices->m_uniforms.size(); ++index)
        {
            if (!indices->m_uniforms[index].IsValid())
            {
                continue;
            }
            outSrg->SetConstant(
                indices->m_uniforms[index],
                ReadFloat4(vsData, static_cast<size_t>(vsSize), uniformBaseOffset + 16 * index));
        }

        const size_t gradientBase = uniformBaseOffset + 16 * indices->m_uniforms.size();
        for (size_t index = 0; index < indices->m_gradientConstants.size(); ++index)
        {
            if (!indices->m_gradientConstants[index].IsValid())
            {
                continue;
            }
            outSrg->SetConstant(
                indices->m_gradientConstants[index],
                ReadFloat4(vsData, static_cast<size_t>(vsSize), gradientBase + 16 * index));
        }

        for (size_t index = 0; index < indices->m_textures.size(); ++index)
        {
            if (!indices->m_textures[index].IsValid() || index >= materialAsset->m_textures.size())
            {
                continue;
            }

            auto* texture = index < m_currentTextures.size()
                ? static_cast<AtomTexture*>(m_currentTextures[index].Get())
                : nullptr;
            if (texture == nullptr || texture->GetImageView() == nullptr)
            {
                continue;
            }

            outSrg->SetImageView(indices->m_textures[index], texture->GetImageView());
            if (indices->m_samplers[index].IsValid())
            {
                const auto wrap = static_cast<Effekseer::TextureWrapType>(materialAsset->m_textures[index].m_wrap);
                outSrg->SetSampler(
                    indices->m_samplers[index], MakeSamplerState(Effekseer::TextureFilterType::Linear, wrap));
            }
        }

        if (indices->m_cameraToView.IsValid())
        {
            outSrg->SetConstant(indices->m_cameraToView, m_view);
        }
        if (indices->m_background.IsValid())
        {
            const size_t backgroundIndex = materialAsset->m_textures.size();
            auto* backgroundTexture = backgroundIndex < m_currentTextures.size()
                ? static_cast<AtomTexture*>(m_currentTextures[backgroundIndex].Get())
                : nullptr;
            if (backgroundTexture != nullptr && backgroundTexture->GetImageView() != nullptr)
            {
                outSrg->SetImageView(indices->m_background, backgroundTexture->GetImageView());
                if (indices->m_backgroundSampler.IsValid())
                {
                    outSrg->SetSampler(
                        indices->m_backgroundSampler,
                        MakeSamplerState(Effekseer::TextureFilterType::Linear, Effekseer::TextureWrapType::Clamp));
                }
            }
        }

        outSrg->Compile();
        return true;
    }

    void AtomRenderer::RepackModelVertices(int32_t vertexCount, int32_t vertexOffset)
    {
        m_modelVertices.clear();

        const auto* buffer = static_cast<const AtomVertexBuffer*>(m_vertexBuffer.Get());
        if (buffer == nullptr || vertexCount <= 0)
        {
            return;
        }

        if (m_vertexStride != static_cast<int32_t>(sizeof(Effekseer::Model::Vertex)))
        {
            AZ_WarningOnce(LogWindow, false,
                "Effekseer supplied model vertices with a stride of %d bytes; %zu was expected. The batch is skipped.",
                m_vertexStride, sizeof(Effekseer::Model::Vertex));
            return;
        }

        const size_t sourceBytes = static_cast<size_t>(sizeof(Effekseer::Model::Vertex)) * static_cast<size_t>(vertexCount);
        const size_t offsetBytes = static_cast<size_t>(sizeof(Effekseer::Model::Vertex)) * static_cast<size_t>(vertexOffset);
        if (offsetBytes + sourceBytes > static_cast<size_t>(buffer->GetSize()))
        {
            AZ_WarningOnce(LogWindow, false,
                "Effekseer asked to draw %d model vertices at offset %d but the vertex buffer holds only %d bytes. "
                "The batch is skipped.", vertexCount, vertexOffset, buffer->GetSize());
            return;
        }

        m_modelVertices.resize(static_cast<size_t>(vertexCount));
        const auto* source = reinterpret_cast<const Effekseer::Model::Vertex*>(buffer->GetData() + offsetBytes);
        for (int32_t i = 0; i < vertexCount; ++i)
        {
            const Effekseer::Model::Vertex& in = source[i];
            AtomModelVertex& out = m_modelVertices[static_cast<size_t>(i)];

            out.m_position[0] = in.Position.X;
            out.m_position[1] = in.Position.Y;
            out.m_position[2] = in.Position.Z;

            out.m_normal[0] = in.Normal.X;
            out.m_normal[1] = in.Normal.Y;
            out.m_normal[2] = in.Normal.Z;

            out.m_uv[0] = in.UV1.X;
            out.m_uv[1] = in.UV1.Y;

            out.m_color[0] = in.VColor.R;
            out.m_color[1] = in.VColor.G;
            out.m_color[2] = in.VColor.B;
            out.m_color[3] = in.VColor.A;
        }
    }

    bool AtomRenderer::DecodeModelUniforms(AtomModelDrawUniforms& outUniforms) const
    {
        if (m_currentShader == nullptr)
        {
            return false;
        }

        const void* vertexConstants = m_currentShader->GetVertexConstantBuffer();
        if (vertexConstants == nullptr)
        {
            return false;
        }

        switch (m_currentShader->GetType())
        {
        case EffekseerRenderer::RendererShaderType::AdvancedLit:
        case EffekseerRenderer::RendererShaderType::AdvancedUnlit:
            StoreModelConstants<EffekseerRenderer::ModelRendererAdvancedVertexConstantBuffer<1>>(
                vertexConstants, outUniforms);
            break;
        default:
            StoreModelConstants<EffekseerRenderer::ModelRendererVertexConstantBuffer<1>>(vertexConstants, outUniforms);
            break;
        }

        outUniforms.m_lit = m_currentShader->IsLit();
        return true;
    }

    void AtomRenderer::CacheModelShaderInputIndices(AZ::Data::Instance<AZ::RPI::ShaderResourceGroup>& srg)
    {
        m_modelWorldToClipIndex = srg->FindShaderInputConstantIndex(AZ::Name("m_worldToClip"));
        m_modelToWorldIndex = srg->FindShaderInputConstantIndex(AZ::Name("m_modelToWorld"));
        m_modelUvRectIndex = srg->FindShaderInputConstantIndex(AZ::Name("m_uvRect"));
        m_modelColorIndex = srg->FindShaderInputConstantIndex(AZ::Name("m_color"));
        m_modelModeIndex = srg->FindShaderInputConstantIndex(AZ::Name("m_mode"));
        m_modelLightDirectionIndex = srg->FindShaderInputConstantIndex(AZ::Name("m_lightDirection"));
        m_modelLightColorIndex = srg->FindShaderInputConstantIndex(AZ::Name("m_lightColor"));
        m_modelLightAmbientIndex = srg->FindShaderInputConstantIndex(AZ::Name("m_lightAmbient"));
        m_modelTextureIndex = srg->FindShaderInputImageIndex(AZ::Name("m_texture"));
        m_modelSamplerIndex = srg->FindShaderInputSamplerIndex(AZ::Name("m_sampler"));

        m_modelSrgIndicesValid =
            m_modelWorldToClipIndex.IsValid() && m_modelToWorldIndex.IsValid() &&
            m_modelUvRectIndex.IsValid() && m_modelColorIndex.IsValid() && m_modelModeIndex.IsValid() &&
            m_modelLightDirectionIndex.IsValid() && m_modelLightColorIndex.IsValid() &&
            m_modelLightAmbientIndex.IsValid() && m_modelTextureIndex.IsValid();

        if (!m_modelSrgIndicesValid && !m_loggedMissingModelLayout)
        {
            m_loggedMissingModelLayout = true;
            const AZ::RHI::ShaderResourceGroupLayout* layout = srg->GetLayout();
            AZ_Error(LogWindow, false,
                "The Effekseer model shader does not expose the expected inputs (m_worldToClip, m_modelToWorld, "
                "m_uvRect, m_color, m_lightDirection, m_lightColor, m_lightAmbient, m_mode, m_texture). Model "
                "particles cannot be drawn. Draw SRG layout '%s':",
                layout != nullptr ? layout->GetName().GetCStr() : "(null)");
            DumpSrgLayoutInputs(layout);
        }
    }

    bool AtomRenderer::BindModelDrawSrg(
        const AtomModelDrawUniforms& uniforms,
        const AZ::Matrix4x4& worldToClip,
        const AZ::Matrix4x4& modelToWorld,
        AZ::Data::Instance<AZ::RPI::ShaderResourceGroup>& outSrg)
    {
        if (m_modelDrawContext == nullptr)
        {
            return false;
        }

        const AZ::Data::Instance<AZ::RPI::Shader>& shader = m_modelDrawContext->GetShader();
        if (shader.get() == nullptr)
        {
            return false;
        }

        const AZ::RHI::Ptr<AZ::RHI::ShaderResourceGroupLayout>& drawLayout =
            shader->FindShaderResourceGroupLayout(AZ::RPI::SrgBindingSlot::Draw);
        if (drawLayout.get() == nullptr)
        {
            if (!m_loggedMissingModelLayout)
            {
                m_loggedMissingModelLayout = true;
                AZ_Error(LogWindow, false,
                    "The Effekseer model shader '%s' has no Draw SRG layout; model particles cannot be drawn.",
                    shader->GetAsset().GetHint().c_str());
            }
            return false;
        }

        outSrg = m_modelDrawContext->NewDrawSrg();
        if (outSrg.get() == nullptr)
        {
            return false;
        }

        if (!m_modelSrgIndicesValid)
        {
            CacheModelShaderInputIndices(outSrg);
            if (!m_modelSrgIndicesValid)
            {
                return false;
            }
        }

        auto* atomTexture = static_cast<AtomTexture*>(m_currentTexture.Get());
        if (atomTexture == nullptr || atomTexture->GetImageView() == nullptr)
        {
            AZ_WarningOnce(LogWindow, false,
                "A model particle has no texture bound in slot 0 (the model node and its effect have no "
                "colour image). The batch is skipped.");
            return false;
        }

        outSrg->SetConstant(m_modelWorldToClipIndex, worldToClip);
        outSrg->SetConstant(m_modelToWorldIndex, modelToWorld);
        outSrg->SetConstant(m_modelUvRectIndex, AZ::Vector4(
            uniforms.m_uvRect[0], uniforms.m_uvRect[1], uniforms.m_uvRect[2], uniforms.m_uvRect[3]));
        outSrg->SetConstant(m_modelColorIndex, AZ::Vector4(
            uniforms.m_color[0], uniforms.m_color[1], uniforms.m_color[2], uniforms.m_color[3]));
        outSrg->SetConstant(m_modelLightDirectionIndex, AZ::Vector4(
            uniforms.m_lightDirection[0], uniforms.m_lightDirection[1],
            uniforms.m_lightDirection[2], uniforms.m_lightDirection[3]));
        outSrg->SetConstant(m_modelLightColorIndex, AZ::Vector4(
            uniforms.m_lightColor[0], uniforms.m_lightColor[1], uniforms.m_lightColor[2], uniforms.m_lightColor[3]));
        outSrg->SetConstant(m_modelLightAmbientIndex, AZ::Vector4(
            uniforms.m_lightAmbient[0], uniforms.m_lightAmbient[1],
            uniforms.m_lightAmbient[2], uniforms.m_lightAmbient[3]));
        outSrg->SetConstant(m_modelModeIndex, AZ::Vector4(uniforms.m_lit ? 1.0f : 0.0f, 0.0f, 0.0f, 0.0f));

        outSrg->SetImageView(m_modelTextureIndex, atomTexture->GetImageView());

        const EffekseerRenderer::RenderStateBase::State& state = m_renderState->GetActiveState();
        if (m_modelSamplerIndex.IsValid())
        {
            outSrg->SetSampler(
                m_modelSamplerIndex,
                MakeSamplerState(state.TextureFilterTypes[0], state.TextureWrapTypes[0]));
        }

        outSrg->Compile();
        return true;
    }

    void AtomRenderer::DrawPolygon(int32_t vertexCount, int32_t indexCount)
    {
        if (!ShouldDrawCurrentBatch())
        {
            return;
        }

        if (m_modelDrawContext == nullptr || !m_modelDrawContext->IsReady())
        {
            AZ_WarningOnce(LogWindow, false,
                "Effekseer is drawing a model particle but no model draw context is bound to the pass. Model "
                "particles will not be drawn until the model shader cooks and the pass initialises.");
            return;
        }

        if (m_currentShader == nullptr || m_vertexBuffer == nullptr || m_modelIndexBuffer == nullptr)
        {
            return;
        }

        if (vertexCount <= 0 || indexCount <= 0)
        {
            return;
        }

        const auto* indexBuffer = static_cast<const AtomIndexBuffer*>(m_modelIndexBuffer.Get());
        const size_t indexBytes = sizeof(AZ::u32) * static_cast<size_t>(indexCount);
        if (indexBuffer == nullptr || static_cast<size_t>(indexBuffer->GetSize()) < indexBytes)
        {
            AZ_WarningOnce(LogWindow, false,
                "Effekseer asked to draw %d model indices but the index buffer holds %d bytes. The batch is skipped.",
                indexCount, indexBuffer != nullptr ? indexBuffer->GetSize() : 0);
            return;
        }

        if (m_currentShader->IsMaterialShader())
        {
            DrawPolygonWithMaterial(vertexCount, indexCount);
            return;
        }

        AtomModelDrawUniforms uniforms;
        if (!DecodeModelUniforms(uniforms))
        {
            return;
        }

        const AZ::Matrix4x4 modelToWorld = ToO3DEMatrix(uniforms.m_modelToWorld);
        const AZ::Matrix4x4 worldToClip = ComposeModelWorldToClip(uniforms.m_cameraProjection, uniforms.m_modelToWorld);

        RepackModelVertices(vertexCount, 0);
        if (m_modelVertices.empty())
        {
            return;
        }

        m_indices.resize(static_cast<size_t>(indexCount));
        memcpy(m_indices.data(), indexBuffer->GetData(), indexBytes);

        ApplyDrawStates(*m_modelDrawContext);

        if (GetRenderMode() == Effekseer::RenderMode::Wireframe)
        {
            m_modelDrawContext->SetPrimitiveType(AZ::RHI::PrimitiveTopology::LineList);
        }

        AZ::Data::Instance<AZ::RPI::ShaderResourceGroup> drawSrg;
        if (!BindModelDrawSrg(uniforms, worldToClip, modelToWorld, drawSrg))
        {
            return;
        }

        m_modelDrawContext->DrawIndexed(
            m_modelVertices.data(),
            static_cast<uint32_t>(m_modelVertices.size()),
            m_indices.data(),
            static_cast<uint32_t>(m_indices.size()),
            AZ::RHI::IndexFormat::Uint32,
            drawSrg);

        ++m_drawCallCount;
        GetImpl()->drawcallCount++;
        GetImpl()->drawvertexCount += vertexCount;
    }

    void AtomRenderer::DrawPolygonWithMaterial(int32_t vertexCount, int32_t indexCount)
    {
        auto& shader = *static_cast<AtomMaterialShader*>(m_currentShader);
        if (!m_materialContextProvider)
        {
            AZ_WarningOnce(LogWindow, false,
                "An Effekseer material model node was submitted but no material draw-context provider is "
                "installed; it is skipped.");
            return;
        }

        AZ::RPI::DynamicDrawContext* context = m_materialContextProvider(shader.GetMaterialShader());
        if (context == nullptr || !context->IsReady())
        {
            AZ_WarningOnce(LogWindow, false,
                "The Effekseer material draw context is not ready; material model nodes are skipped.");
            return;
        }

        const void* vsData = shader.GetVertexConstantBuffer();
        const auto* buffer = static_cast<const AtomVertexBuffer*>(m_vertexBuffer.Get());
        if (vsData == nullptr || buffer == nullptr ||
            buffer->GetSize() < vertexCount * m_vertexStride)
        {
            return;
        }

        Effekseer::Matrix44 cameraMatrix;
        Effekseer::Matrix44 modelMatrix;
        memcpy(&cameraMatrix, vsData, sizeof(cameraMatrix));
        memcpy(&modelMatrix, static_cast<const char*>(vsData) + MaterialModelVsModelMatrixOffset, sizeof(modelMatrix));
        const AZ::Matrix4x4 modelToWorld = ToO3DEMatrix(modelMatrix);
        const AZ::Matrix4x4 worldToClip = ToO3DEMatrix(cameraMatrix);

        const float* vcb = static_cast<const float*>(vsData);
        const float* uvRect = vcb + MaterialModelVsModelUVOffset / sizeof(float);
        const float* modelColor = vcb + MaterialModelVsModelColorOffset / sizeof(float);
        const float* particleTime = vcb + MaterialModelVsParticleTimeOffset / sizeof(float);

        const auto& materialAsset = shader.GetMaterialAsset();
        const bool hasCustom1 = materialAsset && materialAsset->m_customData1Count > 0;
        const bool hasCustom2 = materialAsset && materialAsset->m_customData2Count > 0;

        const AZ::u8* source = buffer->GetData();
        m_materialVertices.resize(static_cast<size_t>(vertexCount));
        for (int32_t i = 0; i < vertexCount; ++i)
        {
            const auto* vertex =
                reinterpret_cast<const Effekseer::Model::Vertex*>(source + static_cast<size_t>(i) * m_vertexStride);
            AtomMaterialVertex& out = m_materialVertices[static_cast<size_t>(i)];
            memset(&out, 0, sizeof(out));

            const AZ::Vector3 position =
                modelToWorld * AZ::Vector3(vertex->Position.X, vertex->Position.Y, vertex->Position.Z);
            out.m_position[0] = position.GetX();
            out.m_position[1] = position.GetY();
            out.m_position[2] = position.GetZ();

            out.m_color[0] = static_cast<AZ::u8>(AZStd::clamp(static_cast<int>(vertex->VColor.R * modelColor[0]), 0, 255));
            out.m_color[1] = static_cast<AZ::u8>(AZStd::clamp(static_cast<int>(vertex->VColor.G * modelColor[1]), 0, 255));
            out.m_color[2] = static_cast<AZ::u8>(AZStd::clamp(static_cast<int>(vertex->VColor.B * modelColor[2]), 0, 255));
            out.m_color[3] = static_cast<AZ::u8>(AZStd::clamp(static_cast<int>(vertex->VColor.A * modelColor[3]), 0, 255));

            const AZ::Vector3 normal = modelToWorld
                .Multiply3x3(AZ::Vector3(vertex->Normal.X, vertex->Normal.Y, vertex->Normal.Z)).GetNormalizedSafe();
            out.m_normal[0] = static_cast<AZ::u8>(AZStd::clamp(static_cast<int>(normal.GetX() * 127.5f + 127.5f), 0, 255));
            out.m_normal[1] = static_cast<AZ::u8>(AZStd::clamp(static_cast<int>(normal.GetY() * 127.5f + 127.5f), 0, 255));
            out.m_normal[2] = static_cast<AZ::u8>(AZStd::clamp(static_cast<int>(normal.GetZ() * 127.5f + 127.5f), 0, 255));
            out.m_normal[3] = 255;

            const AZ::Vector3 tangent = modelToWorld
                .Multiply3x3(AZ::Vector3(vertex->Tangent.X, vertex->Tangent.Y, vertex->Tangent.Z)).GetNormalizedSafe();
            out.m_tangent[0] = static_cast<AZ::u8>(AZStd::clamp(static_cast<int>(tangent.GetX() * 127.5f + 127.5f), 0, 255));
            out.m_tangent[1] = static_cast<AZ::u8>(AZStd::clamp(static_cast<int>(tangent.GetY() * 127.5f + 127.5f), 0, 255));
            out.m_tangent[2] = static_cast<AZ::u8>(AZStd::clamp(static_cast<int>(tangent.GetZ() * 127.5f + 127.5f), 0, 255));
            out.m_tangent[3] = 255;

            out.m_uv1[0] = uvRect[0] + vertex->UV1.X * uvRect[2];
            out.m_uv1[1] = uvRect[1] + vertex->UV1.Y * uvRect[3];
            out.m_uv2[0] = uvRect[0] + vertex->UV2.X * uvRect[2];
            out.m_uv2[1] = uvRect[1] + vertex->UV2.Y * uvRect[3];
            out.m_particleTime[0] = particleTime[0];
            out.m_particleTime[1] = particleTime[1];

            if (hasCustom1)
            {
                memcpy(out.m_customData1, static_cast<const char*>(vsData) + MaterialModelVsUniformBase, sizeof(out.m_customData1));
            }
            if (hasCustom2)
            {
                memcpy(out.m_customData2,
                    static_cast<const char*>(vsData) + MaterialModelVsUniformBase + (hasCustom1 ? 16 : 0),
                    sizeof(out.m_customData2));
            }
        }

        const auto* indexBuffer = static_cast<const AtomIndexBuffer*>(m_modelIndexBuffer.Get());
        m_indices.resize(static_cast<size_t>(indexCount));
        memcpy(m_indices.data(), indexBuffer->GetData(), sizeof(AZ::u32) * static_cast<size_t>(indexCount));

        ApplyDrawStates(*context);
        if (GetRenderMode() == Effekseer::RenderMode::Wireframe)
        {
            context->SetPrimitiveType(AZ::RHI::PrimitiveTopology::LineList);
        }

        const size_t uniformBase =
            MaterialModelVsUniformBase + (hasCustom1 ? 16 : 0) + (hasCustom2 ? 16 : 0);
        AZ::Data::Instance<AZ::RPI::ShaderResourceGroup> drawSrg = context->NewDrawSrg();
        if (drawSrg.get() == nullptr ||
            !BindMaterialDrawSrg(shader, drawSrg, worldToClip, MaterialModelVsPredefinedOffset, uniformBase))
        {
            return;
        }

        context->DrawIndexed(
            m_materialVertices.data(), static_cast<uint32_t>(vertexCount),
            m_indices.data(), static_cast<uint32_t>(indexCount),
            AZ::RHI::IndexFormat::Uint32, drawSrg);

        ++m_drawCallCount;
        GetImpl()->drawcallCount++;
        GetImpl()->drawvertexCount += vertexCount;
    }

    void AtomRenderer::DrawPolygonInstanced(int32_t vertexCount, int32_t indexCount, int32_t instanceCount)
    {
        AZ_WarningOnce(LogWindow, false,
            "Effekseer requested an instanced model draw (%d instances, %d vertices, %d indices); instancing is "
            "not implemented, so the batch is skipped. ModelRendererVertexType::Single renders one particle per "
            "draw instead.", instanceCount, vertexCount, indexCount);
    }

    int AtomRenderer::GetRef()
    {
        return Effekseer::ReferenceObject::GetRef();
    }

    int AtomRenderer::AddRef()
    {
        return Effekseer::ReferenceObject::AddRef();
    }

    int AtomRenderer::Release()
    {
        return Effekseer::ReferenceObject::Release();
    }
}
