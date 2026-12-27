#pragma once

#include <VegetationPlugin/VegetationDeclarations.h>
#include <Shaders/Common/ObjectConstants.h>

/// Rigid vegetation has no skinning matrices. Preserve seed, LOD fade, color and part bone weights.
/// Older SDKs have no tagged rigid options or per-palette controls. Keep their old payload and behavior.
struct plVegetationInteraction
{
  static bool Wind(plBitflags<plVegetationInstanceFlags> flags)
  {
#if defined(PL_INSTANCE_RIGID_FLAGS)
    return !flags.IsSet(plVegetationInstanceFlags::NoWind);
#else
    PL_IGNORE_UNUSED(flags);
    return true;
#endif
  }

  static bool Touch(plBitflags<plVegetationInstanceFlags> flags)
  {
#if defined(PL_INSTANCE_RIGID_FLAGS)
    return !flags.IsSet(plVegetationInstanceFlags::NoTouch);
#else
    PL_IGNORE_UNUSED(flags);
    return true;
#endif
  }

  static plUInt32 RigidOptions(plBitflags<plVegetationInstanceFlags> flags)
  {
#if defined(PL_INSTANCE_RIGID_FLAGS)
    const plUInt32 options = (Wind(flags) ? 0u : PL_INSTANCE_NO_WIND) | (Touch(flags) ? 0u : PL_INSTANCE_NO_TOUCH);
    return options == 0 ? 0u : (PL_INSTANCE_RIGID_FLAGS | options);
#else
    PL_IGNORE_UNUSED(flags);
    return 0;
#endif
  }
};
