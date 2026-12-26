#pragma once

#include <atomic>

namespace plGrassResidency
{
  /// Frames retain extracted slot indices. Never recycle a source immediately, even when grass is disabled.
  inline bool CanRecycle(unsigned long long frame, unsigned long long freed)
  {
    return frame >= freed && frame - freed >= 4;
  }

  constexpr unsigned BufferCapacity(unsigned bytesPerItem)
  {
    return bytesPerItem == 0 ? 0 : 0xFFFFFFFFu / bytesPerItem;
  }

  constexpr bool CanAppendUpload(unsigned existingWords, unsigned records, unsigned wordsPerRecord)
  {
    return existingWords <= BufferCapacity(4) && wordsPerRecord > 0 &&
           records <= (BufferCapacity(4) - existingWords) / wordsPerRecord;
  }

  /// Stage every replacement before retiring any old buffer. The device defers destruction until the end
  /// of the frame, including the old pool buffers referenced by the graph's copy pass.
  template <class Device, class Handle>
  class BufferBatch
  {
  public:
    explicit BufferBatch(Device& device)
      : m_Device(device)
    {
    }

    BufferBatch(const BufferBatch&) = delete;
    BufferBatch& operator=(const BufferBatch&) = delete;

    ~BufferBatch()
    {
      for (unsigned i = 0; i < m_uiCount; ++i)
        m_Device.DestroyBuffer(m_Changes[i].m_hNext);
    }

    bool Stage(Handle& target, Handle next)
    {
      if (next.IsInvalidated() || m_Device.GetBuffer(next) == nullptr)
        return false;
      if (m_uiCount == 8)
      {
        m_Device.DestroyBuffer(next);
        return false;
      }
      m_Changes[m_uiCount++] = {&target, next};
      return true;
    }

    void Commit()
    {
      for (unsigned i = 0; i < m_uiCount; ++i)
      {
        Change& change = m_Changes[i];
        Handle& target = *change.m_pTarget;
        if (!target.IsInvalidated())
          m_Device.DestroyBuffer(target);
        target = change.m_hNext;
      }
      m_uiCount = 0;
    }

  private:
    struct Change
    {
      Handle* m_pTarget;
      Handle m_hNext;
    };
    Change m_Changes[8];
    unsigned m_uiCount = 0;
    Device& m_Device;
  };

  /// Graph recording may run in parallel. One upload and one successful callback per generation wave are required.
  /// This tracks command recording only. GPU submission and completion remain the device's responsibility.
  struct Recording
  {
    unsigned m_uiExpected = 0;
    std::atomic<unsigned> m_uiRecorded{0};
    std::atomic<bool> m_bFailed{false};

    void Finish(bool bSuccess)
    {
      if (bSuccess)
        ++m_uiRecorded;
      else
        m_bFailed = true;
    }

    bool Complete() const { return m_uiExpected > 0 && !m_bFailed && m_uiRecorded == m_uiExpected; }
  };

  /// Bound CPU regeneration after a disabled interval, a recording failure or a pool refusal.
  struct SurfaceRetry
  {
    static constexpr unsigned BudgetPerUpdate = 8;
    unsigned m_uiDelay = 0;
    bool m_bPending = false;

    void Request(unsigned delay = 0)
    {
      m_uiDelay = delay;
      m_bPending = true;
    }

    bool Admit(unsigned& budget)
    {
      if (!m_bPending)
        return true;
      if (m_uiDelay > 0)
      {
        --m_uiDelay;
        return false;
      }
      if (budget == 0)
        return false;
      --budget;
      m_bPending = false;
      return true;
    }
  };
}
