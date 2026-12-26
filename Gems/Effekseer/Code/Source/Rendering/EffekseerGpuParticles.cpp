/*
 * Copyright (c) Contributors to the Open 3D Engine Project.
 * For complete copyright and license terms please see the LICENSE at the root of this distribution.
 *
 * SPDX-License-Identifier: Apache-2.0 OR MIT
 *
 */

#include <Rendering/EffekseerGpuParticles.h>
#include <Rendering/EffekseerAtomRenderer.h>

#include <AzCore/Asset/AssetCommon.h>
#include <AzCore/Asset/AssetManagerBus.h>
#include <AzCore/Casting/numeric_cast.h>
#include <AzCore/Debug/Trace.h>
#include <AzCore/Name/Name.h>
#include <AzCore/std/containers/array.h>
#include <AzCore/std/containers/unordered_map.h>

#include <Atom/RHI/BufferView.h>
#include <Atom/RHI/CommandList.h>
#include <Atom/RHI/DispatchItem.h>
#include <Atom/RHI/DrawItem.h>
#include <Atom/RHI/FrameGraphExecuteContext.h>
#include <Atom/RHI/FrameGraphInterface.h>
#include <Atom/RHI/GeometryView.h>
#include <Atom/RHI/Image.h>
#include <Atom/RHI/ImagePool.h>
#include <Atom/RHI/ImageView.h>
#include <Atom/RHI/ShaderResourceGroup.h>
#include <Atom/RHI.Reflect/ImageDescriptor.h>
#include <Atom/RHI.Reflect/ImagePoolDescriptor.h>
#include <Atom/RHI.Reflect/ImageViewDescriptor.h>
#include <Atom/RHI.Reflect/IndexFormat.h>
#include <Atom/RHI.Reflect/InputStreamLayout.h>
#include <Atom/RHI/PipelineStateDescriptor.h>
#include <Atom/RHI.Reflect/RenderStates.h>
#include <Atom/RHI.Reflect/SamplerState.h>
#include <Atom/RHI.Reflect/ShaderSemantic.h>
#include <Atom/RPI.Public/Buffer/Buffer.h>
#include <Atom/RPI.Public/Buffer/BufferSystemInterface.h>
#include <Atom/RPI.Public/DynamicDraw/DynamicBuffer.h>
#include <Atom/RPI.Public/DynamicDraw/DynamicDrawInterface.h>
#include <Atom/RPI.Public/PipelineState.h>
#include <Atom/RPI.Public/Pass/RenderPass.h>
#include <Atom/RPI.Public/Shader/Shader.h>
#include <Atom/RPI.Public/Shader/ShaderResourceGroup.h>
#include <Atom/RPI.Public/Shader/ShaderVariant.h>
#include <Atom/RPI.Reflect/Shader/ShaderAsset.h>

namespace EffekseerGem::Rendering
{
    namespace
    {
        constexpr const char* LogWindow = "Effekseer";

        constexpr const char* ClearShaderPath = "Shaders/Effekseer/EffekseerGpuClear.azshader";
        constexpr const char* SpawnShaderPath = "Shaders/Effekseer/EffekseerGpuSpawn.azshader";
        constexpr const char* UpdateShaderPath = "Shaders/Effekseer/EffekseerGpuUpdate.azshader";
        constexpr const char* RenderShaderPath = "Shaders/Effekseer/EffekseerGpuRender.azshader";
        constexpr int ShaderAssetCount = 4;
        constexpr const char* ComputeSrgName = "DispatchSrg";
        constexpr const char* RenderSrgName = "DrawSrg";

        constexpr size_t SrgRingSlots = 3;

        constexpr AZ::u32 MaxDispatchesPerFrame = 1024;

        AZ::RHI::Format MapTextureFormat(Effekseer::Backend::TextureFormatType format)
        {
            switch (format)
            {
            case Effekseer::Backend::TextureFormatType::R8G8B8A8_UNORM:
                return AZ::RHI::Format::R8G8B8A8_UNORM;
            case Effekseer::Backend::TextureFormatType::B8G8R8A8_UNORM:
                return AZ::RHI::Format::B8G8R8A8_UNORM;
            case Effekseer::Backend::TextureFormatType::R8G8B8A8_UNORM_SRGB:
                return AZ::RHI::Format::R8G8B8A8_UNORM_SRGB;
            case Effekseer::Backend::TextureFormatType::B8G8R8A8_UNORM_SRGB:
                return AZ::RHI::Format::B8G8R8A8_UNORM_SRGB;
            case Effekseer::Backend::TextureFormatType::R16G16B16A16_FLOAT:
                return AZ::RHI::Format::R16G16B16A16_FLOAT;
            case Effekseer::Backend::TextureFormatType::R32G32B32A32_FLOAT:
                return AZ::RHI::Format::R32G32B32A32_FLOAT;
            default:
                return AZ::RHI::Format::Unknown;
            }
        }

        AZ::RHI::Format MapVertexFormat(Effekseer::Backend::VertexLayoutFormat format)
        {
            switch (format)
            {
            case Effekseer::Backend::VertexLayoutFormat::R32_FLOAT:
                return AZ::RHI::Format::R32_FLOAT;
            case Effekseer::Backend::VertexLayoutFormat::R32G32_FLOAT:
                return AZ::RHI::Format::R32G32_FLOAT;
            case Effekseer::Backend::VertexLayoutFormat::R32G32B32_FLOAT:
                return AZ::RHI::Format::R32G32B32_FLOAT;
            case Effekseer::Backend::VertexLayoutFormat::R32G32B32A32_FLOAT:
                return AZ::RHI::Format::R32G32B32A32_FLOAT;
            case Effekseer::Backend::VertexLayoutFormat::R8G8B8A8_UNORM:
                return AZ::RHI::Format::R8G8B8A8_UNORM;
            case Effekseer::Backend::VertexLayoutFormat::R8G8B8A8_UINT:
                return AZ::RHI::Format::R8G8B8A8_UINT;
            default:
                return AZ::RHI::Format::Unknown;
            }
        }

        AZ::RHI::SamplerState MakeSampler(
            Effekseer::Backend::TextureWrapType wrap, Effekseer::Backend::TextureSamplingType sampling)
        {
            const AZ::RHI::FilterMode filter = (sampling == Effekseer::Backend::TextureSamplingType::Linear)
                ? AZ::RHI::FilterMode::Linear
                : AZ::RHI::FilterMode::Point;
            AZ::RHI::AddressMode address = AZ::RHI::AddressMode::Wrap;
            switch (wrap)
            {
            case Effekseer::Backend::TextureWrapType::Clamp:
                address = AZ::RHI::AddressMode::Clamp;
                break;
            case Effekseer::Backend::TextureWrapType::Mirror:
                address = AZ::RHI::AddressMode::Mirror;
                break;
            case Effekseer::Backend::TextureWrapType::Repeat:
            default:
                address = AZ::RHI::AddressMode::Wrap;
                break;
            }
            return AZ::RHI::SamplerState::Create(filter, filter, address);
        }

        AZ::RHI::BlendFactor MapBlendFunc(Effekseer::Backend::BlendFuncType func)
        {
            switch (func)
            {
            case Effekseer::Backend::BlendFuncType::Zero:
                return AZ::RHI::BlendFactor::Zero;
            case Effekseer::Backend::BlendFuncType::One:
                return AZ::RHI::BlendFactor::One;
            case Effekseer::Backend::BlendFuncType::SrcColor:
                return AZ::RHI::BlendFactor::ColorSource;
            case Effekseer::Backend::BlendFuncType::OneMinusSrcColor:
                return AZ::RHI::BlendFactor::ColorSourceInverse;
            case Effekseer::Backend::BlendFuncType::SrcAlpha:
                return AZ::RHI::BlendFactor::AlphaSource;
            case Effekseer::Backend::BlendFuncType::OneMinusSrcAlpha:
                return AZ::RHI::BlendFactor::AlphaSourceInverse;
            case Effekseer::Backend::BlendFuncType::DstAlpha:
                return AZ::RHI::BlendFactor::AlphaDest;
            case Effekseer::Backend::BlendFuncType::OneMinusDstAlpha:
                return AZ::RHI::BlendFactor::AlphaDestInverse;
            case Effekseer::Backend::BlendFuncType::DstColor:
                return AZ::RHI::BlendFactor::ColorDest;
            case Effekseer::Backend::BlendFuncType::OneMinusDstColor:
            default:
                return AZ::RHI::BlendFactor::ColorDestInverse;
            }
        }

