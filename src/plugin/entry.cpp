/* SPDX-License-Identifier: AGPL-3.0-only */
#include "plugin.h"
#include "cids.h"
#include "version.h"

#include "public.sdk/source/main/pluginfactory.h"

using namespace Steinberg;
using namespace Steinberg::Vst;

BEGIN_FACTORY_DEF(stringCompanyName, stringCompanyWeb, stringCompanyEmail)

    DEF_CLASS2(INLINE_UID_FROM_FUID(InfektProcessorUID),
               PClassInfo::kManyInstances,
               kVstAudioEffectClass,
               INFEKT_PLUGIN_NAME,
               0,
               INFEKT_VST3_CATEGORY,
               stringVersion,
               kVstVersionString,
               InfektProcessor::createInstance)

END_FACTORY
