/*
 * Copyright (c) Contributors to the Open 3D Engine Project.
 * For complete copyright and license terms please see the LICENSE at the root of this distribution.
 *
 * SPDX-License-Identifier: Apache-2.0 OR MIT
 *
 */

#include <Rendering/EffekseerRasterPass.h>

#include <Rendering/EffekseerGpuParticles.h>

#include <Atom/RHI/FrameGraphCompileContext.h>
#include <Atom/RHI.Reflect/AttachmentEnums.h>
#include <Atom/RPI.Public/RenderPipeline.h>
#include <Atom/RPI.Reflect/Pass/PassName.h>

#include <AzCore/std/algorithm.h>

namespace EffekseerGem::Rendering
{
    namespace
    {
        constexpr const char* BackgroundAttachmentName = "EffekseerBackground";
        constexpr const char* EffekseerPassName = "EffekseerPass";
    }

    AZ::RPI::Ptr<EffekseerRasterPass> EffekseerRasterPass::Create(const AZ::RPI::PassDescriptor& descriptor)
    {
        return aznew EffekseerRasterPass(descriptor);
    }

    EffekseerRasterPass::EffekseerRasterPass(const AZ::RPI::PassDescriptor& descriptor)
        : AZ::RPI::RasterPass(descriptor)
    {
    }

    void EffekseerRasterPass::SetBackend(GpuParticleBackend* backend)
    {
        m_gpuParticles = backend;
    }

    AZ::RPI::Ptr<AZ::RPI::PassAttachment> EffekseerRasterPass::GetOwnedBackgroundAttachment() const
    {
        return FindOwnedAttachment(AZ::Name(BackgroundAttachmentName));
    }

    void EffekseerRasterPass::SetupFrameGraphDependencies(AZ::RHI::FrameGraphInterface frameGraph)
    {
        AZ::RPI::RasterPass::SetupFrameGraphDependencies(frameGraph);

        if (m_gpuParticles != nullptr)
        {
            frameGraph.SetEstimatedItemCount(
                aznumeric_cast<AZ::u32>(m_drawListView.size()) + m_gpuParticles->GetQueuedDrawCount(this));
        }
    }

    void EffekseerRasterPass::BuildInternal()
    {
        AZ::RPI::RasterPass::BuildInternal();

        m_backgroundAttachment = FindOwnedAttachment(AZ::Name(BackgroundAttachmentName));
        if (m_backgroundAttachment &&
            UpdateImportedAttachmentImage(
                m_backgroundAttachment,
                AZ::RHI::ImageBindFlags::ShaderRead | AZ::RHI::ImageBindFlags::CopyWrite,
                AZ::RHI::ImageAspectFlags::Color))
        {
            if (AZ::RPI::PassAttachmentBinding* backgroundBinding = FindAttachmentBinding(AZ::Name(BackgroundAttachmentName));
                backgroundBinding != nullptr && backgroundBinding->GetAttachment() == nullptr)
            {
                backgroundBinding->SetAttachment(m_backgroundAttachment);
            }
        }

        if (AZ::RPI::PassAttachmentBinding* depthInput = FindAttachmentBinding(AZ::Name("DepthInput"));
            depthInput != nullptr && depthInput->GetAttachment() == nullptr)
        {
            if (AZ::RPI::PassAttachmentBinding* depth = FindAttachmentBinding(AZ::Name("DepthStencil"));
                depth != nullptr && depth->GetAttachment() != nullptr)
            {
                depthInput->SetAttachment(depth->GetAttachment());
            }
            else if (AZ::RPI::PassAttachmentBinding* background = FindAttachmentBinding(AZ::Name(BackgroundAttachmentName));
                background != nullptr && background->GetAttachment() != nullptr)
            {
                depthInput->SetAttachment(background->GetAttachment());
            }
        }
    }

    void EffekseerRasterPass::FrameBeginInternal(AZ::RPI::Pass::FramePrepareParams params)
    {
        if (m_backgroundAttachment)
        {
            UpdateImportedAttachmentImage(
                m_backgroundAttachment,
                AZ::RHI::ImageBindFlags::ShaderRead | AZ::RHI::ImageBindFlags::CopyWrite,
                AZ::RHI::ImageAspectFlags::Color);
        }

        AZ::RPI::RasterPass::FrameBeginInternal(params);
    }

    void EffekseerRasterPass::CompileResources(const AZ::RHI::FrameGraphCompileContext& context)
    {
        AZ::RPI::RasterPass::CompileResources(context);

        m_depthImageView = nullptr;

        if (AZ::RPI::PassAttachmentBinding* depthInput = FindAttachmentBinding(AZ::Name("DepthInput")))
        {
            const AZ::RPI::Ptr<AZ::RPI::PassAttachment>& attachment = depthInput->GetAttachment();
            if (attachment != nullptr && attachment->GetAttachmentType() == AZ::RHI::AttachmentType::Image &&
                attachment.get() != m_backgroundAttachment.get())
            {
                m_depthImageView = context.GetImageView(attachment->GetAttachmentId(),
                    depthInput->m_unifiedScopeDesc.GetImageViewDescriptor(), depthInput->m_scopeAttachmentUsage);
            }
        }
    }

    void EffekseerRasterPass::ResetInternal()
    {
        m_backgroundAttachment = nullptr;
        m_depthImageView = nullptr;
        AZ::RPI::RasterPass::ResetInternal();
    }

    void EffekseerRasterPass::BuildCommandListInternal(const AZ::RHI::FrameGraphExecuteContext& context)
    {
        AZ::RPI::RasterPass::BuildCommandListInternal(context);

        if (m_gpuParticles != nullptr)
        {
            m_gpuParticles->ExecuteDraws(context, this);
        }
    }

    AZ::RPI::Ptr<EffekseerBackgroundCopyPass> EffekseerBackgroundCopyPass::Create(const AZ::RPI::PassDescriptor& descriptor)
    {
        return aznew EffekseerBackgroundCopyPass(descriptor);
    }

    EffekseerBackgroundCopyPass::EffekseerBackgroundCopyPass(const AZ::RPI::PassDescriptor& descriptor)
        : AZ::RPI::CopyPass(descriptor)
    {
    }

    void EffekseerBackgroundCopyPass::BindBackground(AZ::RPI::Ptr<AZ::RPI::PassAttachment> background)
    {
        if (background == nullptr || background->m_importedResource == nullptr || GetOutputCount() != 1)
        {
            return;
        }

        AZ::RPI::PassAttachmentBinding& output = GetOutputBinding(0);
        const AZ::RPI::Ptr<AZ::RPI::PassAttachment> previous = output.GetAttachment();
        if (previous == background)
        {
            return;
        }

        if (previous != nullptr)
        {
            AZStd::erase(m_ownedAttachments, previous);
        }
        output.SetOriginalAttachment(background);
    }

    void EffekseerBackgroundCopyPass::InitializeInternal()
    {
        AZ::RPI::CopyPass::InitializeInternal();

        if (m_pipeline != nullptr)
        {
            if (auto* effekseerPass =
                    azrtti_cast<EffekseerRasterPass*>(m_pipeline->FindFirstPass(AZ::Name(EffekseerPassName)).get()))
            {
                BindBackground(effekseerPass->GetOwnedBackgroundAttachment());
            }
        }
    }
}