        AZ::RHI::BlendOp MapBlendEquation(Effekseer::Backend::BlendEquationType equation)
        {
            switch (equation)
            {
            case Effekseer::Backend::BlendEquationType::Add:
                return AZ::RHI::BlendOp::Add;
            case Effekseer::Backend::BlendEquationType::Sub:
                return AZ::RHI::BlendOp::Subtract;
            case Effekseer::Backend::BlendEquationType::ReverseSub:
                return AZ::RHI::BlendOp::SubtractReverse;
            case Effekseer::Backend::BlendEquationType::Min:
                return AZ::RHI::BlendOp::Minimum;
            case Effekseer::Backend::BlendEquationType::Max:
            default:
                return AZ::RHI::BlendOp::Maximum;
            }
        }

        AZ::RHI::CullMode MapCull(Effekseer::Backend::CullingType culling)
        {
            switch (culling)
            {
            case Effekseer::Backend::CullingType::Clockwise:
                return AZ::RHI::CullMode::Front;
            case Effekseer::Backend::CullingType::CounterClockwise:
                return AZ::RHI::CullMode::Back;
            case Effekseer::Backend::CullingType::DoubleSide:
            default:
                return AZ::RHI::CullMode::None;
            }
        }

        class AtomGpuUniformBuffer final : public Effekseer::Backend::UniformBuffer
        {
        public:
            AtomGpuUniformBuffer(int32_t size, const void* initialData)
                : m_data(static_cast<size_t>(size), 0)
            {
                if (initialData != nullptr)
                {
                    memcpy(m_data.data(), initialData, static_cast<size_t>(size));
                }
            }

            void Update(const void* data, int32_t size, int32_t offset)
            {
                if (data == nullptr || offset < 0 || size <= 0 ||
                    static_cast<size_t>(offset) + static_cast<size_t>(size) > m_data.size())
                {
                    return;
                }
                memcpy(m_data.data() + offset, data, static_cast<size_t>(size));
            }

            const AZ::u8* GetData() const { return m_data.data(); }
            int32_t GetSize() const { return aznumeric_cast<int32_t>(m_data.size()); }

        private:
            AZStd::vector<AZ::u8> m_data;
        };

        class AtomGpuStorageBuffer final : public Effekseer::Backend::StorageBuffer
        {
        public:
            explicit AtomGpuStorageBuffer(AZ::Data::Instance<AZ::RPI::Buffer> buffer)
                : m_buffer(AZStd::move(buffer))
            {
            }

            const AZ::RHI::BufferView* GetView() const
            {
                return m_buffer ? m_buffer->GetBufferView() : nullptr;
            }

        private:
            AZ::Data::Instance<AZ::RPI::Buffer> m_buffer;
        };

        class AtomGpuTexture final : public Effekseer::Backend::Texture
        {
        public:
            void Init(
                const Effekseer::Backend::TextureParameter& param,
                AZ::RHI::Ptr<AZ::RHI::ImagePool> pool,
                AZ::RHI::Ptr<AZ::RHI::Image> image,
                AZ::RHI::Ptr<AZ::RHI::ImageView> view)
            {
                param_ = param;
                m_pool = AZStd::move(pool);
                m_image = AZStd::move(image);
                m_view = AZStd::move(view);
            }

            const AZ::RHI::ImageView* GetView() const { return m_view ? m_view.get() : nullptr; }

        private:
            AZ::RHI::Ptr<AZ::RHI::ImagePool> m_pool;
            AZ::RHI::Ptr<AZ::RHI::Image> m_image;
            AZ::RHI::Ptr<AZ::RHI::ImageView> m_view;
        };

        class AtomGpuVertexLayout final : public Effekseer::Backend::VertexLayout
        {
        public:
            struct Channel
            {
                AZ::RHI::ShaderSemantic m_semantic;
                AZ::RHI::Format m_format = AZ::RHI::Format::Unknown;
                AZ::u32 m_byteOffset = 0;
            };

            AZStd::vector<Channel> m_channels;
            AZ::u32 m_stride = 0;
        };

        class AtomGpuShader final : public Effekseer::Backend::Shader
        {
        public:
            AtomGpuShader(
                AZ::Data::Instance<AZ::RPI::Shader> shader,
                AZ::Data::Asset<AZ::RPI::ShaderAsset> asset,
                bool isCompute)
                : m_shader(AZStd::move(shader))
                , m_asset(AZStd::move(asset))
                , m_isCompute(isCompute)
            {
            }

            const AZ::Data::Instance<AZ::RPI::Shader>& GetShader() const { return m_shader; }
            const AZ::Data::Asset<AZ::RPI::ShaderAsset>& GetAsset() const { return m_asset; }
            bool IsCompute() const { return m_isCompute; }

        private:
            AZ::Data::Instance<AZ::RPI::Shader> m_shader;
            AZ::Data::Asset<AZ::RPI::ShaderAsset> m_asset;
            bool m_isCompute = false;
        };

        class AtomGpuPipeline final : public Effekseer::Backend::PipelineState
        {
        public:
            static Effekseer::RefPtr<AtomGpuPipeline> CreateCompute(const AtomGpuShader& shader)
            {
                AZ::RHI::PipelineStateDescriptorForDispatch descriptor;
                shader.GetShader()->GetDefaultVariant().ConfigurePipelineState(
                    descriptor, shader.GetShader()->GetDefaultShaderOptions());
                const AZ::RHI::PipelineState* state = shader.GetShader()->AcquirePipelineState(descriptor);
                if (state == nullptr)
                {
                    return nullptr;
                }

                Effekseer::RefPtr<AtomGpuPipeline> pipeline = Effekseer::MakeRefPtr<AtomGpuPipeline>();
                pipeline->m_computeState = state;
                return pipeline;
            }

            static Effekseer::RefPtr<AtomGpuPipeline> CreateGraphics(
                const Effekseer::Backend::PipelineStateParameter& param,
                const AtomGpuShader& shader,
                const AtomGpuVertexLayout& vertexLayout)
            {
                Effekseer::RefPtr<AtomGpuPipeline> pipeline = Effekseer::MakeRefPtr<AtomGpuPipeline>();
                pipeline->m_param = param;
                pipeline->m_shader = &shader;
                pipeline->m_vertexLayout = &vertexLayout;
                return pipeline;
            }

            const AZ::RHI::PipelineState* GetComputeState() const { return m_computeState; }
            const AtomGpuShader* GetShader() const { return m_shader; }

            const AZ::RHI::PipelineState* GetGraphicsState(AZ::RPI::RenderPass* pass, bool depthIsReversed)
            {
                const AZ::u64 key = reinterpret_cast<AZ::u64>(pass) ^ (depthIsReversed ? 1ull : 0ull);
                const auto found = m_graphicsCache.find(key);
                if (found != m_graphicsCache.end())
                {
                    return found->second.second;
                }

                auto pipelineState = aznew AZ::RPI::PipelineStateForDraw;
                pipelineState->Init(m_shader->GetShader());
                pipelineState->SetOutputFromPass(pass);

                AZ::RHI::InputStreamLayout& layout = pipelineState->InputStreamLayout();
                layout.SetTopology(AZ::RHI::PrimitiveTopology::TriangleList);
                layout.AddStreamBuffer(AZ::RHI::StreamBufferDescriptor(
                    AZ::RHI::StreamStepFunction::PerVertex, 1, m_vertexLayout->m_stride));
                for (const AtomGpuVertexLayout::Channel& channel : m_vertexLayout->m_channels)
                {
                    layout.AddStreamChannel(AZ::RHI::StreamChannelDescriptor(
                        channel.m_semantic, channel.m_format, channel.m_byteOffset, 0));
                }
                layout.Finalize();

                AZ::RHI::RenderStates& states = pipelineState->RenderStatesOverlay();
                states.m_rasterState.m_cullMode = MapCull(m_param.Culling);

                AZ::RHI::TargetBlendState& target = states.m_blendState.m_targets[0];
                target.m_writeMask = aznumeric_cast<uint32_t>(AZ::RHI::WriteChannelMask::ColorWriteMaskAll);
                if (m_param.IsBlendEnabled)
                {
                    target.m_enable = 1;
                    target.m_blendSource = MapBlendFunc(m_param.BlendSrcFunc);
                    target.m_blendDest = MapBlendFunc(m_param.BlendDstFunc);
                    target.m_blendOp = MapBlendEquation(m_param.BlendEquationRGB);
                    target.m_blendAlphaSource = MapBlendFunc(m_param.BlendSrcFuncAlpha);
                    target.m_blendAlphaDest = MapBlendFunc(m_param.BlendDstFuncAlpha);
                    target.m_blendAlphaOp = MapBlendEquation(m_param.BlendEquationAlpha);
                }
                else
                {
                    target.m_enable = 0;
                }

                AZ::RHI::DepthState& depth = states.m_depthStencilState.m_depth;
                depth.m_enable = m_param.IsDepthTestEnabled ? 1 : 0;
                depth.m_writeMask = m_param.IsDepthWriteEnabled
                    ? AZ::RHI::DepthWriteMask::All
                    : AZ::RHI::DepthWriteMask::Zero;
                depth.m_func = depthIsReversed ? AZ::RHI::ComparisonFunc::GreaterEqual : AZ::RHI::ComparisonFunc::LessEqual;

                const AZ::RHI::PipelineState* state = pipelineState->Finalize();
                m_graphicsCache[key] = AZStd::make_pair(
                    AZStd::intrusive_ptr<AZ::RPI::PipelineStateForDraw>(pipelineState), state);
                return state;
            }

