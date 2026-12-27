#pragma once

#include <Core/Curves/ColorGradientResource.h>
#include <Core/ResourceManager/Resource.h>
#include <Foundation/Containers/HybridArray.h>
#include <Foundation/Math/Angle.h>
#include <Foundation/Strings/String.h>
#include <Foundation/Threading/AtomicInteger.h>
#include <Foundation/Threading/Mutex.h>
#include <Foundation/Types/SharedPtr.h>
#include <Foundation/Types/UniquePtr.h>
#include <RendererCore/Material/MaterialResource.h>
#include <RendererCore/Meshes/MeshResource.h>
#include <VegetationPlugin/Impostors/VegetationImpostor.h>
#include <VegetationPlugin/VegetationDeclarations.h>

using plTexture2DResourceHandle = plTypedResourceHandle<class plTexture2DResource>;

/// \brief Exported wind metadata. Stock foliage materials use their own profile, with per-instance vetoes.
struct PL_VEGETATIONPLUGIN_DLL plVegetationWindSettings
{
  float m_fBendStiffness = 0.35f;
  float m_fBendHeight = 2.0f;
  float m_fBranchAmplitude = 0.5f;
  float m_fBranchFrequency = 1.2f;
  float m_fEdgeAmplitude = 0.5f;
  float m_fEdgeFrequency = 6.0f;
  float m_fPhaseScale = 0.8f;
  float m_fTouchStrength = 0.8f;

  void Save(plStreamWriter& inout_stream) const;
  void Load(plStreamReader& inout_stream);
};

/// \brief Exported metadata for custom consumers. The stock plugin uses one touch map per world.
struct PL_VEGETATIONPLUGIN_DLL plVegetationTouchSettings
{
  float m_fRecovery = 1.5f;        ///< Suggested recovery rate per second.
  float m_fCrush = 0.3f;           ///< 0..1, how far touched vertices are pressed down.
  plString m_sCollisionPrefab;     ///< Optional prefab reference. The plugin does not spawn it.
  float m_fCollisionRadius = 15.0f;
  plString m_sTouchTag;            ///< Optional game tag. No touch message is emitted here.

  void Save(plStreamWriter& inout_stream) const;
  void Load(plStreamReader& inout_stream);
};

/// \brief Placement rules of a type. The paint tool's Paint and Fill use them unless the brush overrides them.
struct PL_VEGETATIONPLUGIN_DLL plVegetationPlacementSettings
{
  float m_fMinScale = 0.8f;
  float m_fMaxScale = 1.25f;
  float m_fAlignToNormal = 0.6f;
  plAngle m_MaxSlope = plAngle::MakeFromDegree(45.0f);
  float m_fSink = 0.05f;
  float m_fMinSpacing = 0.4f; ///< Distance between two instances of this type; between types the mean of both.
  plString m_sColorGradient;  ///< Optional plColorGradientResource sampled by the instance colour seed.
  float m_fHueVariation = 0.05f;

  // Version 3 of the type file; part of the extra block Save/LoadExtra write after the ray tracing settings.
  float m_fDensityWeight = 1.0f;     ///< Relative share of this type when several types are scattered together.
  float m_fClearingAvoidance = 0.0f; ///< Distance in metres instances keep from a clearing painted on the layer.

  void Save(plStreamWriter& inout_stream) const;
  void Load(plStreamReader& inout_stream);

  /// \brief The settings added with version 3, stored at the end of the type file.
  void SaveExtra(plStreamWriter& inout_stream) const;
  void LoadExtra(plStreamReader& inout_stream);
};

/// \brief Distances and flags for the renderer.
struct PL_VEGETATIONPLUGIN_DLL plVegetationRenderSettings
{
  float m_fCullDistance = 120.0f;
  float m_fShadowCullDistance = 40.0f;
  float m_fThinningStart = 0.6f;  ///< Fraction of the cull distance where stochastic thinning begins.
  float m_fLodCrossfade = 0.1f;   ///< Fraction of an LOD's screen-size range used for the dithered crossfade.
  bool m_bCastShadows = true;
  bool m_bAffectsGI = false; ///< Part of the file layout only; plVegetationRayTracingSettings decides.
  bool m_bUseImpostor = false;

  void Save(plStreamWriter& inout_stream) const;
  void Load(plStreamReader& inout_stream);
};

/// \brief Whether a type is part of the ray tracing scene (GI, reflections, ray traced shadows).
struct PL_VEGETATIONPLUGIN_DLL plVegetationRayTracingMode
{
  using StorageType = plUInt8;

  enum Enum
  {
    Automatic, ///< Types that stand at least 1.2 m tall are included.
    Included,
    Excluded,

    Default = Automatic
  };
};

PL_DECLARE_REFLECTABLE_TYPE(PL_VEGETATIONPLUGIN_DLL, plVegetationRayTracingMode);

