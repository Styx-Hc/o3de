/*
 * Copyright (c) Contributors to the Open 3D Engine Project.
 * For complete copyright and license terms please see the LICENSE at the root of this distribution.
 *
 * SPDX-License-Identifier: Apache-2.0 OR MIT
 *
 */

#include "EffekseerPhysXTestEnvironment.h"

#include <AzCore/Asset/AssetManagerComponent.h>
#include <AzCore/Memory/AllocatorManager.h>
#include <AzCore/Component/ComponentApplicationBus.h>
#include <AzCore/Debug/Trace.h>
#include <AzCore/IO/Streamer/StreamerComponent.h>
#include <AzCore/Jobs/JobManagerComponent.h>
#include <AzCore/RTTI/ReflectionManager.h>
#include <AzCore/Serialization/SerializeContext.h>
#include <AzCore/Task/TaskGraphSystemComponent.h>

#include <AzFramework/Asset/AssetCatalogComponent.h>
#include <AzFramework/IO/LocalFileIO.h>
#include <AzFramework/Physics/Material/PhysicsMaterialSystemComponent.h>
#include <AzFramework/Physics/Utils.h>

#include <Configuration/PhysXSettingsRegistryManager.h>
#include <System/PhysXCookingParams.h>
#include <System/PhysXSystem.h>
#include <SystemComponent.h>

namespace EffekseerGem
{
    PhysXTestApplication::PhysXTestApplication()
        : m_physXSystem(AZStd::make_unique<PhysX::PhysXSystem>(
              AZStd::make_unique<PhysX::PhysXSettingsRegistryManager>(), PhysX::PxCooking::GetRealTimeCookingParams()))
    {
    }

    PhysXTestApplication::~PhysXTestApplication() = default;

    AZ::ComponentTypeList PhysXTestApplication::GetRequiredSystemComponents() const
    {
        AZ::ComponentTypeList components = AZ::ComponentApplication::GetRequiredSystemComponents();
        components.insert(
            components.end(),
            {
                azrtti_typeid<AZ::AssetManagerComponent>(),
                azrtti_typeid<AZ::JobManagerComponent>(),
                azrtti_typeid<AZ::TaskGraphSystemComponent>(),
                azrtti_typeid<AZ::StreamerComponent>(),
                azrtti_typeid<AzFramework::AssetCatalogComponent>(),
                azrtti_typeid<Physics::MaterialSystemComponent>(),
                azrtti_typeid<PhysX::SystemComponent>(),
            });
        return components;
    }

    void PhysXTestApplication::CreateReflectionManager()
    {
        AZ::ComponentApplication::CreateReflectionManager();

        RegisterComponentDescriptor(PhysX::SystemComponent::CreateDescriptor());
        RegisterComponentDescriptor(AzFramework::AssetCatalogComponent::CreateDescriptor());
        RegisterComponentDescriptor(Physics::MaterialSystemComponent::CreateDescriptor());
    }

    void PhysXTestApplication::Destroy()
    {
        AZ::ComponentApplication::Destroy();
        m_physXSystem->Shutdown();
    }

    void PhysXTestEnvironment::SetupEnvironment()
    {
        m_fileIO = AZStd::make_unique<AZ::IO::LocalFileIO>();
        AZ::IO::FileIOBase::SetInstance(m_fileIO.get());

        m_application = aznew PhysXTestApplication();

        AZ::ComponentApplication::Descriptor appDescriptor;
        appDescriptor.m_useExistingAllocator = true;

        AZ::ComponentApplication::StartupParameters startupParameters;
        m_systemEntity = m_application->Create(appDescriptor, startupParameters);
        AZ_Assert(m_systemEntity != nullptr, "The PhysX test application failed to create its system entity.");

        AZ::SerializeContext* serializeContext = nullptr;
        AZ::ComponentApplicationBus::BroadcastResult(
            serializeContext, &AZ::ComponentApplicationBus::Events::GetSerializeContext);
        if (serializeContext != nullptr)
        {
            Physics::ReflectionUtils::ReflectPhysicsApi(serializeContext);
        }

        m_systemEntity->Init();
        m_systemEntity->Activate();
    }

    void PhysXTestEnvironment::TeardownEnvironment()
    {
        m_systemEntity = nullptr;

        if (m_application != nullptr)
        {
            m_application->Destroy();
            delete m_application;
            m_application = nullptr;
        }

        AZ::IO::FileIOBase::SetInstance(nullptr);
        m_fileIO.reset();

        AZ::GetGlobalSerializeContextModule().Cleanup();
        AZ::AllocatorManager::Instance().GarbageCollect();
    }
}

AZ_UNIT_TEST_HOOK(new EffekseerGem::PhysXTestEnvironment);
