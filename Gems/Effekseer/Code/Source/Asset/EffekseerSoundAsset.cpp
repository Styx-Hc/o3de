/*
 * Copyright (c) Contributors to the Open 3D Engine Project.
 * For complete copyright and license terms please see the LICENSE at the root of this distribution.
 *
 * SPDX-License-Identifier: Apache-2.0 OR MIT
 *
 */

#include <Effekseer/EffekseerSoundAsset.h>

#include <AzCore/Serialization/SerializeContext.h>

namespace EffekseerGem
{
    void EffekseerSoundAsset::Reflect(AZ::ReflectContext* context)
    {
        if (AZ::SerializeContext* serializeContext = azrtti_cast<AZ::SerializeContext*>(context))
        {
            if (serializeContext->FindClassData(azrtti_typeid<EffekseerSoundAsset>()) != nullptr)
            {
                return;
            }

            serializeContext->Class<EffekseerSoundAsset, AZ::Data::AssetData>()
                ->Version(1)
                ->Field("waveData", &EffekseerSoundAsset::m_waveData)
                ->Field("sourcePath", &EffekseerSoundAsset::m_sourcePath)
                ->Field("channelCount", &EffekseerSoundAsset::m_channelCount)
                ->Field("sampleRate", &EffekseerSoundAsset::m_sampleRate)
                ->Field("frameCount", &EffekseerSoundAsset::m_frameCount);
        }
    }
}
