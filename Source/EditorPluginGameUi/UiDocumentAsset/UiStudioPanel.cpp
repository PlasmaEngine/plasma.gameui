#include <EditorPluginGameUi/EditorPluginGameUiPCH.h>
#include <EditorPluginGameUi/UiDocumentAsset/UiEngineWidgets.h>
#include <EditorPluginGameUi/UiDocumentAsset/UiStudioPanel.h>
#include <EditorUi/Surface.h>
#include <GameUiPlugin/Components/UiCanvasComponent.h>

namespace
{
  plUiScrollView* List(plUiPanel* root, float top)
  {
    plUiScrollView* list = PL_DEFAULT_NEW(plUiScrollView);
    plEditorUi::Fill(list, plVec4(0, top, 0, 0));
    list->m_sName = "Inspection.List";
    list->m_fSpacing = 0;
    list->m_Color = plEditorUi::Surface();
    root->m_Children.PushBack(list);
    return list;
  }

  plUiPanel* Row(plUiScrollView* list, plUInt32 i)
  {
    auto* row = plEditorUi::Panel(list);
    row->m_vOffsets.w = 24;
    row->m_Color = i % 2 ? plEditorUi::Surface() : plEditorUi::Field();
    return row;
  }
}

plUiStudioPanel::plUiStudioPanel(Kind kind)
  : plEditorUiContent(kind == Kind::Hierarchy ? "GameUi.LiveTree" : kind == Kind::Details ? "GameUi.Inspect" : "GameUi.Trace")
  , m_Kind(kind)
{
  if (!IsReady() || kind != Kind::Hierarchy)
    return;
  m_Search = PL_DEFAULT_NEW(plEditorUiSearchField, *GetSurface(), "Live.Search");
  m_Tree = PL_DEFAULT_NEW(plEditorUiTree, *GetSurface(), "Live.Tree", static_cast<plEditorUiTreeAdapter&>(*this));
  m_Search->m_Events.AddEventHandler([this](const plEditorUiSearchFieldEvent& e) {
    if (e.m_Type == plEditorUiSearchFieldEvent::Type::TextChanged)
      m_Tree->SetFilter(m_Search->GetText());
  });
  m_Tree->m_Events.AddEventHandler([this](const plEditorUiTreeEvent& e) {
    if (e.m_Type == plEditorUiTreeEvent::Type::ClearFilters)
      m_Search->SetText({});
    if (!m_bSync && e.m_Type == plEditorUiTreeEvent::Type::SelectionChanged && m_Command.IsValid() && m_Tree->GetCurrent())
      m_Command("Select", m_Tree->GetCurrent());
  });
}

void plUiStudioPanel::GetChildren(plUInt64 parent, plDynamicArray<plUInt64>& children) const
{
  children.Clear();
  if (auto* item = m_Items.GetValue(parent))
    children = item->m_Children;
}

plUInt64 plUiStudioPanel::GetParent(plUInt64 id) const
{
  auto* item = m_Items.GetValue(id);
  return item ? item->m_uiParent : InvalidParent;
}

void plUiStudioPanel::GetRow(plUInt64 id, plEditorUiTreeRow& row) const
{
  if (auto* item = m_Items.GetValue(id))
  {
    row.m_sText = item->m_Label;
    row.m_sBadge = item->m_State;
    row.m_BadgeColor = plEditorUi::Accent();
    if (item->m_State.StartsWith("Hidden"))
      row.m_TextStyle = plEditorUiTreeTextStyle::Dimmed;
  }
}

