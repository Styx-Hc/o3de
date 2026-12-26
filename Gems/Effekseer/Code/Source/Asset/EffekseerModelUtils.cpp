/*
 * Copyright (c) Contributors to the Open 3D Engine Project.
 * For complete copyright and license terms please see the LICENSE at the root of this distribution.
 *
 * SPDX-License-Identifier: Apache-2.0 OR MIT
 *
 */

#include <Asset/EffekseerModelUtils.h>

#include <Effekseer.h>

#include <limits>
#include <cstring>

namespace EffekseerGem
{
    bool ParseEfkModel(const void* data, size_t size, EfkModelSummary& outSummary, AZStd::string& outError)
    {
        outSummary = {};
        outError.clear();

        if (data == nullptr || size < sizeof(AZ::s32))
        {
            outError = "the model data is empty or too short to hold a format version";
            return false;
        }

        if (size > static_cast<size_t>(std::numeric_limits<int32_t>::max()))
        {
            outError = "the model file is larger than Effekseer can address in one buffer";
            return false;
        }

        AZ::s32 version = -1;
        memcpy(&version, data, sizeof(version));

        Effekseer::ModelRef model = Effekseer::MakeRefPtr<Effekseer::Model>(data, static_cast<int32_t>(size));
        if (model == nullptr || !model->GetIsValid())
        {
            outError = AZStd::string::format(
                "Effekseer rejected the model buffer (version field %d). Supported versions are 0 to 6; "
                "re-export the model from the Effekseer designer if it was written by a newer release",
                version);
            return false;
        }

        outSummary.m_formatVersion = version;
        outSummary.m_frameCount = model->GetFrameCount();
        outSummary.m_vertexCount = model->GetVertexCount(0);
        outSummary.m_faceCount = model->GetFaceCount(0);

        if (outSummary.m_frameCount <= 0 || outSummary.m_vertexCount <= 0)
        {
            outError = "the model has no vertices";
            return false;
        }

        return true;
    }
}