/// \brief How the ray tracing scene sees a type. It holds one fixed mesh per instance, independent of the camera,
/// at rest pose.
struct PL_VEGETATIONPLUGIN_DLL plVegetationRayTracingSettings
{
  plEnum<plVegetationRayTracingMode> m_Mode;
  plInt8 m_iLod = 0;     ///< LOD whose mesh is traced, clamped to the type's LODs.
  float m_fRange = 0.0f; ///< Distance up to which instances are in the scene; 0 uses the cull distance.

  void Save(plStreamWriter& inout_stream) const;
  void Load(plStreamReader& inout_stream);
};

/// \brief Everything the editor writes for one vegetation type; the runtime resource holds it verbatim.
struct PL_VEGETATIONPLUGIN_DLL plVegetationTypeResourceDescriptor
{
  struct Lod
  {
    plString m_sMesh;           ///< Mesh resource id (asset guid).
    float m_fScreenSize = 1.0f; ///< Screen-height fraction at which this level turns on; descending per LOD.
  };

  plHybridArray<Lod, plVegetationMaxLods> m_Lods;
  plHybridArray<plString, 4> m_Materials; ///< Per material slot override; empty string keeps the mesh material.
  plVegetationWindSettings m_Wind;
  plVegetationTouchSettings m_Touch;
  plVegetationPlacementSettings m_Placement;
  plVegetationRenderSettings m_Render;
  plVegetationRayTracingSettings m_RayTracing;

  // Version 4: the far representations of a foliage composite type and, when the transform baked them, its impostor and
  // voxel proxy.
  plVegetationImpostorSettings m_Impostor;
  plSharedPtr<plVegetationImpostorData> m_pImpostorData;
  plSharedPtr<plVegetationVoxelProxy> m_pVoxelProxy;

  void Save(plStreamWriter& inout_stream) const;
  plResult Load(plStreamReader& inout_stream);
};

/// \brief What the cells draw a type's impostor with, made from its baked data on first use.
struct PL_VEGETATIONPLUGIN_DLL plVegetationImpostorGpu
{
  plMeshResourceHandle m_hMesh;         ///< One quad whose bounds hold the bounding sphere; the shader turns it to the view.
  plMaterialResourceHandle m_hMaterial; ///< Shaded with the material of the baked slot.
  plMaterialResourceHandle m_hCellMaterial; ///< The merged voxel shell of a cell whose trees are mostly of this type.
  plTexture2DResourceHandle m_hAlbedo;
  plTexture2DResourceHandle m_hNormalDepth;
  float m_fRadius = 0.0f; ///< Bounding sphere radius at scale 1.
  plVec3 m_vCenter = plVec3::MakeZero();
};

/// \brief What the cells need of a type whose first LOD mesh is a foliage composite (plFoliageComposite), copied from the
/// mesh once it has loaded.
///
/// Cells draw such a type natively: per tree either the composite's parts (one instanced draw per part mesh for the whole
/// cell) or its merged mesh, switched at the distance where the merged mesh's error reaches
/// Vegetation.Composite.SwitchErrorPixels. LOD 1-3, the crossfade and the per-vertex wind are not used.
struct PL_VEGETATIONPLUGIN_DLL plVegetationCompositeInfo
{
  plHybridArray<plMeshResourceHandle, 8> m_PartMeshes;    ///< By composite part index.
  plDynamicArray<plFoliageCompositeInstance> m_Instances; ///< Part placements in the composite's object space.

  /// Per placement: how far its origin can move with its bones (the path bound of plFoliageSkeleton), and how
  /// much more per metre of distance from the origin. A point of the part at distance r moves at most
  /// m_InstanceSway + r * m_InstanceSwayPerMetre. Zero without a skeleton.
  plDynamicArray<float> m_InstanceSway;
  plDynamicArray<float> m_InstanceSwayPerMetre;

  float m_fSwitchError = 0.0f; ///< Object-space error of the merged mesh's finest level.
  bool m_bHasSkeleton = false; ///< The merged mesh carries a foliage skeleton: trees register with plFoliageBonePool.

  /// The camera distance below which a tree of the given scale shows its parts; 0 when the error or projection is unknown.
  static float ComputeSwitchDistance(float fSwitchError, float fScale, float fViewportHeight, float fTanHalfFovY, float fErrorPixels);

  /// Fills the sway arrays from the merged mesh's skeleton.
  void ComputeSway(const plFoliageSkeleton* pSkeleton);
};

/// \brief One plant type: LOD meshes, material overrides, wind, touch, placement and render settings.
class PL_VEGETATIONPLUGIN_DLL plVegetationTypeResource : public plResource
{
  PL_ADD_DYNAMIC_REFLECTION(plVegetationTypeResource, plResource);
  PL_RESOURCE_DECLARE_COMMON_CODE(plVegetationTypeResource);
  PL_RESOURCE_DECLARE_CREATEABLE(plVegetationTypeResource, plVegetationTypeResourceDescriptor);

public:
  plVegetationTypeResource();

  const plVegetationTypeResourceDescriptor& GetDescriptor() const { return m_Descriptor; }