        private:
            const AZ::RHI::PipelineState* m_computeState = nullptr;
            Effekseer::Backend::PipelineStateParameter m_param;
            const AtomGpuShader* m_shader = nullptr;
            const AtomGpuVertexLayout* m_vertexLayout = nullptr;
            AZStd::unordered_map<AZ::u64, AZStd::pair<AZStd::intrusive_ptr<AZ::RPI::PipelineStateForDraw>, const AZ::RHI::PipelineState*>>
                m_graphicsCache;
        };

        class GemGpuParticleFactory final : public EffekseerRenderer::GpuParticleFactory
        {
        public:
            GemGpuParticleFactory(
                Effekseer::Backend::GraphicsDeviceRef graphicsDevice,
                class GpuParticleBackend* owner)
                : EffekseerRenderer::GpuParticleFactory(graphicsDevice)
                , m_owner(owner)
            {
            }

            Effekseer::GpuParticles::ResourceRef CreateResource(
                const Effekseer::GpuParticles::ParamSet& paramSet, const Effekseer::Effect* effect) override;

        private:
            class GpuParticleBackend* m_owner = nullptr;
        };

        Effekseer::GpuParticles::ResourceRef GemGpuParticleFactory::CreateResource(
            const Effekseer::GpuParticles::ParamSet& paramSet, const Effekseer::Effect* effect)
        {
            if (m_owner != nullptr)
            {
                m_owner->MarkEnableRequested();
            }
            return EffekseerRenderer::GpuParticleFactory::CreateResource(paramSet, effect);
        }
    }

    namespace GpuParticleConstantsOffsets
    {
        AZ::u32 ComputeParamData() { return aznumeric_cast<AZ::u32>(sizeof(EffekseerRenderer::GpuParticles::ComputeConstants)); }
        AZ::u32 ComputeEmitter()
        {
            return aznumeric_cast<AZ::u32>(
                sizeof(EffekseerRenderer::GpuParticles::ComputeConstants) +
                sizeof(EffekseerRenderer::GpuParticles::ParameterData));
        }
        AZ::u32 RenderParamData() { return aznumeric_cast<AZ::u32>(sizeof(EffekseerRenderer::GpuParticles::RenderConstants)); }
        AZ::u32 RenderEmitter()
        {
            return aznumeric_cast<AZ::u32>(
                sizeof(EffekseerRenderer::GpuParticles::RenderConstants) +
                sizeof(EffekseerRenderer::GpuParticles::ParameterData));
        }
    }

    namespace
    {
        namespace GpuData = EffekseerRenderer::GpuParticles;

        constexpr AZ::u32 ComputeBlobSize =
            sizeof(GpuData::ComputeConstants) + sizeof(GpuData::ParameterData) + sizeof(GpuData::EmitterData);
        constexpr AZ::u32 RenderBlobSize =
            sizeof(GpuData::RenderConstants) + sizeof(GpuData::ParameterData) + sizeof(GpuData::EmitterData);

        struct ShaderEntry
        {
            AZ::Data::Instance<AZ::RPI::Shader> m_shader;
            AZ::Data::Asset<AZ::RPI::ShaderAsset> m_asset;
            AZ::Name m_srgName;

            AZ::RHI::ShaderInputConstantIndex m_constants;
            AZ::RHI::ShaderInputBufferIndex m_particles;
            AZ::RHI::ShaderInputBufferIndex m_trails;
            AZ::RHI::ShaderInputBufferIndex m_emitPoints;
            AZ::RHI::ShaderInputImageIndex m_noiseTex;
            AZ::RHI::ShaderInputImageIndex m_fieldTex;
            AZ::RHI::ShaderInputImageIndex m_gradientTex;
            AZ::RHI::ShaderInputImageIndex m_colorTex;
            AZ::RHI::ShaderInputImageIndex m_normalTex;
            AZ::RHI::ShaderInputSamplerIndex m_noiseSampler;
            AZ::RHI::ShaderInputSamplerIndex m_fieldSampler;
            AZ::RHI::ShaderInputSamplerIndex m_gradientSampler;
            AZ::RHI::ShaderInputSamplerIndex m_colorSampler;
            AZ::RHI::ShaderInputSamplerIndex m_normalSampler;

            AZStd::array<AZStd::vector<AZ::Data::Instance<AZ::RPI::ShaderResourceGroup>>, SrgRingSlots> m_ring;
            AZStd::array<size_t, SrgRingSlots> m_cursors = {};

            AZ::Data::Instance<AZ::RPI::ShaderResourceGroup> Acquire(AZ::u64 frameIndex)
            {
                const size_t slot = static_cast<size_t>(frameIndex % SrgRingSlots);
                AZStd::vector<AZ::Data::Instance<AZ::RPI::ShaderResourceGroup>>& bucket = m_ring[slot];
                size_t& cursor = m_cursors[slot];
                if (cursor >= bucket.size())
                {
                    AZ::Data::Instance<AZ::RPI::ShaderResourceGroup> srg =
                        AZ::RPI::ShaderResourceGroup::Create(m_asset, m_srgName);
                    if (srg == nullptr)
                    {
                        return nullptr;
                    }
                    bucket.push_back(srg);
                }
                AZ::Data::Instance<AZ::RPI::ShaderResourceGroup> srg = bucket[cursor++];
                srg->ResetViews();
                return srg;
            }
        };

        struct QueuedDispatch
        {
            Effekseer::RefPtr<Effekseer::Backend::PipelineState> m_pipelineRef;
            AtomGpuPipeline* m_pipeline = nullptr;
            ShaderEntry* m_entry = nullptr;
            AZStd::vector<AZ::u8> m_constants;
            Effekseer::Backend::StorageBufferRef m_particles;
            Effekseer::Backend::StorageBufferRef m_secondary;
            Effekseer::Backend::TextureRef m_noise;
            Effekseer::Backend::TextureRef m_field;
            Effekseer::Backend::TextureRef m_gradient;
            Effekseer::Backend::TextureWrapType m_noiseWrap = Effekseer::Backend::TextureWrapType::Repeat;
            Effekseer::Backend::TextureWrapType m_fieldWrap = Effekseer::Backend::TextureWrapType::Repeat;
            Effekseer::Backend::TextureWrapType m_gradientWrap = Effekseer::Backend::TextureWrapType::Clamp;
            AZ::u32 m_totalThreads[3] = { 1, 1, 1 };
            AZ::u32 m_threadsPerGroup[3] = { 1, 1, 1 };
            bool m_isUpdate = false;
            bool m_isSpawn = false;
        };

