#pragma once

#include <Core/World/World.h>
#include <Foundation/Containers/HashSet.h>
#include <Foundation/Containers/HashTable.h>
#include <Foundation/Containers/IdTable.h>
#include <Foundation/Containers/Map.h>
#include <Foundation/Threading/AtomicInteger.h>
#include <Foundation/Threading/Mutex.h>
#include <Foundation/Types/UniquePtr.h>
#include <RendererCore/Pipeline/Declarations.h>
#include <RendererCore/Scene/SceneRegistry.h>
#include <VegetationPlugin/Grass/GrassGpuManager.h>
#include <VegetationPlugin/Resources/VegetationTypeResource.h>
#include <VegetationPlugin/VegetationDeclarations.h>
#include <VegetationPlugin/World/VegetationCompositeWind.h>

class plVegetationCellComponent;
struct plFoliageInstanceBones;
class plVegetationLayerComponent;
class plGrassCoverageData;
struct plGrassCoverageEntry;
struct plGrassCoverageTileId;

/// \brief One instance as stored inside a cell: world placement plus the tile it came from.
struct plVegetationCellInstance
{
  PL_DECLARE_POD_TYPE();

  plVec3 m_vPosition;
  plQuat m_qRotation;
  float m_fScale;
  plUInt8 m_uiColorSeed;
  plBitflags<plVegetationInstanceFlags> m_Flags;
  plVegetationTileId m_TileId;
  plUInt32 m_uiIndexInTile;
  /// Standalone plFoliageBonePool instance of a promoted foliage composite tree, 0xFFFFFFFF while it borrows a shared
  /// variant's pose only (plVegetationCompositeWindTiles).
  plUInt32 m_uiBoneInstance;
  float m_fStandalone; ///< 0 = shared pose only, 1 = own pose only; blends while promoted (plVegetationCompositeTreeWind).
  float m_fWindIdle;   ///< Seconds the promoted tree has not been needed standalone.
  plUInt16 m_uiWindPins; ///< plVegetationWorldModule::PinTree calls without a matching UnpinTree.
};

/// \brief All instances of one type inside one cell.
struct plVegetationCellGroup
{
  plVegetationTypeResourceHandle m_hType;
  plDynamicArray<plVegetationCellInstance> m_Instances;

  /// Bumped whenever a tree of the group is promoted or demoted, or a wind tile its trees borrow from becomes ready or is
  /// released: the cell rewrites the bone data of its batches.
  plUInt32 m_uiBonesGeneration = 0;
  plUInt32 m_uiBoneInstances = 0; ///< promoted instances with a standalone plFoliageBonePool registration
  plUInt32 m_uiPinnedTrees = 0;   ///< instances with m_uiWindPins > 0
  plUInt32 m_uiBonesTypeChangeCounter = 0xFFFFFFFF; ///< type change counter the registrations were made for
  bool m_bBonesBlending = false; ///< This frame a promoted tree blends or waits for its pose: the cell rewrites those trees.
};

/// \brief A 32 m square column of the world holding every vegetation instance inside it, rendered by one
/// plVegetationCellComponent on an internal game object.
struct plVegetationCell
{
  plInt32 m_iX = 0;
  plInt32 m_iY = 0;
  plVec3 m_vOrigin = plVec3::MakeZero();
  plGameObjectHandle m_hObject;
  plComponentHandle m_hComponent;
  plHybridArray<plVegetationCellGroup, 4> m_Groups;
  plUInt32 m_uiVersion = 0; ///< Bumped whenever groups or instances change; the renderer rebuilds its state on mismatch.
  bool m_bContinuousShadow = true; ///< The cell object carries VSMContinuousShadow (any non-composite type in it).

  plUInt32 GetInstanceCount() const;
};

/// \brief Owner of every vegetation instance in a world. See plVegetationWorldModuleInterface.
///
/// For the ray tracing scene it is a chunk source: the cells in range hand out one frozen snapshot per type.
class PL_VEGETATIONPLUGIN_DLL plVegetationWorldModule : public plVegetationWorldModuleInterface, public plRTSceneChunkSource
{
  PL_DECLARE_WORLD_MODULE();
  PL_ADD_DYNAMIC_REFLECTION(plVegetationWorldModule, plVegetationWorldModuleInterface);

public:
  plVegetationWorldModule(plWorld* pWorld);
  ~plVegetationWorldModule();

  virtual void Initialize() override;
  virtual void Deinitialize() override;
  virtual void WorldClear() override;

