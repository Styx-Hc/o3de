/*
 * Copyright (c) Contributors to the Open 3D Engine Project.
 * For complete copyright and license terms please see the LICENSE at the root of this distribution.
 *
 * SPDX-License-Identifier: Apache-2.0 OR MIT
 *
 */

#pragma once

#include <Effekseer/EffekseerCurveAsset.h>
#include <Effekseer/EffekseerEffectAsset.h>
#include <Effekseer/EffekseerMaterialAsset.h>
#include <Effekseer/EffekseerModelAsset.h>
#include <Effekseer/EffekseerSoundAsset.h>

#include <Physics/EffekseerPhysicsCollision.h>

#include <AzCore/Component/Component.h>
#include <AzCore/std/containers/vector.h>
#include <AzFramework/Asset/GenericAssetHandler.h>

#include <Atom/RPI.Public/Pass/PassSystemInterface.h>

namespace EffekseerGem
{
    class EffekseerSystemComponent : public AZ::Component
    {
    public:
        AZ_COMPONENT(EffekseerSystemComponent, EffekseerSystemComponentTypeId);

        static void Reflect(AZ::ReflectContext* context);

        static void GetProvidedServices(AZ::ComponentDescriptor::DependencyArrayType& provided);
        static void GetRequiredServices(AZ::ComponentDescriptor::DependencyArrayType& required);
        static void GetIncompatibleServices(AZ::ComponentDescriptor::DependencyArrayType& incompatible);

        EffekseerSystemComponent() = default;
        ~EffekseerSystemComponent() override = default;

        void Activate() override;
        void Deactivate() override;

    private:
        void LoadPassTemplateMappings();

        AZStd::vector<AZStd::unique_ptr<AZ::Data::AssetHandler>> m_assetHandlers;
        AZ::RPI::PassSystemInterface::OnReadyLoadTemplatesEvent::Handler m_loadTemplatesHandler;
        PhysicsCollisionHandler m_collisionHandler;
    };
}
