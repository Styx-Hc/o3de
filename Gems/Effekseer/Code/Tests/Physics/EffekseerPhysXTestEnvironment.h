/*
 * Copyright (c) Contributors to the Open 3D Engine Project.
 * For complete copyright and license terms please see the LICENSE at the root of this distribution.
 *
 * SPDX-License-Identifier: Apache-2.0 OR MIT
 *
 */

#pragma once

#include <AzTest/AzTest.h>

#include <AzCore/Component/ComponentApplication.h>
#include <AzCore/std/smart_ptr/unique_ptr.h>

#include <AzFramework/IO/LocalFileIO.h>

namespace AZ
{
    class Entity;
}

namespace PhysX
{
    class PhysXSystem;
}

namespace EffekseerGem
{
    class PhysXTestApplication final : public AZ::ComponentApplication
    {
    public:
        AZ_CLASS_ALLOCATOR(PhysXTestApplication, AZ::SystemAllocator);

        PhysXTestApplication();
        ~PhysXTestApplication() override;

        AZ::ComponentTypeList GetRequiredSystemComponents() const override;
        void CreateReflectionManager() override;
        void Destroy() override;

    private:
        AZStd::unique_ptr<PhysX::PhysXSystem> m_physXSystem;
    };

    class PhysXTestEnvironment : public AZ::Test::ITestEnvironment
    {
    public:
        void SetupEnvironment() override;
        void TeardownEnvironment() override;

    private:
        AZStd::unique_ptr<AZ::IO::LocalFileIO> m_fileIO;
        PhysXTestApplication* m_application = nullptr;
        AZ::Entity* m_systemEntity = nullptr;
    };
}