void plUiStudioPanel::UpdateTree()
{
  m_bSync = true;
  const bool initial = m_Items.IsEmpty();
  m_Items.Clear();
  plDynamicArray<plUInt64> parents;
  parents.PushBack(0);
  const auto rows = m_Frame["Rows"];
  if (rows.IsA<plVariantArray>())
  {
    for (const auto& row : rows.Get<plVariantArray>())
    {
      const auto& cells = row.Get<plVariantArray>();
      const auto id = cells[0].Get<plUInt64>();
      const auto depth = cells[1].Get<plUInt32>();
      if (depth >= parents.GetCount() || !id || m_Items.Contains(id))
        continue;
      const auto parent = parents[depth];
      parents.SetCount(depth + 1);
      parents.PushBack(id);
      m_Items[parent].m_Children.PushBack(id);
      auto& item = m_Items[id];
      item.m_uiParent = parent;
      item.m_Label = cells[2].Get<plString>();
      item.m_State = cells[3].Get<plString>();
    }
  }
  if (initial)
    m_Tree->ExpandAll();
  else
    m_Tree->Refresh();
  const auto selected = rows.IsValid() ? m_Frame["Selected"].Get<plUInt64>() : 0;
  if (selected && !m_Tree->IsSelected(selected))
  {
    if (!m_Tree->GetFilter().IsEmpty())
    {
      bool visible = false;
      for (plUInt32 i = 0; i < m_Tree->GetVisibleRowCount(); ++i)
        visible |= m_Tree->GetVisibleRow(i) == selected;
      if (!visible)
        m_Search->SetText({});
    }
    m_Tree->SetSelection(plArrayPtr<const plUInt64>(&selected, 1));
    m_Tree->Reveal(selected);
  }
  m_bSync = false;
}

void plUiStudioPanel::SetFrame(const plVariant& frame)
{
  m_bDirty |= !m_Frame.IsValid() || m_Kind == Kind::Timeline ||
    (m_Kind == Kind::Details && m_Frame["Details"] != frame["Details"]);
  if (m_Tree && (!m_Frame.IsValid() || m_Frame["Selected"] != frame["Selected"] || m_Frame["Rows"] != frame["Rows"]))
  {
    m_Frame = frame;
    UpdateTree();
  }
  else
    m_Frame = frame;
}

void plUiStudioPanel::OnUiUpdate()
{
  using namespace plEditorUi;
  if (!m_bDirty && m_Size == GetSurface()->GetLogicalSize())
    return;
  if (GetSurface()->IsPointerPressed())
    return;
  m_Size = GetSurface()->GetLogicalSize();
  m_bDirty = false;
  auto* root = Panel();
  root->m_Color = Surface();
  if (m_Tree)
  {
    auto* search = m_Search->Build(root, "Find runtime widget");
    plGameUiEditor::Place(search, plRectFloat(6, 5, plMath::Max(1.f, m_Size.x - 12), ControlHeight));
    auto* list = Panel(root);
    Fill(list, plVec4(0, ControlHeight + 10, 0, 0));
    m_Tree->Build(list);
  }
  else if (!m_Frame.IsValid() || !m_Frame["Count"].ConvertTo<plUInt32>())
    TextAt(root, "Waiting for screen UI...", plRectFloat(10, 8, m_Size.x, 24), Dim());
  else if (m_Kind == Kind::Timeline)
    BuildTimeline(root);
  else if (m_Frame["Details"].Get<plVariantArray>().IsEmpty())
    TextAt(root, "No screen widgets in this frame", plRectFloat(10, 8, m_Size.x, 24), Dim());
  else
    BuildDetails(root);
  SetDocument(Finish(root));
}

void plUiStudioPanel::BuildDetails(plUiPanel* root)
{
  using namespace plEditorUi;
  const auto data = m_Frame["Details"];
  const auto& fields = data.Get<plVariantArray>();
  const char* tabs[] = {"Layout", "Style", "State"};
  const float w = plMath::Max(1.f, (m_Size.x - 16) / 3);
  for (plUInt32 i = 0; i < 3; ++i)
  {
    auto* button = plGameUiEditor::TextButton(root, plRectFloat(4 + i * (w + 4), 5, w, ControlHeight), tabs[i], tabs[i]);
    if (i == m_uiTab)
      button->m_Color = Selection();
  }
  auto* list = List(root, ControlHeight + 10);
  plUInt32 count = 0;
  for (plUInt32 i = 0; i + 2 < fields.GetCount(); i += 3)
  {
    const auto& section = fields[i].Get<plString>();
    if (!section.IsEmpty() && section != tabs[m_uiTab])
      continue;
    auto* row = Row(list, count++);
    plGameUiEditor::CellText(row, plRectFloat(0, 0, 90, 24), fields[i + 1].Get<plString>(), Dim());
    plGameUiEditor::CellText(row, plRectFloat(90, 0, plMath::Max(1.f, m_Size.x - 105), 24), fields[i + 2].Get<plString>(), i ? Foreground() : Accent());
  }
}

