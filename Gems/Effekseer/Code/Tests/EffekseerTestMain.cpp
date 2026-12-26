/*
 * Copyright (c) Contributors to the Open 3D Engine Project.
 * For complete copyright and license terms please see the LICENSE at the root of this distribution.
 *
 * SPDX-License-Identifier: Apache-2.0 OR MIT
 *
 */

#include <AzTest/AzTest.h>

#include <AzCore/IO/FileIO.h>

#include <AzFramework/IO/LocalFileIO.h>
#include <AzCore/std/smart_ptr/unique_ptr.h>

namespace
{
    class FileIOSetupEnvironment final : public ::testing::Environment
    {
    public:
        void SetUp() override
        {
            if (AZ::IO::FileIOBase::GetInstance() != nullptr)
            {
                return;
            }

            m_fileIO = AZStd::make_unique<AZ::IO::LocalFileIO>();
            AZ::IO::FileIOBase::SetInstance(m_fileIO.get());
            m_owned = true;
        }

        void TearDown() override
        {
            if (m_owned)
            {
                AZ::IO::FileIOBase::SetInstance(nullptr);
                m_fileIO.reset();
                m_owned = false;
            }
        }

    private:
        AZStd::unique_ptr<AZ::IO::LocalFileIO> m_fileIO;
        bool m_owned = false;
    };

    const bool s_fileIOEnvironmentRegistered = []()
    {
        ::testing::AddGlobalTestEnvironment(new FileIOSetupEnvironment());
        return true;
    }();
}

AZ_UNIT_TEST_HOOK(DEFAULT_UNIT_TEST_ENV);
