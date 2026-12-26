#
# Copyright (c) Contributors to the Open 3D Engine Project.
# For complete copyright and license terms please see the LICENSE at the root of this distribution.
#
# SPDX-License-Identifier: Apache-2.0 OR MIT
#
#
# Order matters: unity builds compile these files in list order and gtest registers suites in that
# order. EffekseerFeatureProcessorTests reflects a class into a private SerializeContext, which leaves
# some AzCore allocator state behind; the leak-checking fixtures (EffekseerRuntimeTests) must run before
# it, so that suite is deliberately last. It is excluded from the unity blob as well, because inserting
# another test file otherwise reshuffles the unity chunks and silently changes the registration order.
# EffekseerPhysicsCollisionTests is listed here for the same reshuffling reason: adding a file to the blob
# changes which tests land in which chunk, and this list is tuned around that.
set(SKIP_UNITY_BUILD_INCLUSION_FILES
    Tests/EffekseerFeatureProcessorTests.cpp
    Tests/EffekseerPhysicsCollisionTests.cpp
    Tests/EffekseerCollisionSampleTests.cpp
    Tests/EffekseerSettingsValueTests.cpp
)
set(FILES
    Tests/EffekseerAssetTests.cpp
    Tests/EffekseerCollisionSampleTests.cpp
    Tests/EffekseerCollisionTests.cpp
    Tests/EffekseerControlTests.cpp
    Tests/EffekseerCurveTests.cpp
    Tests/EffekseerDependencyScannerTests.cpp
    Tests/EffekseerDepthReconstructionTests.cpp
    Tests/EffekseerEffectReportTests.cpp
    Tests/EffekseerSampleSweepTests.cpp
    Tests/EffekseerLiveLinkTests.cpp
    Tests/EffekseerMaterialTests.cpp
    Tests/EffekseerModelTests.cpp
    Tests/EffekseerPackageTests.cpp
    Tests/EffekseerPhysicsCollisionTests.cpp
    Tests/EffekseerPlaybackTimeTests.cpp
    Tests/EffekseerRuntimeTests.cpp
    Tests/EffekseerSceneLightingTests.cpp
    Tests/EffekseerSettingsValueTests.cpp
    Tests/EffekseerSoundTests.cpp
    Tests/EffekseerTestMain.cpp
    Tests/EffekseerTestUtils.h
    Tests/EffekseerTransformTests.cpp
    Tests/EffekseerFeatureProcessorTests.cpp
)
unset(SKIP_UNITY_BUILD_INCLUSION_FILES)