        struct QueuedDraw
        {
            Effekseer::RefPtr<Effekseer::Backend::PipelineState> m_pipelineRef;
            AtomGpuPipeline* m_pipeline = nullptr;
            ShaderEntry* m_entry = nullptr;
            AZStd::vector<AZ::u8> m_constants;
            Effekseer::Backend::StorageBufferRef m_particles;
            Effekseer::Backend::StorageBufferRef m_trails;
            Effekseer::Backend::TextureRef m_color;
            Effekseer::Backend::TextureRef m_normal;
            Effekseer::Backend::TextureWrapType m_colorWrap = Effekseer::Backend::TextureWrapType::Clamp;
            Effekseer::Backend::TextureSamplingType m_colorFilter = Effekseer::Backend::TextureSamplingType::Linear;
            Effekseer::Backend::TextureWrapType m_normalWrap = Effekseer::Backend::TextureWrapType::Clamp;
            Effekseer::Backend::TextureSamplingType m_normalFilter = Effekseer::Backend::TextureSamplingType::Linear;
            Effekseer::Backend::VertexBufferRef m_vertexBuffer;
            Effekseer::Backend::IndexBufferRef m_indexBuffer;
            AZ::u32 m_vertexStride = 0;
            AZ::u32 m_indexCount = 0;
            AZ::u32 m_instanceCount = 0;
        };
    }

