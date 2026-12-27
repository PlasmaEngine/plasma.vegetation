#include <VegetationPlugin/VegetationPluginPCH.h>

#include <Foundation/IO/MemoryStream.h>
#include <Foundation/IO/StringDeduplicationContext.h>
#include <Foundation/Math/Random.h>
#include <Foundation/Types/ScopeExit.h>
#include <VegetationPlugin/Components/VegetationLayerData.h>

void plVegetationLayerData::Serialize(plStreamWriter& inout_stream) const
{
  // Version 2 only adds the clearings; a layer without any stays version 1, readable by older versions of the plugin.
  const plUInt8 uiVersion = m_Clearings.IsEmpty() ? 1 : 2;
  inout_stream << uiVersion;

  inout_stream << m_Entries.GetCount();
  for (const auto& entry : m_Entries)
  {
    inout_stream << entry.m_sType;
    inout_stream << entry.m_Instances.GetCount();

    for (const auto& inst : entry.m_Instances)
    {
      inout_stream << inst.m_vPosition;
      inout_stream << inst.m_qRotation;
      inout_stream << inst.m_fScale;
      inout_stream << inst.m_uiColorSeed;
    }
  }

  if (uiVersion >= 2)
  {
    inout_stream << m_Clearings.GetCount();
    for (const auto& clearing : m_Clearings)
    {
      inout_stream << clearing.m_vCenter;
      inout_stream << clearing.m_fRadius;
    }
  }
}

plResult plVegetationLayerData::Deserialize(plStreamReader& inout_stream)
{
  // Read a complete replacement before changing the layer backing a live brush preview.
  plVegetationLayerData parsed;
  plUInt8 uiVersion = 0;
  if (inout_stream.ReadBytes(&uiVersion, sizeof(uiVersion)) != sizeof(uiVersion) || uiVersion < 1 || uiVersion > 2)
    return PL_FAILURE;

  plUInt32 uiEntries = 0;
  PL_SUCCEED_OR_RETURN(inout_stream.ReadDWordValue(&uiEntries));
  for (plUInt32 e = 0; e < uiEntries; ++e)
  {
    auto& entry = parsed.m_Entries.ExpandAndGetRef();
    PL_SUCCEED_OR_RETURN(inout_stream.ReadString(entry.m_sType));

    plUInt32 uiCount = 0;
    PL_SUCCEED_OR_RETURN(inout_stream.ReadDWordValue(&uiCount));
    for (plUInt32 i = 0; i < uiCount; ++i)
    {
      // Match the vector and quaternion stream operators' packed byte representation.
      auto& inst = entry.m_Instances.ExpandAndGetRef();
      if (inout_stream.ReadBytes(&inst.m_vPosition, sizeof(plVec3)) != sizeof(plVec3) ||
          inout_stream.ReadBytes(&inst.m_qRotation, sizeof(plQuat)) != sizeof(plQuat) ||
          inout_stream.ReadDWordValue(&inst.m_fScale).Failed() ||
          inout_stream.ReadBytes(&inst.m_uiColorSeed, sizeof(plUInt8)) != sizeof(plUInt8))
        return PL_FAILURE;
    }
  }

  if (uiVersion >= 2)
  {
    plUInt32 uiCount = 0;
    PL_SUCCEED_OR_RETURN(inout_stream.ReadDWordValue(&uiCount));
    for (plUInt32 i = 0; i < uiCount; ++i)
    {
      auto& clearing = parsed.m_Clearings.ExpandAndGetRef();
      if (inout_stream.ReadBytes(&clearing.m_vCenter, sizeof(plVec2)) != sizeof(plVec2) ||
          inout_stream.ReadDWordValue(&clearing.m_fRadius).Failed())
        return PL_FAILURE;
    }
  }

  *this = std::move(parsed);
  return PL_SUCCESS;
}

void plVegetationLayerData::ToBuffer(plDataBuffer& out_buffer) const
{
  // This blob owns its strings, independently of a surrounding scene/prefab serialization context.
  auto* pContext = plStringDeduplicationWriteContext::GetContext();
  if (pContext != nullptr)
    pContext->SetActive(false);
  PL_SCOPE_EXIT(if (pContext != nullptr) pContext->SetActive(true));

  plContiguousMemoryStreamStorage storage;
  plMemoryStreamWriter writer(&storage);
  Serialize(writer);

  out_buffer.SetCountUninitialized(storage.GetStorageSize32());
  if (storage.GetStorageSize32() > 0)
  {
    plMemoryUtils::Copy(out_buffer.GetData(), storage.GetData(), storage.GetStorageSize32());
  }
}

