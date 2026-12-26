/*
 * Copyright (c) Contributors to the Open 3D Engine Project.
 * For complete copyright and license terms please see the LICENSE at the root of this distribution.
 *
 * SPDX-License-Identifier: Apache-2.0 OR MIT
 *
 */

#pragma once

#include <Atom/RPI.Public/Pass/CopyPass.h>
#include <Atom/RPI.Public/Pass/RasterPass.h>

namespace AZ::RHI
{
    class FrameGraphCompileContext;
    class FrameGraphExecuteContext;
    class ImageView;
}

namespace EffekseerGem::Rendering
{
    class GpuParticleBackend;
    class EffekseerRasterPass final : public AZ::RPI::RasterPass
    {
    public:
        AZ_RTTI(EffekseerRasterPass, "{3E0C7D52-9B14-4A6F-8C2D-5E7F1A9B3C4D}", AZ::RPI::RasterPass);
        AZ_CLASS_ALLOCATOR(EffekseerRasterPass, AZ::SystemAllocator);

        static AZ::RPI::Ptr<EffekseerRasterPass> Create(const AZ::RPI::PassDescriptor& descriptor);

        void SetBackend(GpuParticleBackend* backend);

        AZ::RPI::Ptr<AZ::RPI::PassAttachment> GetOwnedBackgroundAttachment() const;

        const AZ::RHI::ImageView* GetDepthImageView() const { return m_depthImageView; }

        ~EffekseerRasterPass() override = default;

    private:
        explicit EffekseerRasterPass(const AZ::RPI::PassDescriptor& descriptor);

        void SetupFrameGraphDependencies(AZ::RHI::FrameGraphInterface frameGraph) override;
        void BuildInternal() override;
        void CompileResources(const AZ::RHI::FrameGraphCompileContext& context) override;
        void FrameBeginInternal(AZ::RPI::Pass::FramePrepareParams params) override;
        void ResetInternal() override;
        void BuildCommandListInternal(const AZ::RHI::FrameGraphExecuteContext& context) override;

        AZ::RPI::Ptr<AZ::RPI::PassAttachment> m_backgroundAttachment;
        GpuParticleBackend* m_gpuParticles = nullptr;
        const AZ::RHI::ImageView* m_depthImageView = nullptr;
    };

    class EffekseerBackgroundCopyPass final : public AZ::RPI::CopyPass
    {
    public:
        AZ_RTTI(EffekseerBackgroundCopyPass, "{14387E8A-67BA-42DD-8C55-513D94D5B930}", AZ::RPI::CopyPass);
        AZ_CLASS_ALLOCATOR(EffekseerBackgroundCopyPass, AZ::SystemAllocator);

        static constexpr const char* PassClassName = "EffekseerBackgroundCopyPass";
        static constexpr const char* TemplateName = "EffekseerBackgroundCopyTemplate";

        static AZ::RPI::Ptr<EffekseerBackgroundCopyPass> Create(const AZ::RPI::PassDescriptor& descriptor);

        void BindBackground(AZ::RPI::Ptr<AZ::RPI::PassAttachment> background);

        ~EffekseerBackgroundCopyPass() override = default;

    private:
        explicit EffekseerBackgroundCopyPass(const AZ::RPI::PassDescriptor& descriptor);

        void InitializeInternal() override;
    };
}
