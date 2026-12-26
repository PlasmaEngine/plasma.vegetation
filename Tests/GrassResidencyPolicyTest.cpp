#include <VegetationPlugin/Grass/GrassResidencyPolicy.h>

#include <array>
#include <cassert>
#include <set>
#include <thread>

namespace
{
  struct Handle
  {
    unsigned id = 0;
    bool IsInvalidated() const { return id == 0; }
  };

  struct Device
  {
    std::set<unsigned> dead;
    const Device* GetBuffer(Handle h) const { return h.id > 0 && !dead.count(h.id) ? this : nullptr; }
    void DestroyBuffer(Handle& h)
    {
      assert(!h.IsInvalidated() && dead.insert(h.id).second);
      h = {};
    }
  };
}

int main()
{
  using namespace plGrassResidency;
  static_assert(BufferCapacity(4096 * 32) == 32767);
  static_assert(BufferCapacity(4096 * 20) == 52428);
  static_assert(CanAppendUpload(7, 134217727, 8));
  static_assert(!CanAppendUpload(8, 134217727, 8));
  static_assert(!CanAppendUpload(0xFFFFFFFFu, 1, 1));
  static_assert(!CanAppendUpload(0, 0xFFFFFFFFu, 8));

  for (unsigned fail = 0; fail <= 8; ++fail)
  {
    Device device;
    Handle live[8];
    for (unsigned i = 0; i < 8; ++i)
      live[i].id = i + 1;
    {
      BufferBatch<Device, Handle> batch(device);
      for (unsigned i = 0; i < 8; ++i)
      {
        const bool ok = batch.Stage(live[i], i == fail ? Handle{} : Handle{100 + i});
        assert(ok == (i != fail));
        if (!ok)
          break;
      }
      assert(device.dead.empty());
      if (fail == 8)
        batch.Commit();
    }
    assert(device.dead.size() == fail);
    for (unsigned i = 0; i < 8; ++i)
    {
      assert(live[i].id == (fail == 8 ? 100 + i : i + 1));
      assert(device.GetBuffer(live[i]) != nullptr);
    }
  }

  for (int fail = -1; fail <= 8; ++fail)
  {
    Recording state;
    state.m_uiExpected = 9;
    assert(!state.Complete());
    std::array<std::thread, 8> waves;
    for (int i = 0; i < 8; ++i)
      waves[i] = std::thread([&state, fail, i]() { state.Finish(i != fail); });
    for (auto& wave : waves)
      wave.join();
    assert(!state.Complete());
    state.Finish(fail != 8);
    assert(state.Complete() == (fail < 0));
  }

  for (unsigned frame = 0; frame < 10000; ++frame)
  {
    assert(!CanRecycle(frame, frame + 1));
    assert(!CanRecycle(frame + 3, frame));
    assert(CanRecycle(frame + 4, frame));
  }

  SurfaceRetry pending[65];
  for (auto& state : pending)
    state.Request();
  unsigned served = 0;
  for (unsigned frame = 0; frame < 9; ++frame)
  {
    unsigned budget = SurfaceRetry::BudgetPerUpdate;
    const auto before = served;
    for (auto& state : pending)
      if (state.m_bPending && state.Admit(budget))
        ++served;
    assert(served - before <= SurfaceRetry::BudgetPerUpdate);
  }
  assert(served == 65);
  pending[0].Request(15);
  unsigned budget = 1;
  for (int i = 0; i < 15; ++i)
    assert(!pending[0].Admit(budget));
  assert(pending[0].Admit(budget) && budget == 0);
}
