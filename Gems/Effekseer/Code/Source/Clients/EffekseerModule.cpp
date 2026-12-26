/*
 * Copyright (c) Contributors to the Open 3D Engine Project.
 * For complete copyright and license terms please see the LICENSE at the root of this distribution.
 *
 * SPDX-License-Identifier: Apache-2.0 OR MIT
 *
 */

#include <EffekseerModuleInterface.h>

#include <Effekseer/EffekseerTypeIds.h>

namespace EffekseerGem
{
    class EffekseerModule
        : public EffekseerModuleInterface
    {
    public:
        AZ_RTTI(EffekseerModule, EffekseerModuleTypeId, EffekseerModuleInterface);
        AZ_CLASS_ALLOCATOR(EffekseerModule, AZ::SystemAllocator);
    };
}

#if defined(O3DE_GEM_NAME)
AZ_DECLARE_MODULE_CLASS(AZ_JOIN(Gem_, O3DE_GEM_NAME), EffekseerGem::EffekseerModule)
#else
AZ_DECLARE_MODULE_CLASS(Gem_Effekseer, EffekseerGem::EffekseerModule)
#endif
