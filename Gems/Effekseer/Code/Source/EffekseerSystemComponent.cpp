/*
 * Copyright (c) Contributors to the Open 3D Engine Project.
 * For complete copyright and license terms please see the LICENSE at the root of this distribution.
 *
 * SPDX-License-Identifier: Apache-2.0 OR MIT
 *
 */

#include <EffekseerSystemComponent.h>

#include <EffekseerInternal.h>

#include <Rendering/EffekseerFeatureProcessor.h>
#include <Rendering/EffekseerRasterPass.h>
#include <Runtime/EffekseerSceneLighting.h>

#include <Atom/RPI.Reflect/Pass/PassTemplate.h>

#include <Atom/RPI.Public/FeatureProcessorFactory.h>

#include <AzCore/Asset/AssetManager.h>
#include <AzCore/Serialization/EditContext.h>
#include <AzCore/Serialization/SerializeContext.h>

#include <Effekseer/EffekseerBus.h>
#include <Effekseer/EffekseerTypeIds.h>

namespace EffekseerGem
{
    namespace
    {
        constexpr const char* PassTemplatesPath = "Passes/EffekseerPassTemplates.azasset";
    }

    void EffekseerSystemComponent::Reflect(AZ::ReflectContext* context)
    {
        EffekseerEffectAsset::Reflect(context);
        EffekseerModelAsset::Reflect(context);
        EffekseerMaterialAsset::Reflect(context);
        EffekseerCurveAsset::Reflect(context);
        EffekseerSoundAsset::Reflect(context);
        EffekseerFeatureProcessor::Reflect(context);

        if (AZ::BehaviorContext* behaviorContext = azrtti_cast<AZ::BehaviorContext*>(context))
        {
            behaviorContext->Class<EffectPlayParams>("EffekseerPlayParams")
                ->Attribute(AZ::Script::Attributes::Category, "Effekseer")
                ->Attribute(AZ::Script::Attributes::Scope, AZ::Script::Attributes::ScopeFlags::Common)
                ->Constructor()
                ->Property("scale", BehaviorValueProperty(&EffectPlayParams::m_scale))
                ->Attribute(AZ::Script::Attributes::ToolTip, "Uniform size multiplier on top of the entity's scale.")
                ->Property("speed", BehaviorValueProperty(&EffectPlayParams::m_speed))
                ->Attribute(AZ::Script::Attributes::ToolTip, "Playback speed multiplier; 1 plays at the authored speed.")
                ->Property("loop", BehaviorValueProperty(&EffectPlayParams::m_loop))
                ->Attribute(AZ::Script::Attributes::ToolTip, "Restart the effect when it finishes.")
                ->Property("color", BehaviorValueProperty(&EffectPlayParams::m_color))
                ->Attribute(AZ::Script::Attributes::ToolTip, "Tint multiplied into every particle of this instance.")
                ->Property("startFrame", BehaviorValueProperty(&EffectPlayParams::m_startFrame))
                ->Attribute(AZ::Script::Attributes::ToolTip, "Frame (1/60 s) to start at; 0 starts at the beginning.")
                ->Property("randomSeed", BehaviorValueProperty(&EffectPlayParams::m_randomSeed))
                ->Attribute(AZ::Script::Attributes::ToolTip, "Random seed; 0 lets Effekseer choose a new one per play.")
                ->Property("layer", BehaviorValueProperty(&EffectPlayParams::m_layer))
                ->Attribute(AZ::Script::Attributes::ToolTip, "Manager layer (0-31); camera culling masks select layers.")
                ->Property("wireframe", BehaviorValueProperty(&EffectPlayParams::m_wireframe))
                ->Attribute(AZ::Script::Attributes::ToolTip, "Draw this instance's model particles as wireframe.")
                ->Property("collideWithWorld", BehaviorValueProperty(&EffectPlayParams::m_collideWithWorld))
                ->Attribute(AZ::Script::Attributes::ToolTip, "Particles collide with level colliders; costs a physics sweep per colliding particle.");

            behaviorContext->EBus<EffekseerEffectRequestBus>("EffekseerEffectRequestBus")
                ->Attribute(AZ::Script::Attributes::Category, "Effekseer")
                ->Attribute(AZ::Script::Attributes::Scope, AZ::Script::Attributes::ScopeFlags::Common)
                ->Event("Play", &EffekseerEffectRequests::Play)
                ->Event("PlayFromFrame", &EffekseerEffectRequests::PlayFromFrame)
                ->Event("Stop", &EffekseerEffectRequests::Stop)
                ->Event("Pause", &EffekseerEffectRequests::Pause)
                ->Event("IsPlaying", &EffekseerEffectRequests::IsPlaying)
                ->Event("SetSpeed", &EffekseerEffectRequests::SetSpeed)
                ->Event("SetScale", &EffekseerEffectRequests::SetScale)
                ->Event("SetColor", &EffekseerEffectRequests::SetColor)
                ->Event("SetLoop", &EffekseerEffectRequests::SetLoop)
                ->Event("SetEffectAsset", &EffekseerEffectRequests::SetEffectAsset)
                ->Event("SetDynamicInput", &EffekseerEffectRequests::SetDynamicInput)
                ->Event("SetTargetLocation", &EffekseerEffectRequests::SetTargetLocation)
                ->Event("SetTargetEntity", &EffekseerEffectRequests::SetTargetEntity)
                ->Event("SendTrigger", &EffekseerEffectRequests::SendTrigger)
                ->Event("SetLayer", &EffekseerEffectRequests::SetLayer)
                ->Event("SetCollideWithWorld", &EffekseerEffectRequests::SetCollideWithWorld)
                ->Event("SetRandomSeed", &EffekseerEffectRequests::SetRandomSeed);

            behaviorContext->EBus<EffekseerEffectNotificationBus>("EffekseerEffectNotificationBus")
                ->Attribute(AZ::Script::Attributes::Category, "Effekseer")
                ->Attribute(AZ::Script::Attributes::Scope, AZ::Script::Attributes::ScopeFlags::Common)
                ->Event("OnEffectFinished", &EffekseerEffectNotifications::OnEffectFinished);
        }
    }