    class GpuParticleBackend::Impl
    : public AZ::Data::AssetBus::MultiHandler
    {
    public:

        Effekseer::Backend::UniformBufferRef CreateUniformBuffer(int32_t size, const void* initialData)
        {
            if (size <= 0)
            {
                return nullptr;
            }
            return Effekseer::MakeRefPtr<AtomGpuUniformBuffer>(size, initialData);
        }

        bool UpdateUniformBuffer(
            Effekseer::Backend::UniformBufferRef& buffer, int32_t size, int32_t offset, const void* data)
        {
            auto mirror = static_cast<AtomGpuUniformBuffer*>(buffer.Get());
            if (mirror == nullptr)
            {
                return false;
            }
            mirror->Update(data, size, offset);
            return true;
        }

        Effekseer::Backend::StorageBufferRef CreateStorageBuffer(
            int32_t elementCount, int32_t elementSize, const void* initialData, Effekseer::Backend::StorageBufferUsage usage)
        {
            if (elementCount <= 0 || elementSize <= 0)
            {
                return nullptr;
            }
            AZ::RPI::BufferSystemInterface* bufferSystem = AZ::RPI::BufferSystemInterface::Get();
            if (bufferSystem == nullptr)
            {
                return nullptr;
            }

            AZ::RPI::CommonBufferDescriptor descriptor;
            descriptor.m_bufferName =
                AZStd::string::format("EffekseerGpuStorage_%u", m_bufferCounter++);
            descriptor.m_poolType = (usage == Effekseer::Backend::StorageBufferUsage::ReadOnly)
                ? AZ::RPI::CommonBufferPoolType::ReadOnly
                : AZ::RPI::CommonBufferPoolType::ReadWrite;
            descriptor.m_elementSize = aznumeric_cast<uint32_t>(elementSize);
            descriptor.m_byteCount = aznumeric_cast<uint64_t>(elementCount) * aznumeric_cast<uint64_t>(elementSize);
            descriptor.m_bufferData = initialData;

            AZ::Data::Instance<AZ::RPI::Buffer> buffer = bufferSystem->CreateBufferFromCommonPool(descriptor);
            if (buffer == nullptr)
            {
                AZ_Warning(LogWindow, false, "Effekseer GPU particles: could not create a %llu byte storage buffer.",
                    static_cast<unsigned long long>(descriptor.m_byteCount));
                return nullptr;
            }
            return Effekseer::MakeRefPtr<AtomGpuStorageBuffer>(AZStd::move(buffer));
        }

        Effekseer::Backend::TextureRef CreateTexture(
            const Effekseer::Backend::TextureParameter& param, const Effekseer::CustomVector<uint8_t>& initialData)
        {
            const AZ::RHI::Format format = MapTextureFormat(param.Format);
            if (format == AZ::RHI::Format::Unknown)
            {
                AZ_Warning(LogWindow, false, "Effekseer GPU particles: unsupported texture format (%d).",
                    static_cast<int>(param.Format));
                return nullptr;
            }

            AZ::RHI::Ptr<AZ::RHI::ImagePool> pool = aznew AZ::RHI::ImagePool();
            AZ::RHI::ImagePoolDescriptor poolDescriptor;
            poolDescriptor.m_bindFlags = AZ::RHI::ImageBindFlags::ShaderRead;
            if (pool->Init(poolDescriptor) != AZ::RHI::ResultCode::Success)
            {
                return nullptr;
            }

            AZ::RHI::Ptr<AZ::RHI::Image> image = aznew AZ::RHI::Image();
            AZ::RHI::ImageDescriptor descriptor;
            descriptor.m_bindFlags = AZ::RHI::ImageBindFlags::ShaderRead;
            descriptor.m_dimension = (param.Dimension == 3) ? AZ::RHI::ImageDimension::Image3D : AZ::RHI::ImageDimension::Image2D;
            descriptor.m_size = AZ::RHI::Size(
                aznumeric_cast<uint32_t>(param.Size[0]),
                aznumeric_cast<uint32_t>(param.Size[1]),
                aznumeric_cast<uint32_t>(param.Size[2]));
            descriptor.m_arraySize = 1;
            descriptor.m_mipLevels = aznumeric_cast<uint16_t>(AZStd::max(param.MipLevelCount, 1));
            descriptor.m_format = format;

            AZ::RHI::ImageInitRequest initRequest(*image, descriptor);
            if (pool->InitImage(initRequest) != AZ::RHI::ResultCode::Success)
            {
                return nullptr;
            }

            if (!initialData.empty())
            {
                AZ::RHI::ImageUpdateRequest updateRequest;
                updateRequest.m_image = image.get();
                updateRequest.m_sourceData = initialData.data();
                updateRequest.m_sourceSubresourceLayout.Init(
                    AZ::RHI::MultiDevice::AllDevices,
                    AZ::RHI::GetImageSubresourceLayout(descriptor, AZ::RHI::ImageSubresource{}));
                pool->UpdateImageContents(updateRequest);
            }

            AZ::RHI::Ptr<AZ::RHI::ImageView> view = image->GetImageView(AZ::RHI::ImageViewDescriptor{});
            if (view == nullptr)
            {
                return nullptr;
            }

            Effekseer::RefPtr<AtomGpuTexture> texture = Effekseer::MakeRefPtr<AtomGpuTexture>();
            texture->Init(param, AZStd::move(pool), AZStd::move(image), AZStd::move(view));
            return texture;
        }

        Effekseer::Backend::VertexLayoutRef CreateVertexLayout(
            const Effekseer::Backend::VertexLayoutElement* elements, int32_t elementCount)
        {
            auto layout = Effekseer::MakeRefPtr<AtomGpuVertexLayout>();
            AZ::u32 offset = 0;
            for (int32_t i = 0; i < elementCount; ++i)
            {
                const Effekseer::Backend::VertexLayoutElement& element = elements[i];
                const AZ::RHI::Format format = MapVertexFormat(element.Format);
                if (format == AZ::RHI::Format::Unknown)
                {
                    return nullptr;
                }
                AtomGpuVertexLayout::Channel channel;
                channel.m_semantic = AZ::RHI::ShaderSemantic(
                    AZ::Name(element.SemanticName.c_str()), aznumeric_cast<size_t>(element.SemanticIndex));
                channel.m_format = format;
                channel.m_byteOffset = offset;
                layout->m_channels.push_back(channel);
                offset += aznumeric_cast<AZ::u32>(Effekseer::Backend::GetVertexLayoutFormatSize(element.Format));
            }
            layout->m_stride = offset;
            return layout;
        }

        Effekseer::Backend::PipelineStateRef CreatePipelineState(const Effekseer::Backend::PipelineStateParameter& param)
        {
            auto shader = static_cast<AtomGpuShader*>(param.ShaderPtr.Get());
            if (shader == nullptr)
            {
                return nullptr;
            }

            if (shader->IsCompute())
            {
                return AtomGpuPipeline::CreateCompute(*shader);
            }

            auto vertexLayout = static_cast<AtomGpuVertexLayout*>(param.VertexLayoutPtr.Get());
            if (vertexLayout == nullptr)
            {
                return nullptr;
            }
            return AtomGpuPipeline::CreateGraphics(param, *shader, *vertexLayout);
        }

        void Dispatch(const Effekseer::Backend::DispatchParameter& param)
        {
            auto pipeline = static_cast<AtomGpuPipeline*>(param.PipelineStatePtr.Get());
            if (pipeline == nullptr || pipeline->GetShader() == nullptr)
            {
                return;
            }
            ShaderEntry* entry = FindShaderEntry(pipeline->GetShader()->GetShader().get());
            if (entry == nullptr)
            {
                return;
            }

            QueuedDispatch dispatch;
            dispatch.m_pipelineRef = param.PipelineStatePtr;
            dispatch.m_pipeline = pipeline;
            dispatch.m_entry = entry;
            dispatch.m_constants.resize(ComputeBlobSize);
            PackComputeConstants(param.UniformBufferPtrs, dispatch.m_constants);
            dispatch.m_particles = StorageAt(param.ResourceBinders, 0);
            dispatch.m_secondary = StorageAt(param.ResourceBinders, 1);
            dispatch.m_noise = TextureAt(param.ResourceBinders, 2);
            dispatch.m_field = TextureAt(param.ResourceBinders, 3);
            dispatch.m_gradient = TextureAt(param.ResourceBinders, 4);
            dispatch.m_noiseWrap = WrapAt(param.ResourceBinders, 2);
            dispatch.m_fieldWrap = WrapAt(param.ResourceBinders, 3);
            dispatch.m_gradientWrap = WrapAt(param.ResourceBinders, 4);
            for (int32_t axis = 0; axis < 3; ++axis)
            {
                dispatch.m_threadsPerGroup[axis] = aznumeric_cast<AZ::u32>(AZStd::max(param.ThreadCount[axis], 1));
                dispatch.m_totalThreads[axis] =
                    aznumeric_cast<AZ::u32>(AZStd::max(param.GroupCount[axis], 1)) * dispatch.m_threadsPerGroup[axis];
            }
            dispatch.m_isUpdate = dispatch.m_noise != nullptr;
            dispatch.m_isSpawn = !dispatch.m_isUpdate && dispatch.m_secondary != nullptr;
            m_computeQueue.push_back(AZStd::move(dispatch));
        }

        void Draw(const Effekseer::Backend::DrawParameter& param)
        {
            auto pipeline = static_cast<AtomGpuPipeline*>(param.PipelineStatePtr.Get());
            if (pipeline == nullptr || pipeline->GetShader() == nullptr || m_currentDrawPass == nullptr)
            {
                return;
            }

            if (auto it = m_drawQueuedFrame.find(m_currentDrawPass);
                it != m_drawQueuedFrame.end() && it->second == m_frameIndex)
            {
                return;
            }
            ShaderEntry* entry = FindShaderEntry(pipeline->GetShader()->GetShader().get());
            if (entry == nullptr)
            {
                return;
            }

            auto vertexBuffer = static_cast<AtomVertexBuffer*>(param.VertexBufferPtr.Get());
            auto indexBuffer = static_cast<AtomIndexBuffer*>(param.IndexBufferPtr.Get());
            if (vertexBuffer == nullptr || indexBuffer == nullptr || param.VertexStride <= 0 || param.PrimitiveCount <= 0)
            {
                return;
            }

            QueuedDraw draw;
            draw.m_pipelineRef = param.PipelineStatePtr;
            draw.m_pipeline = pipeline;
            draw.m_entry = entry;
            draw.m_constants.resize(RenderBlobSize);
            PackRenderConstants(param.VertexUniformBufferPtrs, draw.m_constants);
            draw.m_particles = StorageAt(param.ResourceBinders, 0);
            draw.m_trails = StorageAt(param.ResourceBinders, 1);
            draw.m_color = TextureAt(param.ResourceBinders, 2);
            draw.m_normal = TextureAt(param.ResourceBinders, 3);
            draw.m_colorWrap = WrapAt(param.ResourceBinders, 2);
            draw.m_colorFilter = SamplingAt(param.ResourceBinders, 2);
            draw.m_normalWrap = WrapAt(param.ResourceBinders, 3);
            draw.m_normalFilter = SamplingAt(param.ResourceBinders, 3);
            draw.m_vertexBuffer = param.VertexBufferPtr;
            draw.m_indexBuffer = param.IndexBufferPtr;
            draw.m_vertexStride = aznumeric_cast<AZ::u32>(param.VertexStride);
            draw.m_indexCount = aznumeric_cast<AZ::u32>(param.PrimitiveCount) * 3;
            draw.m_instanceCount = aznumeric_cast<AZ::u32>(AZStd::max(param.InstanceCount, 0));
            if (draw.m_instanceCount == 0)
            {
                return;
            }
            m_drawQueues[m_currentDrawPass].push_back(AZStd::move(draw));
            m_drawQueuedFrame[m_currentDrawPass] = m_frameIndex;
        }

        void InstallFactory(
            Effekseer::Manager* manager,
            Effekseer::Backend::GraphicsDeviceRef device,
            GpuParticleBackend* owner,
            AtomRenderer* renderer)
        {
            m_manager = manager;
            m_renderer = renderer;
            if (manager != nullptr && device != nullptr)
            {
                m_factory = Effekseer::MakeRefPtr<GemGpuParticleFactory>(device, owner);
                manager->SetGpuParticleFactory(m_factory);
            }
        }

        void MarkEnableRequested()
        {
            if (m_systemActive || m_enableRequested)
            {
                return;
            }
            m_enableRequested = true;
            RequestShaderAssets();
        }

        void RequestShaderAssets()
        {
            const char* const shaderPaths[ShaderAssetCount] = {
                ClearShaderPath, SpawnShaderPath, UpdateShaderPath, RenderShaderPath
            };
            for (int index = 0; index < ShaderAssetCount; ++index)
            {
                AZ::Data::AssetId assetId;
                AZ::Data::AssetCatalogRequestBus::BroadcastResult(
                    assetId,
                    &AZ::Data::AssetCatalogRequests::GetAssetIdByPath,
                    shaderPaths[index],
                    AZ::RPI::ShaderAsset::TYPEINFO_Uuid(),
                    false);
                if (!assetId.IsValid())
                {
                    AZ_Warning(LogWindow, false,
                        "Effekseer GPU particles: shader product '%s' is not in the asset catalog; GPU particles "
                        "stay off until the gem's shader assets are built.",
                        shaderPaths[index]);
                    GiveUpOnEnable();
                    return;
                }

                m_shaderAssets[index] = AZ::Data::Asset<AZ::RPI::ShaderAsset>();
                m_shaderAssets[index].Create(assetId, AZ::Data::AssetLoadBehavior::PreLoad, true);

                BusConnect(assetId);
            }
        }

        void OnAssetReady(AZ::Data::Asset<AZ::Data::AssetData> asset) override
        {
            (void)asset;
            TryEnableNow();
        }

        void OnAssetError(AZ::Data::Asset<AZ::Data::AssetData> asset) override
        {
            (void)asset;
            if (m_enableRequested)
            {
                AZ_Warning(LogWindow, false,
                    "Effekseer GPU particles: a compute shader asset failed to load; GPU particles stay off.");
                GiveUpOnEnable();
            }
        }

        void GiveUpOnEnable()
        {
            m_enableRequested = false;
            BusDisconnect();
            for (AZ::Data::Asset<AZ::RPI::ShaderAsset>& asset : m_shaderAssets)
            {
                asset = AZ::Data::Asset<AZ::RPI::ShaderAsset>();
            }
        }

        void TryEnableNow()
        {
            if (m_systemActive || !m_enableRequested || m_manager == nullptr || m_renderer == nullptr)
            {
                return;
            }
            for (const AZ::Data::Asset<AZ::RPI::ShaderAsset>& asset : m_shaderAssets)
            {
                if (!asset.IsReady())
                {
                    return;
                }
            }

            Effekseer::RefPtr<AtomGpuShader> clearShader = MakeGpuShader(m_shaderAssets[0], true);
            Effekseer::RefPtr<AtomGpuShader> spawnShader = MakeGpuShader(m_shaderAssets[1], true);
            Effekseer::RefPtr<AtomGpuShader> updateShader = MakeGpuShader(m_shaderAssets[2], true);
            Effekseer::RefPtr<AtomGpuShader> renderShader = MakeGpuShader(m_shaderAssets[3], false);
            if (clearShader == nullptr || spawnShader == nullptr || updateShader == nullptr || renderShader == nullptr)
            {
                AZ_Warning(LogWindow, false, "Effekseer GPU particles: a compute shader failed to initialise.");
                GiveUpOnEnable();
                return;
            }

            auto system = Effekseer::MakeRefPtr<EffekseerRenderer::GpuParticleSystem>(m_renderer);
            Effekseer::GpuParticleSystem::Settings settings;
            settings.EmitterMaxCount = 128;
            settings.ParticleMaxCount = 262u * 1024u;
            settings.TrailMaxCount = 1024u * 1024u;
            if (!system->InitSystem(settings))
            {
                AZ_Warning(LogWindow, false, "Effekseer GPU particles: the particle system failed to initialise.");
                GiveUpOnEnable();
                return;
            }

            EffekseerRenderer::GpuParticleSystem::Shaders shaders;
            shaders.CsParticleClear = clearShader;
            shaders.CsParticleSpawn = spawnShader;
            shaders.CsParticleUpdate = updateShader;
            shaders.RsParticleRender = renderShader;
            if (!system->SetShaders(shaders))
            {
                AZ_Warning(LogWindow, false, "Effekseer GPU particles: the compute pipeline states failed to build.");
                GiveUpOnEnable();
                return;
            }

            m_system = system;
            m_manager->SetGpuParticleSystem(m_system);
            m_systemActive = true;
            BusDisconnect();
            AZ_Printf(LogWindow, "Effekseer GPU particles: compute backend active.\n");
        }

        void Shutdown()
        {
            BusDisconnect();
            if (m_manager != nullptr)
            {
                m_manager->SetGpuParticleSystem(nullptr);
                m_manager->SetGpuParticleFactory(nullptr);
            }
            m_system = nullptr;
            m_factory = nullptr;
            m_manager = nullptr;
            m_renderer = nullptr;
            m_shaders.clear();
            m_computeQueue.clear();
            m_drawQueues.clear();
            m_drawQueuedFrame.clear();
            for (AZ::Data::Asset<AZ::RPI::ShaderAsset>& asset : m_shaderAssets)
            {
                asset = AZ::Data::Asset<AZ::RPI::ShaderAsset>();
            }
            m_systemActive = false;
            m_enableRequested = false;
        }

        void DiscardPendingWork()
        {
            m_computeQueue.clear();
            m_drawQueues.clear();
            m_drawQueuedFrame.clear();
            for (auto& [shader, entry] : m_shaders)
            {
                for (size_t& cursor : entry.m_cursors)
                {
                    cursor = 0;
                }
            }
            ++m_frameIndex;
        }

        void SetDrawPass(const AZ::RPI::RenderPass* pass) { m_currentDrawPass = pass; }
        void SetDepthIsReversed(bool reversed) { m_depthIsReversed = reversed; }

        void ExecuteCompute(const AZ::RHI::FrameGraphExecuteContext& context)
        {
            if (m_computeQueue.empty())
            {
                return;
            }
            AZ::RHI::CommandList* commandList = context.GetCommandList();
            const int deviceIndex = context.GetDeviceIndex();

            for (const QueuedDispatch& dispatch : m_computeQueue)
            {
                const AZ::RHI::PipelineState* pipelineState = dispatch.m_pipeline->GetComputeState();
                AZ::Data::Instance<AZ::RPI::ShaderResourceGroup> srg = dispatch.m_entry->Acquire(m_frameIndex);
                if (pipelineState == nullptr || srg == nullptr)
                {
                    continue;
                }

                srg->SetConstantRaw(dispatch.m_entry->m_constants, dispatch.m_constants.data(),
                    aznumeric_cast<uint32_t>(dispatch.m_constants.size()));
                BindStorage(srg, dispatch.m_entry->m_particles, dispatch.m_particles);
                if (dispatch.m_isUpdate)
                {
                    BindStorage(srg, dispatch.m_entry->m_trails, dispatch.m_secondary);
                    BindTexture(srg, dispatch.m_entry->m_noiseTex, dispatch.m_entry->m_noiseSampler,
                        dispatch.m_noise, dispatch.m_noiseWrap, Effekseer::Backend::TextureSamplingType::Linear);
                    BindTexture(srg, dispatch.m_entry->m_fieldTex, dispatch.m_entry->m_fieldSampler,
                        dispatch.m_field, dispatch.m_fieldWrap, Effekseer::Backend::TextureSamplingType::Linear);
                    BindTexture(srg, dispatch.m_entry->m_gradientTex, dispatch.m_entry->m_gradientSampler,
                        dispatch.m_gradient, dispatch.m_gradientWrap, Effekseer::Backend::TextureSamplingType::Linear);
                }
                else if (dispatch.m_isSpawn)
                {
                    BindStorage(srg, dispatch.m_entry->m_emitPoints, dispatch.m_secondary);
                }
                srg->Compile();

                AZ::RHI::ShaderResourceGroup* rhiSrg = srg->GetRHIShaderResourceGroup();
                if (rhiSrg == nullptr)
                {
                    continue;
                }
                commandList->SetShaderResourceGroupForDispatch(
                    *rhiSrg->GetDeviceShaderResourceGroup(deviceIndex));

                AZ::RHI::DispatchItem item(AZ::RHI::MultiDevice::AllDevices);
                item.SetPipelineState(pipelineState);
                item.SetArguments(AZ::RHI::DispatchDirect(
                    dispatch.m_totalThreads[0], dispatch.m_totalThreads[1], dispatch.m_totalThreads[2],
                    aznumeric_cast<uint16_t>(dispatch.m_threadsPerGroup[0]),
                    aznumeric_cast<uint16_t>(dispatch.m_threadsPerGroup[1]),
                    aznumeric_cast<uint16_t>(dispatch.m_threadsPerGroup[2])));
                commandList->Submit(item.GetDeviceDispatchItem(deviceIndex));
            }

            m_computeQueue.clear();
        }

        void ExecuteDraws(const AZ::RHI::FrameGraphExecuteContext& context, AZ::RPI::RenderPass* pass)
        {
            const auto queueIt = m_drawQueues.find(pass);
            if (queueIt == m_drawQueues.end() || queueIt->second.empty())
            {
                return;
            }
            AZ::RHI::CommandList* commandList = context.GetCommandList();
            const int deviceIndex = context.GetDeviceIndex();
            AZ::RPI::DynamicDrawInterface* dynamicDraw = AZ::RPI::DynamicDrawInterface::Get();

            for (const QueuedDraw& draw : queueIt->second)
            {
                auto vertexBuffer = static_cast<AtomVertexBuffer*>(draw.m_vertexBuffer.Get());
                auto indexBuffer = static_cast<AtomIndexBuffer*>(draw.m_indexBuffer.Get());
                if (dynamicDraw == nullptr || vertexBuffer == nullptr || indexBuffer == nullptr)
                {
                    continue;
                }
                const AZ::RHI::PipelineState* pipelineState = draw.m_pipeline->GetGraphicsState(pass, m_depthIsReversed);
                AZ::Data::Instance<AZ::RPI::ShaderResourceGroup> srg = draw.m_entry->Acquire(m_frameIndex);
                if (pipelineState == nullptr || srg == nullptr)
                {
                    continue;
                }

                srg->SetConstantRaw(draw.m_entry->m_constants, draw.m_constants.data(),
                    aznumeric_cast<uint32_t>(draw.m_constants.size()));
                BindStorage(srg, draw.m_entry->m_particles, draw.m_particles);
                BindStorage(srg, draw.m_entry->m_trails, draw.m_trails);
                BindTexture(srg, draw.m_entry->m_colorTex, draw.m_entry->m_colorSampler,
                    draw.m_color, draw.m_colorWrap, draw.m_colorFilter);
                BindTexture(srg, draw.m_entry->m_normalTex, draw.m_entry->m_normalSampler,
                    draw.m_normal, draw.m_normalWrap, draw.m_normalFilter);
                srg->Compile();

                AZ::RHI::ShaderResourceGroup* rhiSrg = srg->GetRHIShaderResourceGroup();
                if (rhiSrg == nullptr)
                {
                    continue;
                }

                const AZ::u32 vertexCount = aznumeric_cast<AZ::u32>(vertexBuffer->GetSize()) / draw.m_vertexStride;
                const AZ::u32 vertexBytes = vertexCount * draw.m_vertexStride;
                const AZ::u32 indexBytes = draw.m_indexCount *
                    (indexBuffer->GetStrideType() == Effekseer::Backend::IndexBufferStrideType::Stride2 ? 2u : 4u);
                if (vertexBytes == 0 || aznumeric_cast<AZ::u32>(indexBuffer->GetSize()) < indexBytes)
                {
                    continue;
                }

                AZ::RHI::Ptr<AZ::RPI::DynamicBuffer> vertexStream = dynamicDraw->GetDynamicBuffer(
                    vertexBytes, static_cast<uint32_t>(AZ::RHI::Alignment::InputAssembly));
                AZ::RHI::Ptr<AZ::RPI::DynamicBuffer> indexStream = dynamicDraw->GetDynamicBuffer(
                    indexBytes, static_cast<uint32_t>(AZ::RHI::Alignment::InputAssembly));
                if (vertexStream == nullptr || indexStream == nullptr ||
                    !vertexStream->Write(vertexBuffer->GetData(), vertexBytes) ||
                    !indexStream->Write(indexBuffer->GetData(), indexBytes))
                {
                    continue;
                }

                AZ::RHI::GeometryView geometryView(AZ::RHI::MultiDevice::AllDevices);
                geometryView.SetDrawArguments(AZ::RHI::DrawIndexed(0, draw.m_indexCount, 0));
                geometryView.AddStreamBufferView(vertexStream->GetStreamBufferView(draw.m_vertexStride));
                geometryView.SetIndexBufferView(indexStream->GetIndexBufferView(
                    indexBuffer->GetStrideType() == Effekseer::Backend::IndexBufferStrideType::Stride2
                        ? AZ::RHI::IndexFormat::Uint16
                        : AZ::RHI::IndexFormat::Uint32));

                AZ::RHI::DrawItem item(AZ::RHI::MultiDevice::AllDevices);
                item.SetGeometryView(&geometryView);
                item.SetStreamIndices(geometryView.GetFullStreamBufferIndices());
                item.SetPipelineState(pipelineState);
                item.SetDrawInstanceArgs(AZ::RHI::DrawInstanceArguments(draw.m_instanceCount, 0));
                const AZ::RHI::ShaderResourceGroup* srgs[1] = { rhiSrg };
                item.SetShaderResourceGroups(srgs, 1);
                commandList->Submit(item.GetDeviceDrawItem(deviceIndex));
            }

            m_drawQueues.erase(queueIt);
        }

        bool HasComputeWork() const { return !m_computeQueue.empty(); }
        bool HasDrawWork() const { return !m_drawQueues.empty(); }

        AZ::u32 GetQueuedDrawCount(const AZ::RPI::RenderPass* pass) const
        {
            const auto queueIt = m_drawQueues.find(pass);
            return queueIt != m_drawQueues.end() ? aznumeric_cast<AZ::u32>(queueIt->second.size()) : 0;
        }
        bool IsSystemActive() const { return m_systemActive; }

        ShaderEntry* RegisterShader(const AZ::Data::Instance<AZ::RPI::Shader>& shader, bool isCompute)
        {
            const AZ::Name srgName(isCompute ? ComputeSrgName : RenderSrgName);
            AZ::Data::Instance<AZ::RPI::ShaderResourceGroup> probe =
                AZ::RPI::ShaderResourceGroup::Create(shader->GetAsset(), srgName);
            if (probe == nullptr)
            {
                return nullptr;
            }

            ShaderEntry& entry = m_shaders[shader.get()];
            entry.m_shader = shader;
            entry.m_asset = shader->GetAsset();
            entry.m_srgName = srgName;
            entry.m_constants = probe->FindShaderInputConstantIndex(AZ::Name("m_constants"));
            entry.m_particles = probe->FindShaderInputBufferIndex(AZ::Name("m_particles"));
            entry.m_trails = probe->FindShaderInputBufferIndex(AZ::Name("m_trails"));
            entry.m_emitPoints = probe->FindShaderInputBufferIndex(AZ::Name("m_emitPoints"));
            entry.m_noiseTex = probe->FindShaderInputImageIndex(AZ::Name("m_noiseTex"));
            entry.m_fieldTex = probe->FindShaderInputImageIndex(AZ::Name("m_fieldTex"));
            entry.m_gradientTex = probe->FindShaderInputImageIndex(AZ::Name("m_gradientTex"));
            entry.m_colorTex = probe->FindShaderInputImageIndex(AZ::Name("m_colorTex"));
            entry.m_normalTex = probe->FindShaderInputImageIndex(AZ::Name("m_normalTex"));
            entry.m_noiseSampler = probe->FindShaderInputSamplerIndex(AZ::Name("m_noiseSampler"));
            entry.m_fieldSampler = probe->FindShaderInputSamplerIndex(AZ::Name("m_fieldSampler"));
            entry.m_gradientSampler = probe->FindShaderInputSamplerIndex(AZ::Name("m_gradientSampler"));
            entry.m_colorSampler = probe->FindShaderInputSamplerIndex(AZ::Name("m_colorSampler"));
            entry.m_normalSampler = probe->FindShaderInputSamplerIndex(AZ::Name("m_normalSampler"));
            return &entry;
        }

    private:
        Effekseer::RefPtr<AtomGpuShader> MakeGpuShader(
            const AZ::Data::Asset<AZ::RPI::ShaderAsset>& asset, bool isCompute)
        {
            AZ::Data::Instance<AZ::RPI::Shader> shader = AZ::RPI::Shader::FindOrCreate(asset);
            if (shader == nullptr)
            {
                return nullptr;
            }
            if (RegisterShader(shader, isCompute) == nullptr)
            {
                return nullptr;
            }
            return Effekseer::MakeRefPtr<AtomGpuShader>(shader, asset, isCompute);
        }

        ShaderEntry* FindShaderEntry(const AZ::RPI::Shader* shader) const
        {
            const auto found = m_shaders.find(shader);
            return found != m_shaders.end() ? const_cast<ShaderEntry*>(&found->second) : nullptr;
        }

        static void PackBlob(
            const Effekseer::Backend::UniformBufferRef* buffers,
            AZStd::vector<AZ::u8>& blob,
            AZ::u32 paramDataOffset,
            AZ::u32 emitterOffset)
        {
            const AZ::u32 slots[3] = { 0, paramDataOffset, emitterOffset };
            for (int32_t slot = 0; slot < 3; ++slot)
            {
                auto mirror = static_cast<AtomGpuUniformBuffer*>(buffers[slot].Get());
                if (mirror == nullptr)
                {
                    continue;
                }
                const AZ::u32 size = aznumeric_cast<AZ::u32>(mirror->GetSize());
                if (slots[slot] + size > blob.size())
                {
                    continue;
                }
                memcpy(blob.data() + slots[slot], mirror->GetData(), size);
            }
        }

        static void PackComputeConstants(
            const std::array<Effekseer::Backend::UniformBufferRef, Effekseer::Backend::DispatchParameter::BufferSlotCount>& buffers,
            AZStd::vector<AZ::u8>& blob)
        {
            PackBlob(buffers.data(), blob,
                GpuParticleConstantsOffsets::ComputeParamData(),
                GpuParticleConstantsOffsets::ComputeEmitter());
        }

        static void PackRenderConstants(
            const std::array<Effekseer::Backend::UniformBufferRef, Effekseer::Backend::DrawParameter::BufferSlotCount>& buffers,
            AZStd::vector<AZ::u8>& blob)
        {
            PackBlob(buffers.data(), blob,
                GpuParticleConstantsOffsets::RenderParamData(),
                GpuParticleConstantsOffsets::RenderEmitter());
        }

        static Effekseer::Backend::StorageBufferRef StorageAt(
            const std::array<Effekseer::Backend::ResourceBinder, Effekseer::Backend::DispatchParameter::ResourceSlotCount>& binders,
            int32_t slot)
        {
            const auto* storage = std::get_if<Effekseer::Backend::StorageBufferBinder>(&binders[slot]);
            return storage != nullptr ? storage->StorageBuffer : nullptr;
        }

        static Effekseer::Backend::TextureRef TextureAt(
            const std::array<Effekseer::Backend::ResourceBinder, Effekseer::Backend::DispatchParameter::ResourceSlotCount>& binders,
            int32_t slot)
        {
            const auto* texture = std::get_if<Effekseer::Backend::TextureBinder>(&binders[slot]);
            return texture != nullptr ? texture->Texture : nullptr;
        }

        static Effekseer::Backend::TextureWrapType WrapAt(
            const std::array<Effekseer::Backend::ResourceBinder, Effekseer::Backend::DispatchParameter::ResourceSlotCount>& binders,
            int32_t slot)
        {
            const auto* texture = std::get_if<Effekseer::Backend::TextureBinder>(&binders[slot]);
            return texture != nullptr ? texture->WrapType : Effekseer::Backend::TextureWrapType::Clamp;
        }

        static Effekseer::Backend::TextureSamplingType SamplingAt(
            const std::array<Effekseer::Backend::ResourceBinder, Effekseer::Backend::DispatchParameter::ResourceSlotCount>& binders,
            int32_t slot)
        {
            const auto* texture = std::get_if<Effekseer::Backend::TextureBinder>(&binders[slot]);
            return texture != nullptr ? texture->SamplingType : Effekseer::Backend::TextureSamplingType::Linear;
        }

        static void BindStorage(
            AZ::Data::Instance<AZ::RPI::ShaderResourceGroup>& srg,
            const AZ::RHI::ShaderInputBufferIndex& index,
            const Effekseer::Backend::StorageBufferRef& buffer)
        {
            auto storage = static_cast<AtomGpuStorageBuffer*>(buffer.Get());
            if (!index.IsValid() || storage == nullptr || storage->GetView() == nullptr)
            {
                return;
            }
            srg->SetBufferView(index, storage->GetView());
        }

        static void BindTexture(
            AZ::Data::Instance<AZ::RPI::ShaderResourceGroup>& srg,
            const AZ::RHI::ShaderInputImageIndex& imageIndex,
            const AZ::RHI::ShaderInputSamplerIndex& samplerIndex,
            const Effekseer::Backend::TextureRef& texture,
            Effekseer::Backend::TextureWrapType wrap,
            Effekseer::Backend::TextureSamplingType sampling)
        {
            auto gpuTexture = static_cast<AtomGpuTexture*>(texture.Get());
            if (gpuTexture != nullptr && gpuTexture->GetView() != nullptr && imageIndex.IsValid())
            {
                srg->SetImageView(imageIndex, gpuTexture->GetView());
            }
            if (samplerIndex.IsValid())
            {
                srg->SetSampler(samplerIndex, MakeSampler(wrap, sampling));
            }
        }

        Effekseer::Manager* m_manager = nullptr;
        AtomRenderer* m_renderer = nullptr;
        Effekseer::RefPtr<GemGpuParticleFactory> m_factory;
        Effekseer::GpuParticleSystemRef m_system;
        AZ::Data::Asset<AZ::RPI::ShaderAsset> m_shaderAssets[ShaderAssetCount];
        bool m_enableRequested = false;
        bool m_systemActive = false;
        bool m_depthIsReversed = true;
        AZ::u64 m_frameIndex = 0;
        AZ::u32 m_bufferCounter = 0;

        const AZ::RPI::RenderPass* m_currentDrawPass = nullptr;
        AZStd::unordered_map<const AZ::RPI::Shader*, ShaderEntry> m_shaders;
        AZStd::vector<QueuedDispatch> m_computeQueue;
        AZStd::unordered_map<const AZ::RPI::RenderPass*, AZStd::vector<QueuedDraw>> m_drawQueues;
        AZStd::unordered_map<const AZ::RPI::RenderPass*, AZ::u64> m_drawQueuedFrame;
    };