plResult plVegetationLayerData::FromBuffer(const plDataBuffer& buffer)
{
  if (buffer.IsEmpty())
  {
    m_Entries.Clear();
    m_Clearings.Clear();
    return PL_SUCCESS;
  }

  auto* pContext = plStringDeduplicationReadContext::GetContext();
  if (pContext != nullptr)
    pContext->SetActive(false);
  PL_SCOPE_EXIT(if (pContext != nullptr) pContext->SetActive(true));

  plRawMemoryStreamReader reader(buffer.GetData(), buffer.GetCount());
  return Deserialize(reader);
}

plVegetationLayerEntry& plVegetationLayerData::GetOrAddEntry(plStringView sType)
{
  for (auto& entry : m_Entries)
  {
    if (entry.m_sType == sType)
      return entry;
  }

  auto& entry = m_Entries.ExpandAndGetRef();
  entry.m_sType = sType;
  return entry;
}

const plVegetationLayerEntry* plVegetationLayerData::FindEntry(plStringView sType) const
{
  for (const auto& entry : m_Entries)
  {
    if (entry.m_sType == sType)
      return &entry;
  }

  return nullptr;
}

plUInt32 plVegetationLayerData::GetInstanceCount() const
{
  plUInt32 uiCount = 0;
  for (const auto& entry : m_Entries)
  {
    uiCount += entry.m_Instances.GetCount();
  }
  return uiCount;
}

void plVegetationLayerData::Append(const plVegetationLayerData& other)
{
  for (const auto& otherEntry : other.m_Entries)
  {
    auto& entry = GetOrAddEntry(otherEntry.m_sType);
    entry.m_Instances.PushBackRange(otherEntry.m_Instances);
  }

  for (const auto& clearing : other.m_Clearings)
  {
    AddClearing(clearing.m_vCenter, clearing.m_fRadius);
  }
}

bool plVegetationLayerData::AddClearing(const plVec2& vCenter, float fRadius)
{
  if (fRadius <= 0.0f)
    return false;

  // A drag stamps every half radius; a stamp that lies inside an earlier disc adds nothing.
  for (const auto& clearing : m_Clearings)
  {
    if ((clearing.m_vCenter - vCenter).GetLength() + fRadius <= clearing.m_fRadius + 0.001f)
      return false;
  }

  auto& clearing = m_Clearings.ExpandAndGetRef();
  clearing.m_vCenter = vCenter;
  clearing.m_fRadius = fRadius;
  return true;
}

plUInt32 plVegetationLayerData::RemoveClearings(const plVec2& vCenter, float fRadius, const plVec2& vAxisScale)
{
  plUInt32 uiRemoved = 0;
  for (plUInt32 i = m_Clearings.GetCount(); i > 0; --i)
  {
    if ((m_Clearings[i - 1].m_vCenter - vCenter).CompMul(vAxisScale).GetLength() <= fRadius)
    {
      m_Clearings.RemoveAtAndCopy(i - 1);
      ++uiRemoved;
    }
  }
  return uiRemoved;
}

plUInt32 plVegetationLayerData::RemoveInSphere(const plVec3& vCenter, float fRadius, float fFalloff, float fStrength, plArrayPtr<const plString> types, plUInt32 uiSeed, const plVec3& vAxisScale)
{
  plRandom rng;
  rng.Initialize(uiSeed);

  const float fInner = fRadius * (1.0f - plMath::Clamp(fFalloff, 0.0f, 1.0f));
  plUInt32 uiRemoved = 0;

  for (auto& entry : m_Entries)
  {
    if (!types.IsEmpty())
    {
      bool bMatch = false;
      for (const plString& sType : types)
      {
        if (sType == entry.m_sType)
        {
          bMatch = true;
          break;
        }
      }

      if (!bMatch)
        continue;
    }

    for (plUInt32 i = entry.m_Instances.GetCount(); i > 0; --i)
    {
      const float fDistance = (entry.m_Instances[i - 1].m_vPosition - vCenter).CompMul(vAxisScale).GetLength();
      if (fDistance > fRadius)
        continue;

      float fChance = fStrength;
      if (fDistance > fInner && fRadius > fInner)
      {
        fChance *= 1.0f - (fDistance - fInner) / (fRadius - fInner);
      }

      if (rng.FloatZeroToOneExclusive() < fChance)
      {
        entry.m_Instances.RemoveAtAndSwap(i - 1);
        ++uiRemoved;
      }
    }
  }

  Compact();
  return uiRemoved;
}

void plVegetationLayerData::Compact()
{
  for (plUInt32 e = m_Entries.GetCount(); e > 0; --e)
  {
    if (m_Entries[e - 1].m_Instances.IsEmpty())
    {
      m_Entries.RemoveAtAndCopy(e - 1);
    }
  }
}
