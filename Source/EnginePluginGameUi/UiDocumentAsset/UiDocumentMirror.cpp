#include <EnginePluginGameUi/EnginePluginGameUiPCH.h>
#include <EnginePluginGameUi/UiDocumentAsset/UiDocumentContext.h>

#if PL_ENABLED(PL_COMPILE_FOR_DEVELOPMENT)

void plUiDocumentContext::SetMirror(bool enabled, bool game)
{
  const auto id = m_hCanvasComponent.GetInternalID().m_Data;
  if (m_bMirror)
    plUiInspector::Unwatch(id);
  m_History = {};
  m_uiSelection = 0;
  m_uiBounds = 1;
  m_bMirror = enabled;
  m_bGame = game;
  // The design status fields were replaced by runtime information while inspecting.
  m_uiLastSentBatches = m_uiLastSentQuads = plInvalidIndex;
  if (enabled)
  {
    plUiInspector::Watch(id, game);
    SendInspection();
  }
}

void plUiDocumentContext::UpdateMirror()
{
  const auto latest = plUiInspector::Latest(m_hCanvasComponent.GetInternalID().m_Data);
  if (m_History.Append(latest))
    SendInspection();
}

void plUiDocumentContext::Inspect(plStringView command, const plVariant& value)
{
  if (command == "Play" || command == "Design")
  {
    SetMirror(command == "Play", m_bPlayActive);
    return;
  }
  if (!m_bMirror || m_History.Frames().IsEmpty())
    return;
  const auto& frame = *m_History.Current();
  if (command == "Pick" && value.IsA<plVec2>())
  {
    plVec2 offset;
    const float scale = frame.Fit(GetPreviewViewportSize(), offset);
    if (scale <= 0)
      return;
    m_Pick = (value.Get<plVec2>() - offset) / scale;
    m_uiSelection = frame.Pick(m_Pick);
  }
  else if (command == "Below")
    m_uiSelection = frame.Pick(m_Pick, m_uiSelection);
  else if (command == "Select" && value.IsA<plUInt64>())
    m_uiSelection = value.Get<plUInt64>();
  else if (command == "Bounds")
    m_uiBounds = (m_uiBounds + 1) % 3;
  else if (command == "Freeze")
    m_History.Toggle();
  else if (command == "Event" && value.IsA<plUInt64>())
    m_History.FindEvent(value.Get<plUInt64>(), m_uiSelection);
  else if (command == "Seek" && value.IsA<plUInt32>())
    m_History.Seek(value.Get<plUInt32>());
  else if (command == "Back")
    m_History.Seek(m_History.Index() ? m_History.Index() - 1 : 0);
  else if (command == "Next")
    m_History.Seek(m_History.Index() + 1);
  SendInspection();
}