    GpuParticleBackend::GpuParticleBackend()
        : m_impl(AZStd::make_unique<Impl>())
    {
    }

    GpuParticleBackend::~GpuParticleBackend() = default;

    Effekseer::Backend::UniformBufferRef GpuParticleBackend::CreateUniformBuffer(int32_t size, const void* initialData)
    {
        return m_impl->CreateUniformBuffer(size, initialData);
    }

    bool GpuParticleBackend::UpdateUniformBuffer(
        Effekseer::Backend::UniformBufferRef& buffer, int32_t size, int32_t offset, const void* data)
    {
        return m_impl->UpdateUniformBuffer(buffer, size, offset, data);
    }

    Effekseer::Backend::StorageBufferRef GpuParticleBackend::CreateStorageBuffer(
        int32_t elementCount, int32_t elementSize, const void* initialData, Effekseer::Backend::StorageBufferUsage usage)
    {
        return m_impl->CreateStorageBuffer(elementCount, elementSize, initialData, usage);
    }

    Effekseer::Backend::TextureRef GpuParticleBackend::CreateTexture(
        const Effekseer::Backend::TextureParameter& param, const Effekseer::CustomVector<uint8_t>& initialData)
    {
        return m_impl->CreateTexture(param, initialData);
    }

    Effekseer::Backend::VertexLayoutRef GpuParticleBackend::CreateVertexLayout(
        const Effekseer::Backend::VertexLayoutElement* elements, int32_t elementCount)
    {
        return m_impl->CreateVertexLayout(elements, elementCount);
    }

