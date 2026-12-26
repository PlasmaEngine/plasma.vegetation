#pragma once

#include <cmath>

/// Inputs that change membership or the per-instance payload of an ordinary vegetation batch.
/// A gradient reload invalidates the owning cell through the world module's resource-change queue.
struct plVegetationViewBatchKey
{
  float m_fX, m_fY, m_fZ;
  float m_fTanHalfFov;
  float m_fDistanceScale;
  float m_fDensity;
  unsigned m_uiTypeRevision;
  bool m_bShadow;

  bool Matches(const plVegetationViewBatchKey& other) const
  {
    return m_bShadow == other.m_bShadow && m_uiTypeRevision == other.m_uiTypeRevision &&
           m_fTanHalfFov == other.m_fTanHalfFov && m_fDistanceScale == other.m_fDistanceScale && m_fDensity == other.m_fDensity &&
           std::abs(m_fX - other.m_fX) <= 0.0001f && std::abs(m_fY - other.m_fY) <= 0.0001f && std::abs(m_fZ - other.m_fZ) <= 0.0001f;
  }

  /// Return an exact match first. Refill an unused set only if no view of this frame references it.
  /// A return value equal to the count requests another allocation for a distinct input.
  template <class Sets>
  unsigned Select(const Sets& sets, unsigned long long frame) const
  {
    unsigned oldest = sets.GetCount();
    for (unsigned i = 0; i < sets.GetCount(); ++i)
    {
      const auto& set = sets[i];
      if (set.m_bReady && Matches(set.m_Key))
        return i;

      if (set.m_uiFrame != frame && (oldest == sets.GetCount() || set.m_uiFrame < sets[oldest].m_uiFrame))
        oldest = i;
    }
    return oldest;
  }

  static bool Retired(unsigned long long frame, unsigned long long used)
  {
    return frame > used && frame - used > 4;
  }
};
