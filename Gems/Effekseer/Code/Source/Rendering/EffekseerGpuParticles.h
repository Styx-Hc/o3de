/*
 * Copyright (c) Contributors to the Open 3D Engine Project.
 * For complete copyright and license terms please see the LICENSE at the root of this distribution.
 *
 * SPDX-License-Identifier: Apache-2.0 OR MIT
 *
 */

#pragma once

#include <AzCore/Math/Color.h>
#include <AzCore/Math/Vector3.h>
#include <AzCore/std/containers/vector.h>
#include <AzCore/std/smart_ptr/unique_ptr.h>
#include <AzCore/std/string/string.h>

#include <Atom/RPI.Public/Pass/RenderPass.h>

#include <Effekseer.h>
#include <EffekseerRendererCommon/EffekseerRenderer.GpuParticles.h>

namespace AZ
{
    namespace RHI
    {
        class CommandList;
        class FrameGraphExecuteContext;
        class FrameGraphInterface;
    }
    namespace RPI
    {
        class Pass;
        class RenderPass;
    }
}

namespace EffekseerGem::Rendering
{
    class AtomRenderer;

    namespace GpuParticleConstantsOffsets
    {
        AZ::u32 ComputeParamData();
        AZ::u32 ComputeEmitter();
        AZ::u32 RenderParamData();
        AZ::u32 RenderEmitter();
    }

    class GpuParticleBackend final
    {
    public:
        GpuParticleBackend();
        ~GpuParticleBackend();

        GpuParticleBackend(const GpuParticleBackend&) = delete;
        GpuParticleBackend& operator=(const GpuParticleBackend&) = delete;

        Effekseer::Backend::UniformBufferRef CreateUniformBuffer(int32_t size, const void* initialData);
        bool UpdateUniformBuffer(
            Effekseer::Backend::UniformBufferRef& buffer, int32_t size, int32_t offset, const void* data);
        Effekseer::Backend::StorageBufferRef CreateStorageBuffer(
            int32_t elementCount, int32_t elementSize, const void* initialData, Effekseer::Backend::StorageBufferUsage usage);
        Effekseer::Backend::TextureRef CreateTexture(
            const Effekseer::Backend::TextureParameter& param, const Effekseer::CustomVector<uint8_t>& initialData);
        Effekseer::Backend::VertexLayoutRef CreateVertexLayout(
            const Effekseer::Backend::VertexLayoutElement* elements, int32_t elementCount);
        Effekseer::Backend::PipelineStateRef CreatePipelineState(const Effekseer::Backend::PipelineStateParameter& param);
        void Dispatch(const Effekseer::Backend::DispatchParameter& param);
        void Draw(const Effekseer::Backend::DrawParameter& param);

        bool IsSystemActive() const;

        void MarkEnableRequested();

        void InstallFactory(
            Effekseer::Manager* manager, Effekseer::Backend::GraphicsDeviceRef device, AtomRenderer* renderer);

        void Shutdown();

        void DiscardPendingWork();

        void SetDrawPass(const AZ::RPI::RenderPass* pass);

        void SetDepthIsReversed(bool reversed);

        void ExecuteCompute(const AZ::RHI::FrameGraphExecuteContext& context);

        void ExecuteDraws(const AZ::RHI::FrameGraphExecuteContext& context, AZ::RPI::RenderPass* pass);

        bool HasComputeWork() const;
        bool HasDrawWork() const;

        AZ::u32 GetQueuedDrawCount(const AZ::RPI::RenderPass* pass) const;

    private:
        class Impl;
        AZStd::unique_ptr<Impl> m_impl;
    };

    class EffekseerGpuComputePass final : public AZ::RPI::RenderPass
    {
    public:
        AZ_RTTI(EffekseerGpuComputePass, "{7F2D9C41-5A6E-4B83-9D0C-84E1B7A35F62}", AZ::RPI::RenderPass);
        AZ_CLASS_ALLOCATOR(EffekseerGpuComputePass, AZ::SystemAllocator);

        static AZ::RPI::Ptr<EffekseerGpuComputePass> Create(const AZ::RPI::PassDescriptor& descriptor);

        void SetBackend(GpuParticleBackend* backend);

        void SetExecuteBeforePass(AZ::RPI::Pass* pass);

        ~EffekseerGpuComputePass() override = default;

    private:
        explicit EffekseerGpuComputePass(const AZ::RPI::PassDescriptor& descriptor);

        void SetupFrameGraphDependencies(AZ::RHI::FrameGraphInterface frameGraph) override;
        void BuildCommandListInternal(const AZ::RHI::FrameGraphExecuteContext& context) override;

        GpuParticleBackend* m_backend = nullptr;
    };
}