    Effekseer::Backend::PipelineStateRef GpuParticleBackend::CreatePipelineState(
        const Effekseer::Backend::PipelineStateParameter& param)
    {
        return m_impl->CreatePipelineState(param);
    }

    void GpuParticleBackend::Dispatch(const Effekseer::Backend::DispatchParameter& param)
    {
        m_impl->Dispatch(param);
    }

    void GpuParticleBackend::Draw(const Effekseer::Backend::DrawParameter& param)
    {
        m_impl->Draw(param);
    }

    bool GpuParticleBackend::IsSystemActive() const
    {
        return m_impl->IsSystemActive();
    }

    void GpuParticleBackend::MarkEnableRequested()
    {
        m_impl->MarkEnableRequested();
    }

    void GpuParticleBackend::InstallFactory(
        Effekseer::Manager* manager, Effekseer::Backend::GraphicsDeviceRef device, AtomRenderer* renderer)
    {
        m_impl->InstallFactory(manager, device, this, renderer);
    }

    void GpuParticleBackend::Shutdown()
    {
        m_impl->Shutdown();
    }

    void GpuParticleBackend::DiscardPendingWork()
    {
        m_impl->DiscardPendingWork();
    }

    void GpuParticleBackend::SetDrawPass(const AZ::RPI::RenderPass* pass)
    {
        m_impl->SetDrawPass(pass);
    }