  // plVegetationWorldModuleInterface
  virtual plVegetationTileHandle AddInstances(plStringView sTypeResource, plArrayPtr<const plVegetationInstanceDesc> instances, plVegetationSource::Enum source) override;
  virtual void RemoveTile(plVegetationTileHandle hTile) override;
  virtual void QueryInstances(const plBoundingSphere& sphere, plDynamicArray<plVegetationInstanceRef>& out_instances) const override;
  virtual void RemoveInstances(plArrayPtr<const plVegetationInstanceRef> instances) override;
  virtual void RegisterTouchSource(const plVec3& vPosition, float fRadius, float fStrength, const plVec3& vVelocity) override;

  // plRTSceneChunkSource
  virtual void GetRTChunks(const plView& view, const plBoundingBox& box, plDynamicArray<plSharedPtr<plRefCounted>>& out_chunks) const override;

  /// \brief Same as the string overload with an already resolved type.
  plVegetationTileHandle AddInstances(const plVegetationTypeResourceHandle& hType, plArrayPtr<const plVegetationInstanceDesc> instances, plVegetationSource::Enum source);

  plUInt32 GetTotalInstanceCount() const { return m_uiTotalInstances; }
  plUInt32 GetCellCount() const { return m_Cells.GetCount(); }

  /// Queue an explicit primary camera for the next world update. Otherwise it samples the main or editor camera.
  /// Shadows and composite groups share that snapshot throughout extraction.
  void ReportMainCamera(const plVec3& vPosition, float fTanHalfFovY, float fViewportHeight) const;
  plVec3 GetMainCameraPosition() const { return m_vMainCameraPosition; }
  float GetMainCameraTanHalfFov() const { return m_fMainCameraTanHalfFov; }
  float GetMainCameraViewportHeight() const { return m_fMainCameraViewportHeight; }

  /// \brief The render data manager's custom instance data index of plFoliageInstanceBones, shared with
  /// plFoliageBonesComponent; 0xFFFFFFFF before the first update.
  plUInt32 GetFoliageBonesDataIndex() const { return m_uiFoliageBonesDataIndex; }

  /// \brief Keeps a foliage composite tree standalone - its own bone instance at its real transform - until UnpinTree,
  /// for gameplay that needs it to move on its own (a tree being cut, shaken or climbed). The tree blends in over
  /// Vegetation.Composite.BlendTime once drawn. False when the instance does not exist. Pins count.
  bool PinTree(const plVegetationInstanceRef& tree);

  /// \brief Releases a PinTree. Once nothing else needs it for Vegetation.Composite.DemoteDelay the tree blends back to
  /// the shared wind.
  bool UnpinTree(const plVegetationInstanceRef& tree);

  /// \brief Foliage composite trees standing alone, fully blended, at the last update. For stats and tests.
  plUInt32 GetStandaloneCompositeTreeCount() const { return m_uiStandaloneCompositeTrees; }

  /// \brief Foliage composite trees blending between shared and standalone at the last update.
  plUInt32 GetBlendingCompositeTreeCount() const { return m_uiBlendingCompositeTrees; }

  /// \brief Shared wind variants registered with plFoliageBonePool.
  plUInt32 GetCompositeSharedVariantCount() const { return m_WindTiles.GetVariantCount(); }

  /// \brief The bone data a drawn foliage composite tree's instances carry: its tile's shared variant (when ready), its
  /// standalone palette (when promoted and posed), the blend between them and the tree's transform. uiTypeKey is the
  /// type's resource id hash.
  void FillTreeBones(plUInt64 uiTypeKey, const plVegetationCellInstance& tree, plFoliageInstanceBones& out_bones) const;
  void RecordCompositeFill(plUInt64 uiBytes) const
  {
    m_iCompositeFills.Increment();
    m_iCompositeInstanceBytes.Add(static_cast<plInt64>(uiBytes));
  }

  /// \brief Touch sources registered this frame, consumed by the touch map.
  struct TouchSource
  {
    plVec3 m_vPosition;
    float m_fRadius;
    plVec3 m_vVelocity;
    float m_fStrength;
  };
  plArrayPtr<const TouchSource> GetTouchSources() const { return m_TouchSources; }

  /// \brief Painted grass sources (one per layer and grass type) currently in the GPU pool.
  plUInt32 GetGrassSourceCount() const { return m_GrassSources.GetCount(); }

private:
  /// \brief Streaming state of one coverage tile of a grass source.
  struct GrassTileState
  {
    plBoundingBox m_Bounds = plBoundingBox::MakeInvalid(); ///< layer space, every strand pose of the tile
    plUInt64 m_uiContentHash = 0;
    float m_fDistance = 0.0f; ///< to the nearest streaming camera
    float m_fDensity = 1.0f;  ///< cull-side density scale set under pool pressure
    plUInt32 m_uiSampleStride = 1; ///< power-of-two resident root sampling
    plUInt32 m_uiRequestedStride = 1;
    bool m_bResident = false; ///< the tile's strands are in the pool
    bool m_bDirty = true;     ///< the coverage changed since the resident strands were grown
    bool m_bSeen = false;
    bool m_bFullCountValid = false;    ///< m_uiFullCount matches the coverage (cleared by IndexGrassTile)
    plUInt32 m_uiFullCount = 0;        ///< strands of the tile at stride 1 (Vegetation.Grass.CacheStrandCounts)
    plUInt32 m_uiFullCountPerTexel = 0; ///< density the count was taken at
    plUInt32 m_uiFullCountSeed = 0;     ///< type seed the count was taken with
  };

