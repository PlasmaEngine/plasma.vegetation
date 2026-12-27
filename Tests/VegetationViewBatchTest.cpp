#include <VegetationPlugin/Components/VegetationViewBatch.h>

#include <algorithm>
#include <array>
#include <cassert>
#include <vector>

struct Batch
{
  plVegetationViewBatchKey m_Key{};
  unsigned long long m_uiFrame = 0;
  bool m_bReady = false;
};

struct Batches : std::vector<Batch>
{
  unsigned GetCount() const { return static_cast<unsigned>(size()); }
};

static unsigned Draw(Batches& sets, const plVegetationViewBatchKey& key, unsigned frame)
{
  unsigned index = key.Select(sets, frame);
  if (index == sets.GetCount())
    sets.emplace_back();
  sets[index] = {key, frame, true};
  return index;
}

int main()
{
  const plVegetationViewBatchKey main{1, 2, 3, 0.6f, 1, 1, 42, false};
  auto other = main;
  other.m_fX += 1000;
  auto zoom = main;
  zoom.m_fTanHalfFov /= 2;
  auto shadow = main;
  shadow.m_bShadow = true;
  auto revised = main;
  ++revised.m_uiTypeRevision;
  auto sparse = main;
  sparse.m_fDensity = 0.2f;
  auto distant = main;
  distant.m_fDistanceScale = 2.0f;
  const plVegetationViewBatchKey keys[] = {main, other, zoom, shadow, revised, sparse, distant};

  std::array<unsigned, 7> order{0, 1, 2, 3, 4, 5, 6};
  Batches sets;
  unsigned frame = 0;
  do
  {
    unsigned indices[7];
    for (unsigned i : order)
      indices[i] = Draw(sets, keys[i], frame);

    // Check every previously emitted reference after all views have extracted, including frame zero.
    assert(sets.size() == order.size());
    for (unsigned i : order)
    {
      assert(sets[indices[i]].m_Key.Matches(keys[i]));
      assert(keys[i].Select(sets, frame) == indices[i]);
    }
    ++frame;
  } while (std::next_permutation(order.begin(), order.end()));
  assert(frame == 5040);

  Batches retry;
  auto index = Draw(retry, main, frame);
  retry[index].m_bReady = false;
  assert(main.Select(retry, frame) == retry.GetCount());
  assert(main.Select(retry, frame + 1) == index);
  assert(!main.Retired(frame + 4, frame));
  assert(main.Retired(frame + 5, frame));
}