    void GpuParticleBackend::SetDepthIsReversed(bool reversed)
    {
        m_impl->SetDepthIsReversed(reversed);
    }

    void GpuParticleBackend::ExecuteCompute(const AZ::RHI::FrameGraphExecuteContext& context)
    {
        m_impl->ExecuteCompute(context);
    }

    void GpuParticleBackend::ExecuteDraws(const AZ::RHI::FrameGraphExecuteContext& context, AZ::RPI::RenderPass* pass)
    {
        m_impl->ExecuteDraws(context, pass);
    }

    bool GpuParticleBackend::HasComputeWork() const
    {
        return m_impl->HasComputeWork();
    }

    bool GpuParticleBackend::HasDrawWork() const
    {
        return m_impl->HasDrawWork();
    }

    AZ::u32 GpuParticleBackend::GetQueuedDrawCount(const AZ::RPI::RenderPass* pass) const
    {
        return m_impl->GetQueuedDrawCount(pass);
    }

    AZ::RPI::Ptr<EffekseerGpuComputePass> EffekseerGpuComputePass::Create(const AZ::RPI::PassDescriptor& descriptor)
    {
        return aznew EffekseerGpuComputePass(descriptor);
    }

    EffekseerGpuComputePass::EffekseerGpuComputePass(const AZ::RPI::PassDescriptor& descriptor)
        : AZ::RPI::RenderPass(descriptor)
    {
    }

    void EffekseerGpuComputePass::SetBackend(GpuParticleBackend* backend)
    {
        m_backend = backend;
    }

    void EffekseerGpuComputePass::SetExecuteBeforePass(AZ::RPI::Pass* pass)
    {
        m_executeBeforePasses.clear();
        if (pass != nullptr)
        {
            m_executeBeforePasses.push_back(pass);
        }
    }

    void EffekseerGpuComputePass::SetupFrameGraphDependencies(AZ::RHI::FrameGraphInterface frameGraph)
    {
        AZ::RPI::RenderPass::SetupFrameGraphDependencies(frameGraph);
        frameGraph.SetEstimatedItemCount(MaxDispatchesPerFrame);
    }

    void EffekseerGpuComputePass::BuildCommandListInternal(const AZ::RHI::FrameGraphExecuteContext& context)
    {
        if (m_backend != nullptr)
        {
            m_backend->ExecuteCompute(context);
        }
    }
}
