#pragma once

#include <GameUiPlugin/Components/Implementation/UiMirror.h>

#if PL_ENABLED(PL_COMPILE_FOR_DEVELOPMENT)
/// Only the UI document's engine context owns history. Holding a frame never pauses game extraction.
class plUiInspectionHistory
{
public:
  bool Append(const plUiInspector::Snapshot& latest)
  {
    if (!latest || m_bFrozen || (!m_Frames.IsEmpty() && m_Frames.PeekBack() == latest))
      return false;
    m_Frames.PushBack(latest);
    m_uiBytes += latest->m_uiBytes;
    while (m_Frames.GetCount() > 120 || (m_Frames.GetCount() > 1 && m_uiBytes > 64 * 1024 * 1024))
    {
      m_uiBytes -= m_Frames[0]->m_uiBytes;
      m_Frames.RemoveAtAndCopy(0);
    }
    m_uiSample = m_Frames.GetCount() - 1;
    return true;
  }

  void Seek(plUInt32 index)
  {
    if (!m_Frames.IsEmpty())
    {
      m_bFrozen = true;
      m_uiSample = plMath::Min(index, m_Frames.GetCount() - 1);
    }
  }

  void Toggle()
  {
    if (!m_Frames.IsEmpty())
    {
      m_bFrozen = !m_bFrozen;
      if (!m_bFrozen)
        m_uiSample = m_Frames.GetCount() - 1;
    }
  }

  // Resolve by serial, not row number. A new event may have arrived during the click.
  bool FindEvent(plUInt64 serial, plUInt64& out_key)
  {
    for (plUInt32 i = 0; i < m_Frames.GetCount(); ++i)
    {
      const auto& frame = *m_Frames[i];
      if (frame.m_Events.IsEmpty() || frame.m_Events.PeekBack().m_uiSerial < serial)
        continue;
      for (const auto& input : frame.m_Events)
      {
        if (input.m_uiSerial != serial || input.m_uiNumber < m_Frames[0]->m_uiNumber)
          continue;
        Seek(i);
        // An unnamed target or repeated list item is ambiguous. Keep the user's selection.
        if (input.m_Target.IsEmpty())
          return true;
        plUInt64 match = 0;
        for (const auto& layer : frame.m_Layers)
          if (layer.m_Canvas.m_uiId == input.m_uiCanvas)
            for (const auto& node : layer.m_Canvas.m_Nodes)
              if (node.m_sName == input.m_Target)
              {
                if (match)
                  return true;
                match = node.m_uiKey;
              }
        if (match)
          out_key = match;
        return true;
      }
    }
    return false;
  }

  const plUiInspector::Snapshot& Current() const { return m_Frames[m_uiSample]; }
  plArrayPtr<const plUiInspector::Snapshot> Frames() const { return m_Frames; }
  bool Frozen() const { return m_bFrozen; }
  plUInt32 Index() const { return m_uiSample; }

private:
  plDynamicArray<plUiInspector::Snapshot> m_Frames;
  plUInt64 m_uiBytes = 0;
  plUInt32 m_uiSample = 0;
  bool m_bFrozen = false;
};
#endif