  /// \brief One grass type of one painted layer in the GPU strand pool, drawn through a generated render object.
  struct GrassLayerSource
  {
    plComponentHandle m_hLayer;
    plString m_sType;
    plUInt32 m_uiTypeSeed = 0;
    plGrassTypeResourceHandle m_hType;
    plUInt32 m_uiTypeChangeCounter = 0;
    plGrassSettings m_Settings;
    plMaterialResourceHandle m_hMaterial;
    float m_fTextureAspect = 1.0f;
    plGrassSourceHandle m_hSource;
    plGameObjectHandle m_hRenderObject;
    plComponentHandle m_hRenderComponent;
    plUInt32 m_uiCoverageCounter = 0;
    float m_fIndexedTexelSize = 0.0f;
    bool m_bIndexed = false;
    bool m_bSeen = false;
    bool m_bBoundsDirty = true;
    plHashTable<plUInt32, GrassTileState> m_Tiles; ///< every non-empty coverage tile, by plGrassCoverageTile::MakeKey
    plBoundingBox m_RenderBounds = plBoundingBox::MakeInvalid(); ///< layer space, union of the resident tiles
    plBoundingBox m_ChangedCasterBox = plBoundingBox::MakeInvalid(); ///< world space, tiles grown or freed this frame
    plBoundingBox m_LastCasterBox = plBoundingBox::MakeInvalid(); ///< world space, m_RenderBounds at the last update
    plTransform m_LastCasterTransform = plTransform::MakeIdentity();
    bool m_bCastsShadows = true; ///< type Cast Shadows and Vegetation.Grass.Shadows at the last update

    // Valid during UpdateGrass only.
    const plGrassCoverageEntry* m_pEntry = nullptr;
    float m_fTexelSize = 0.5f;
    plTransform m_LayerTransform = plTransform::MakeIdentity();
  };

  /// \brief Position of a main or editor view of this world, kept for a few seconds after the view last rendered.
  struct GrassCamera
  {
    plViewHandle m_hView;
    plVec3 m_vPosition = plVec3::MakeZero();
    plTime m_LastSeen;
  };

  /// Streams painted grass in the world update: indexes every active layer's coverage tiles per grass type, makes the
  /// tiles near a camera resident nearest first within the per-frame upload budget and frees far tiles. While the pool
  /// is full, a tile that does not fit evicts the farthest resident tiles beyond it, and the farthest tiles thin.
  /// Extraction never changes the pool.
  void UpdateGrass(const plWorldModule::UpdateContext& context);
  bool PrepareGrassSource(GrassLayerSource& ref_source, const plVegetationLayerComponent& layer);
  void UpdateGrassCameras();
  void IndexGrassTiles(GrassLayerSource& ref_source, const plGrassCoverageData& coverage, const plGrassCoverageEntry& entry, plUInt32 uiCoverageCounter);
  void IndexGrassTile(GrassLayerSource& ref_source, const plGrassCoverageEntry& entry, plUInt32 uiTileKey);
  void FreeGrassTile(GrassLayerSource& ref_source, plUInt32 uiTileKey, GrassTileState& ref_tile);

  /// Frees the farthest resident tile of any source whose camera distance exceeds fFartherThan. False when none does.
  bool EvictFarthestGrassTile(float fFartherThan);
  void AddGrassCasterChange(GrassLayerSource& ref_source, const GrassTileState& tile);
  void StreamGrassTiles();
  void UpdateGrassBudgetThinning();
  void UpdateGrassRenderObject(GrassLayerSource& ref_source, const plVegetationLayerComponent& layer);
  void DestroyGrassSource(GrassLayerSource& ref_source, bool bDeleteObjectNow = true);