    void EffekseerSystemComponent::GetProvidedServices(AZ::ComponentDescriptor::DependencyArrayType& provided)
    {
        provided.push_back(AZ_CRC_CE("EffekseerService"));
        provided.push_back(AzFramework::s_GenericAssetRegistrar);
    }

    void EffekseerSystemComponent::GetRequiredServices(AZ::ComponentDescriptor::DependencyArrayType& required)
    {
        required.push_back(AZ_CRC_CE("AssetCatalogService"));
    }

    void EffekseerSystemComponent::GetIncompatibleServices(AZ::ComponentDescriptor::DependencyArrayType& incompatible)
    {
        incompatible.push_back(AZ_CRC_CE("EffekseerService"));
    }

    void EffekseerSystemComponent::Activate()
    {
        const auto addHandler = [this](auto handler)
        {
            handler->Register();
            m_assetHandlers.push_back(AZStd::move(handler));
        };

        for (const char* extension : { "efkefc", "efk" })
        {
            addHandler(AZStd::make_unique<AzFramework::GenericAssetHandler<EffekseerEffectAsset>>(
                EffekseerEffectAsset::DisplayName, "Effects", extension));
        }

        addHandler(AZStd::make_unique<AzFramework::GenericAssetHandler<EffekseerModelAsset>>(
            EffekseerModelAsset::DisplayName, "Effekseer Models", EffekseerModelAsset::Extension));

        addHandler(AZStd::make_unique<AzFramework::GenericAssetHandler<EffekseerMaterialAsset>>(
            EffekseerMaterialAsset::DisplayName, "Effekseer Materials", "efkmat"));

        addHandler(AZStd::make_unique<AzFramework::GenericAssetHandler<EffekseerCurveAsset>>(
            EffekseerCurveAsset::DisplayName, "Effekseer Curves", EffekseerCurveAsset::Extension));

        addHandler(AZStd::make_unique<AzFramework::GenericAssetHandler<EffekseerSoundAsset>>(
            EffekseerSoundAsset::DisplayName, "Effekseer Sounds", EffekseerSoundAsset::Extension));

        if (AZ::RPI::PassSystemInterface* passSystem = AZ::RPI::PassSystemInterface::Get())
        {
            m_loadTemplatesHandler = AZ::RPI::PassSystemInterface::OnReadyLoadTemplatesEvent::Handler(
                [this]()
                {
                    this->LoadPassTemplateMappings();
                });
            passSystem->ConnectEvent(m_loadTemplatesHandler);
        }
        else
        {
            AZ_Error(LogWindow, false, "The RPI pass system is unavailable; the Effekseer pass cannot be registered.");
        }

        if (AZ::RPI::FeatureProcessorFactory* featureProcessorFactory = AZ::RPI::FeatureProcessorFactory::Get())
        {
            featureProcessorFactory->RegisterFeatureProcessor<EffekseerFeatureProcessor>();
        }
        else
        {
            AZ_Error(LogWindow, false, "The RPI feature processor factory is unavailable; Effekseer effects will not render.");
        }

        m_collisionHandler.Connect();

        EffekseerSceneLighting::CreateInstance();
    }

    void EffekseerSystemComponent::Deactivate()
    {
        EffekseerSceneLighting::DestroyInstance();

        m_collisionHandler.Disconnect();

        if (AZ::RPI::FeatureProcessorFactory* featureProcessorFactory = AZ::RPI::FeatureProcessorFactory::Get())
        {
            featureProcessorFactory->UnregisterFeatureProcessor<EffekseerFeatureProcessor>();
        }

        m_loadTemplatesHandler.Disconnect();

        if (AZ::Data::AssetManager::IsReady())
        {
            for (auto& handler : m_assetHandlers)
            {
                AZ::Data::AssetManager::Instance().UnregisterHandler(handler.get());
            }
        }
        m_assetHandlers.clear();
    }

    void EffekseerSystemComponent::LoadPassTemplateMappings()
    {
        if (AZ::RPI::PassSystemInterface* passSystem = AZ::RPI::PassSystemInterface::Get())
        {
            passSystem->AddPassCreator(
                AZ::Name("EffekseerRasterPass"), &Rendering::EffekseerRasterPass::Create);
            passSystem->AddPassCreator(
                AZ::Name(Rendering::EffekseerBackgroundCopyPass::PassClassName), &Rendering::EffekseerBackgroundCopyPass::Create);

            const AZ::Name copyTemplateName(Rendering::EffekseerBackgroundCopyPass::TemplateName);
            if (!passSystem->HasTemplate(copyTemplateName))
            {
                if (const auto engineCopyTemplate = passSystem->GetPassTemplate(AZ::Name("CopyPassTemplate")))
                {
                    AZStd::shared_ptr<AZ::RPI::PassTemplate> copyTemplate = engineCopyTemplate->Clone();
                    copyTemplate->m_name = copyTemplateName;
                    copyTemplate->m_passClass = AZ::Name(Rendering::EffekseerBackgroundCopyPass::PassClassName);
                    passSystem->AddPassTemplate(copyTemplateName, copyTemplate);
                }
            }

            if (!passSystem->LoadPassTemplateMappings(PassTemplatesPath))
            {
                AZ_Error(LogWindow, false,
                    "Failed to load the Effekseer pass template mappings from '%s'. Effects will not render.",
                    PassTemplatesPath);
            }
        }
    }
}