  plUInt32 GetLodCount() const { return m_LodMeshes.GetCount(); }
  const plMeshResourceHandle& GetLodMesh(plUInt32 uiLod) const { return m_LodMeshes[uiLod]; }
  float GetLodScreenSize(plUInt32 uiLod) const { return m_Descriptor.m_Lods[uiLod].m_fScreenSize; }

  /// \brief Material override for a slot, or an invalid handle to use the mesh material.
  plMaterialResourceHandle GetMaterialOverride(plUInt32 uiSlot) const;

  const plColorGradientResourceHandle& GetColorGradient() const { return m_hColorGradient; }

  /// \brief Radius of LOD0's bounding sphere at scale 1; 1 until the mesh has loaded. A composite's merged mesh has its
  /// bounds grown by the furthest its bones can sway (plFoliageSkeleton::InflateBounds), so this includes the sway.
  float GetBoundingRadius() const;

  /// \brief How far LOD0's bounding box reaches above the pivot at scale 1; 1 until the mesh has loaded.
  float GetBoundingHeight() const;

  /// \brief Picks the LOD for a projected screen-height fraction, highest detail first.
  plUInt32 SelectLod(float fScreenSize) const;

  /// \brief Whether the type's instances are part of the ray tracing scene.
  ///
  /// out_bKnown is false while an automatic type's size is not known yet (its first LOD mesh is still loading); the
  /// result is false then.
  bool IsInRayTracingScene(bool& out_bKnown) const;

  /// \brief The composite data when LOD 0 is a foliage composite, else nullptr.
  ///
  /// out_bKnown is false while LOD 0 is still loading; the result is nullptr then. Thread-safe.
  const plVegetationCompositeInfo* GetCompositeInfo(bool& out_bKnown) const;

  /// \brief Whether LOD 0 is a foliage composite; false while it is loading.
  bool IsFoliageComposite() const
  {
    bool bKnown = false;
    return GetCompositeInfo(bKnown) != nullptr;
  }

  /// \brief The LOD whose mesh the ray tracing scene traces. Always 0, the merged mesh, for a composite.
  plUInt32 GetRayTracingLod() const;

  /// \brief Distance up to which instances are part of the ray tracing scene, before any quality cap.
  float GetRayTracingRange() const;

  /// \brief The type's placement rules (scale, slope, spacing, sink, alignment, density weight, clearing avoidance).
  const plVegetationPlacementSettings& GetPlacement() const { return m_Descriptor.m_Placement; }

  /// \brief The impostor the cells draw far trees with; nullptr when the type has none baked or its material cannot be
  /// resolved yet (out_bKnown false: try again later). Created on first request. Thread-safe.
  const plVegetationImpostorGpu* GetImpostor(bool& out_bKnown) const;

  /// \brief Where trees switch to the impostor at scale 1 (the type's setting), 0 without an impostor.
  float GetImpostorDistance() const { return m_Descriptor.m_pImpostorData != nullptr ? m_Descriptor.m_Impostor.m_fDistance : 0.0f; }

  /// \brief The voxel proxy cells build their merged voxel shells from; nullptr when none was baked. Shared, immutable.
  plSharedPtr<plVegetationVoxelProxy> GetVoxelProxy() const { return m_Descriptor.m_pVoxelProxy; }

  /// \brief Object-space error of the merged mesh's first voxel level, 0 when unknown. The bake measures it.
  float GetVoxelError() const { return m_Descriptor.m_pImpostorData != nullptr ? m_Descriptor.m_pImpostorData->m_fVoxelError : 0.0f; }


private:
  virtual plResourceLoadDesc UnloadData(Unload WhatToUnload) override;
  virtual plResourceLoadDesc UpdateContent(plStreamReader* Stream) override;
  virtual void UpdateMemoryUsage(MemoryUsage& out_NewMemoryUsage) override;

  void ResolveHandles();
  void ResetCompositeInfo();
  friend class plVegetationWorldModule;
  void InvalidateMeshBounds() const;
  plVec2 GetMeshDimensions() const;

  plVegetationTypeResourceDescriptor m_Descriptor;
  plHybridArray<plMeshResourceHandle, plVegetationMaxLods> m_LodMeshes;
  plHybridArray<plMaterialResourceHandle, 4> m_MaterialOverrides;
  plColorGradientResourceHandle m_hColorGradient;
  mutable plMutex m_BoundsMutex;
  mutable plUInt32 m_uiBoundsRevision = 0;
  mutable float m_fBoundingRadius = 0.0f;
  mutable float m_fBoundingHeight = 1.0f;

  /// Resolved once from LOD 0 on first request: -1 not yet, 0 not a composite, 1 m_pComposite holds it.
  mutable plAtomicInteger32 m_iCompositeState = -1;
  mutable plMutex m_CompositeMutex;
  mutable plUniquePtr<plVegetationCompositeInfo> m_pComposite;

  /// Same pattern for the impostor: -1 not yet, 0 none, 1 m_pImpostor holds it.
  mutable plAtomicInteger32 m_iImpostorState = -1;
  mutable plMutex m_ImpostorMutex;
  mutable plUniquePtr<plVegetationImpostorGpu> m_pImpostor;
};