  plDynamicArray<GrassLayerSource*> m_GrassSources; ///< owned
  plHybridArray<GrassCamera, 4> m_GrassCameras;
  bool m_bGrassRefusing = false; ///< a new tile did not fit the pool; new tiles wait until a tile is freed
  bool m_bGrassPressure = false; ///< thinning is active; ends once the pool is at most 90 % used
  plUInt32 m_uiGrassBudgetPages = 0;
  plUInt32 m_uiGrassResidentTiles = 0;
  plUInt32 m_uiGrassPendingTiles = 0; ///< tiles in range that wait for an upload
  struct Tile
  {
    plVegetationTypeResourceHandle m_hType;
    plVegetationSource::Enum m_Source = plVegetationSource::Script;
    plUInt32 m_uiInstanceCount = 0;
    plHybridArray<plUInt64, 8> m_Cells; ///< Keys of every cell holding instances of this tile.
  };

  static plUInt64 MakeCellKey(plInt32 iX, plInt32 iY);
  static void CellCoordsForPosition(const plVec3& vPosition, plInt32& out_iX, plInt32& out_iY);

  plVegetationCell& GetOrCreateCell(plInt32 iX, plInt32 iY);
  void DestroyCell(plUInt64 uiKey);
  void RemoveTileFromCell(plVegetationCell& cell, plVegetationTileId tileId);
  void NotifyCellChanged(plVegetationCell& cell);
  void BeginFrame(const plWorldModule::UpdateContext& context);
  friend class plVegetationCellComponent;
  void WatchCellDependencies(const plVegetationTypeResource& type) const;
  void CaptureMainCamera();
  void OnVegetationResourceEvent(const plResourceEvent& event);
  void RefreshCellResources();

  /// Keeps the shared wind variants of every wind tile with drawn foliage composite trees registered with
  /// plFoliageBonePool, and promotes trees that need their own motion to standalone instances (touch sources, the main
  /// camera, pins), blending them in and out (plVegetationCompositeWindTiles, plVegetationCompositeTreeWind).
  void UpdateCompositeBones();

  /// Finds a stored instance by its reference, nullptr when it does not exist.
  plVegetationCellInstance* FindInstance(const plVegetationInstanceRef& ref, plVegetationCellGroup*& out_pGroup);
  static void UnregisterBones(plVegetationCellGroup& ref_group, plVegetationCellInstance& ref_instance);
  static void UnregisterBones(plVegetationCellGroup& ref_group);
  void PublishTouchMap(const plWorldModule::UpdateContext& context);

  /// Registers a touch source for every dynamic or character physics actor inside the touch map around vFocus, nearest
  /// first up to Vegetation.Touch.MaxPhysicsSources. Actors carrying a plVegetationTouchComponent are skipped.
  void GatherPhysicsTouchSources(const plVec3& vFocus);

  /// Last position of a physics actor that registered a touch source, for its velocity.
  struct PhysicsTouchState
  {
    plVec3 m_vLastPosition = plVec3::MakeZero();
    plUInt32 m_uiLastSeenFrame = 0;
  };
  plHashTable<plGameObjectHandle, PhysicsTouchState> m_PhysicsTouchStates;
  plUInt32 m_uiPhysicsTouchFrame = 0;

  plIdTable<plVegetationTileId, Tile> m_Tiles;
  plMap<plUInt64, plVegetationCell*> m_Cells; ///< Owned; freed in DestroyCell / WorldClear.
  plUInt32 m_uiTotalInstances = 0;

  mutable plMutex m_InputMutex;
  plHashSet<plUInt64> m_ChangedTypes;
  plHashSet<plUInt64> m_ChangedGradients;
  plHashSet<plUInt64> m_ChangedMeshes;
  mutable plHashSet<plUInt64> m_WatchedMeshes;
  mutable plHashSet<plUInt64> m_WatchedGradients;
  mutable bool m_bCameraPending = false;
  mutable plVec3 m_vPendingCameraPosition = plVec3::MakeZero();
  mutable float m_fPendingCameraTanHalfFov = 0.5f;
  mutable float m_fPendingCameraHeight = 1080.0f;

  plVec3 m_vMainCameraPosition = plVec3::MakeZero();
  float m_fMainCameraTanHalfFov = 0.5f;
  float m_fMainCameraViewportHeight = 1080.0f;

  plUInt32 m_uiFoliageBonesDataIndex = 0xFFFFFFFF;
  plUInt32 m_uiStandaloneCompositeTrees = 0;
  mutable plAtomicInteger32 m_iCompositeFills = 0;
  mutable plAtomicInteger64 m_iCompositeInstanceBytes = 0;
  plUInt32 m_uiBlendingCompositeTrees = 0;

  plVegetationCompositeWindTiles m_WindTiles;
  float m_fWindTileSize = 256.0f; ///< Vegetation.Composite.WindTileSize at the last update; tree lookups use the same

  plHybridArray<TouchSource, 32> m_TouchSources;
  plHybridArray<TouchSource, 32> m_LastTouchSources; ///< Last frame's full set (components and physics), for promotion.
};
