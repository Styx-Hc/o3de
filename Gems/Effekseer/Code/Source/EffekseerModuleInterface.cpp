/*
 * Copyright (c) Contributors to the Open 3D Engine Project.
 * For complete copyright and license terms please see the LICENSE at the root of this distribution.
 *
 * SPDX-License-Identifier: Apache-2.0 OR MIT
 *
 */

#include <EffekseerModuleInterface.h>

#include <AzCore/Memory/Memory.h>

#include <Effekseer/EffekseerTypeIds.h>

#include <EffekseerEffectComponent.h>
#include <EffekseerSystemComponent.h>

namespace EffekseerGem
{
    AZ_TYPE_INFO_WITH_NAME_IMPL(EffekseerModuleInterface, "EffekseerModuleInterface", EffekseerModuleInterfaceTypeId);
    AZ_RTTI_NO_TYPE_INFO_IMPL(EffekseerModuleInterface, AZ::Module);
    AZ_CLASS_ALLOCATOR_IMPL(EffekseerModuleInterface, AZ::SystemAllocator);

    EffekseerModuleInterface::EffekseerModuleInterface()
    {
        m_descriptors.insert(m_descriptors.end(), {
            EffekseerSystemComponent::CreateDescriptor(),
            EffekseerEffectComponent::CreateDescriptor(),
        });
    }

    AZ::ComponentTypeList EffekseerModuleInterface::GetRequiredSystemComponents() const
    {
        return AZ::ComponentTypeList{
            azrtti_typeid<EffekseerSystemComponent>(),
        };
    }
}