void plUiDocumentContext::SendInspection()
{
  plSimpleDocumentConfigMsgToEditor msg;
  msg.m_DocumentGuid = GetDocumentGuid();
  msg.m_sWhatToDo = "UiInspection";
  plVariantDictionary body;
  body["Game"] = m_bGame;
  body["Frozen"] = m_History.Frozen();
  body["Bounds"] = m_uiBounds;
  body["Sample"] = m_History.Index();
  body["Count"] = m_History.Frames().GetCount();

  if (!m_History.Frames().IsEmpty())
  {
    // Only the compact hierarchy and selected widget's properties cross IPC. The draw data stays here.
    const auto& frame = *m_History.Current();
    body["Viewport"] = plVec2(frame.m_Viewport.width, frame.m_Viewport.height);
    const plUiInspector::Node* selected = nullptr;
    const plUiInspector::Node* first = nullptr;
    plVariantArray rows, events, details, costs;
    plUInt32 layouts = 0, measures = 0, batches = 0, triangles = 0;
    for (const auto& layer : frame.m_Layers)
    {
      const auto& canvas = layer.m_Canvas;
      layouts += canvas.m_uiLayouts;
      measures += canvas.m_uiMeasures;
      batches += canvas.m_uiBatches;
      triangles += canvas.m_uiTriangles;
      for (const auto& node : canvas.m_Nodes)
      {
        if (!first)
          first = &node;
        if (node.m_uiKey == m_uiSelection)
          selected = &node;
        plStringBuilder label;
        if (!node.m_uiDepth)
          label.AppendFormat("{} / ", canvas.m_sDocument);
        label.Append(node.m_sName);
        if (node.m_iRow >= 0)
          label.AppendFormat(" [{}]", node.m_iRow);
        if (node.m_uiSpawn)
          label.AppendFormat(" +{}", node.m_uiSpawn);
        plStringBuilder state;
        if (!node.m_bVisible)
          state.Append("Hidden ");
        if (node.m_bFocused)
          state.Append("Focus ");
        if (node.m_bHovered)
          state.Append("Hover ");
        if (node.m_bPressed || node.m_iTouch >= 0)
          state.Append("Capture ");
        plVariantArray row;
        row.PushBack(node.m_uiKey);
        row.PushBack(node.m_uiDepth);
        row.PushBack(plString(label));
        row.PushBack(plString(state));
        rows.PushBack(row);
      }
    }
    if (!selected)
      selected = first;
    m_uiSelection = selected ? selected->m_uiKey : 0;
    body["Selected"] = m_uiSelection;
    body["Rows"] = rows;
    if (selected)
    {
      const auto& n = *selected;
      for (const auto& layer : frame.m_Layers)
      {
        const auto& nodes = layer.m_Canvas.m_Nodes;
        if (nodes.IsEmpty())
          continue;
        plUInt32 index = 0;
        while (index < nodes.GetCount() && &nodes[index] != selected)
          ++index;
        if (index == nodes.GetCount())
          continue;
        plHybridArray<plUInt32, 16> ancestors;
        while (index < nodes.GetCount())
        {
          ancestors.PushBack(index);
          index = nodes[index].m_uiParent;
        }
        plVariantArray path;
        for (plUInt32 j = ancestors.GetCount(); j-- > 0;)
        {
          const auto& ancestor = nodes[ancestors[j]];
          path.PushBack(ancestor.m_uiKey);
          path.PushBack(plString(ancestor.m_sName.GetSubString(0, 28)));
        }
        body["Path"] = path;
        break;
      }
      const char* section = "";
      auto field = [&](const char* name, const plFormatString& value) {
        plStringBuilder text;
        details.PushBack(plString(section));
        details.PushBack(plString(name));
        details.PushBack(plString(value.GetText(text)));
      };
      field("Widget", plFmt("{}", n.m_sName));
      field("Type", plFmt("{}", n.m_sType));
      field("Triangles", plFmt("{}", n.m_uiTriangles));
      section = "Layout";
      field("Position", plFmt("{}   {}", plArgF(n.m_Rect.x, 1), plArgF(n.m_Rect.y, 1)));
      field("Size", plFmt("{} x {}", plArgF(n.m_Rect.width, 1), plArgF(n.m_Rect.height, 1)));
      field("Clip (px)", plFmt("{} {}   {} x {}", n.m_Clip.x, n.m_Clip.y, n.m_Clip.width, n.m_Clip.height));
      field("Anchors", plFmt("{}, {}   /   {}, {}", n.m_AnchorMin.x, n.m_AnchorMin.y, n.m_AnchorMax.x, n.m_AnchorMax.y));
      field("Offsets", plFmt("{}  {}  {}  {}", n.m_Offsets.x, n.m_Offsets.y, n.m_Offsets.z, n.m_Offsets.w));
      field("Visibility", plFmt("{} / {}", n.m_bVisible ? "Shown" : "Hidden", n.m_sVisibility));
      section = "Style";
      field("Style", plFmt("{}", n.m_sStyle));
      field("RGBA", plFmt("{}  {}  {}  {}", n.m_Color.r, n.m_Color.g, n.m_Color.b, n.m_Color.a));
      field("Opacity", plFmt("{}%", plMath::Round(n.m_fOpacity * 100)));
      field("States", plFmt("{}", n.m_sStates.IsEmpty() ? "-" : n.m_sStates.GetData()));
      section = "State";
      field("Input", plFmt("{}", n.m_bDisabled ? "Disabled" : "Enabled"));
      field("Focus", plFmt("{}", n.m_bFocused ? "Yes" : "No"));
      field("Hover", plFmt("{} / {}%", n.m_bHovered ? "Yes" : "No", plMath::Round(n.m_fHover * 100)));
      field("Capture", plFmt("{} / {}%", n.m_bPressed || n.m_iTouch >= 0 ? "Yes" : "No", plMath::Round(n.m_fPress * 100)));
      if (!n.m_Bindings.IsEmpty())
      {
        field("Blackboard", plFmt("{} bound", n.m_Bindings.GetCount() / 2));
        for (plUInt32 i = 0; i + 1 < n.m_Bindings.GetCount(); i += 2)
          field(n.m_Bindings[i].GetData(), plFmt("{}", n.m_Bindings[i + 1]));
      }
    }
    body["Details"] = details;
    for (plUInt32 i = frame.m_Events.GetCount(); i-- > 0;)
    {
      const auto& input = frame.m_Events[i];
      if (input.m_uiNumber < m_History.Frames()[0]->m_uiNumber)
        continue;
      plVariantArray event;
      event.PushBack(input.m_uiSerial);
      event.PushBack(input.m_Line);
      events.PushBack(event);
    }
    body["Events"] = events;
    for (const auto& sample : m_History.Frames())
    {
      plUInt32 visits = 0;
      for (const auto& layer : sample->m_Layers)
        visits += layer.m_Canvas.m_uiLayouts;
      costs.PushBack(visits);
    }
    body["Costs"] = costs;
    plStringBuilder stats;
    stats.SetFormat("{} layout   {} measure   {} batches   {} triangles", layouts, measures, batches, triangles);
    body["Stats"] = plString(stats);
    stats.SetFormat("#{}    {} x {}    {} widgets{}", frame.m_uiNumber, frame.m_Viewport.width,
      frame.m_Viewport.height, rows.GetCount(), frame.m_bTruncated ? "  (limited)" : "");
    msg.m_sPayload = stats;
    plUiInspector::Display(m_hCanvasComponent.GetInternalID().m_Data, m_History.Current(), m_uiSelection, m_uiBounds);
  }
  else
    msg.m_sPayload = "Waiting for the first screen frame";

  msg.m_PayloadValue = body;
  SendProcessMessage(&msg);
}
#endif