void plUiStudioPanel::BuildTimeline(plUiPanel* root)
{
  using namespace plEditorUi;
  const auto costs = m_Frame["Costs"];
  const auto& values = costs.Get<plVariantArray>();
  const auto sample = m_Frame["Sample"].Get<plUInt32>();
  const float w = plMath::Max(1.f, m_Size.x - 12);
  const auto count = values.GetCount();
  const float step = w / count;
  plUInt32 peak = 1;
  for (const auto& v : values)
    peak = plMath::Max(peak, v.Get<plUInt32>());
  TextAt(root, m_Frame["Stats"].Get<plString>(), plRectFloat(8, 0, w, 24), Foreground());
  for (plUInt32 i = 0; i < count; ++i)
  {
    const float h = 2 + values[i].Get<plUInt32>() * 28.f / peak;
    auto* bar = Panel(root);
    plGameUiEditor::Place(bar, plRectFloat(6 + step * i, 56 - h, plMath::Max(1.f, step - 1), h));
    bar->m_Color = i == sample ? Accent() : plGameUiEditor::Mix(Surface(), Accent(), .42f);
    plStringBuilder id;
    id.SetFormat("Seek.{}", i);
    auto* hit = Button(root, "", id);
    plGameUiEditor::Place(hit, plRectFloat(6 + step * i, 24, step, 34));
    hit->m_Color = plColorGammaUB(0,0,0,0);
    hit->m_HoverColor = plGameUiEditor::WithAlpha(Accent(), 70);
    hit->m_BorderColor = hit->m_Color;
    SetToolTip(GetSurface()->GetBlackboard(), id, "Inspect this sample");
  }
  TextAt(root, "EVENTS    /    Select an event or a layout sample to freeze", plRectFloat(8, 60, w, 24), Dim(), MinFontSize);
  auto* list = List(root, 84);
  const auto data = m_Frame["Events"];
  plUInt32 i = 0;
  for (const auto& event : data.Get<plVariantArray>())
  {
    const auto& fields = event.Get<plVariantArray>();
    auto* row = Row(list, i++);
    plStringBuilder id;
    id.SetFormat("Event.{}", fields[0].Get<plUInt64>());
    auto* button = Button(row, "", id);
    button->ClearChildren();
    Fill(button);
    button->m_Color = button->m_BorderColor = plColorGammaUB(0, 0, 0, 0);
    button->m_HoverColor = Selection();
    plGameUiEditor::CellText(button, plRectFloat(0, 0, w, 24), fields[1].Get<plString>(), Foreground(), true);
  }
  if (!i)
    plGameUiEditor::CellText(Row(list, 0), plRectFloat(0, 0, w, 24), "No input events recorded", Dim());
}

void plUiStudioPanel::OnUiEvent(const plMsgUiEvent& event)
{
  auto action = event.m_sIdentifier.GetView();
  if (action.StartsWith("Event."))
  {
    action.Shrink(6, 0);
    plInt64 serial;
    if (m_Command.IsValid() && plConversionUtils::StringToInt64(action, serial).Succeeded() && serial > 0)
      m_Command("Event", static_cast<plUInt64>(serial));
    return;
  }
  if (action.StartsWith("Seek."))
  {
    action.Shrink(5, 0);
    plUInt32 index;
    if (m_Command.IsValid() && plConversionUtils::StringToUInt(action, index).Succeeded())
      m_Command("Seek", index);
    return;
  }
  m_uiTab = action == "Style" ? 1 : action == "State" ? 2 : 0;
  m_bDirty = true;
}
