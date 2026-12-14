#include <EditorPluginGameUi/EditorPluginGameUiPCH.h>
#include <EditorFramework/EngineShell/DocumentFrame.h>
#include <EditorPluginGameUi/UiDocumentAsset/UiDocumentAssetWindow.h>
#include <EditorPluginGameUi/UiDocumentAsset/UiStudioPanel.h>
#include <EditorUi/Widgets.h>
#include <ToolsFoundation/Selection/SelectionManager.h>

namespace
{
  struct InspectionSlot
  {
    const char* id;
    const char* title;
    const char* target;
    plEditorUiDockSide side;
    plUiStudioPanel::Kind kind;
    plEditorUi::Icon icon;
  };

  const InspectionSlot s_Slots[] = {
    {"LiveTree", "Live hierarchy", "Hierarchy", plEditorUiDockSide::Left, plUiStudioPanel::Kind::Hierarchy, plEditorUi::Icon::Tree},
    {"Inspector", "Inspector", "Properties", plEditorUiDockSide::Right, plUiStudioPanel::Kind::Details, plEditorUi::Icon::Locked},
    {"Trace", "Events & performance", "Animations", plEditorUiDockSide::Bottom, plUiStudioPanel::Kind::Timeline, plEditorUi::Icon::CallTree},
  };
}

void plUiDocumentAssetDocumentWindow::AttachStudio(plEditorUiDocumentFrame* frame)
{
  m_pFrame = frame;
  for (auto& panel : m_InspectionPanels)
    panel = nullptr;
  if (frame && (m_bGameRunning || m_bInspect))
    m_Timers.Start(plTime::MakeZero(), [this]() {
      if (!m_pFrame)
        return;
      if (m_bInspect && !m_InspectionPanels[0])
        BuildInspectionPanels();
      else if (m_bGameRunning)
        SetInspection(true);
    });
}

void plUiDocumentAssetDocumentWindow::StudioAction(plStringView action)
{
  if (!m_pFrame)
    return;

  auto& panels = m_pFrame->GetPanels();
  auto show = [&](plStringView name) {
    panels.OpenPanel(name);
    panels.SetCurrentPanel(name);
  };
  if (action == "Design" || action == "Stop")
  {
    SetInspection(false);
    if (m_bInteractMode)
      OnCanvasToolBarChanged(plUiCanvasToolBarView::Control::Interact, 0);
  }
  else if (m_bInspect)
  {
    if (action == "LiveTree" || action == "Inspector" || action == "Trace")
      show(action);
    else
      Inspect(action);
  }
  else if (action == "Play")
    SetInspection(true);
  else if (action == "Test")
    OnCanvasToolBarChanged(plUiCanvasToolBarView::Control::Interact, !m_bInteractMode);
  else if (action == "AddBinding")
  {
    show("Bindings");
    OnAddBindingRequested();
  }
  else if (action == "AddClip")
  {
    show("Animations");
    show("Properties");
    OnAddClipRequested();
  }
  else
    show(action);
}

void plUiDocumentAssetDocumentWindow::Inspect(plStringView command, const plVariant& value)
{
  if (plEditorEngineProcessConnection::GetSingleton()->IsProcessCrashed())
    return;
  plSimpleDocumentConfigMsgToEngine msg;
  msg.m_sWhatToDo = "UiInspect";
  msg.m_sPayload = command;
  msg.m_PayloadValue = value;
  GetEditorEngineConnection()->SendMessage(&msg);
}

void plUiDocumentAssetDocumentWindow::BuildInspectionPanels()
{
  auto& panels = m_pFrame->GetPanels();
  m_DesignTabs.Clear();
  for (const char* name : {"Hierarchy", "Palette", "Properties", "RectTransform", "Style", "SizeFit", "TextFit", "Animations", "Bindings", "States"})
    if (panels.IsPanelCurrent(name))
      m_DesignTabs.PushBack(name);

  for (plUInt32 i = 0; i < PL_ARRAY_SIZE(s_Slots); ++i)
  {
    const auto& slot = s_Slots[i];
    auto content = PL_DEFAULT_NEW(plUiStudioPanel, slot.kind);
    content->m_Command = [this](plStringView command, const plVariant& value) {
      if (m_bInspect)
        Inspect(command, value);
    };
    m_InspectionPanels[i] = static_cast<plUiStudioPanel*>(m_pFrame->AddContent({slot.id, slot.title}, std::move(content)));
    if (!m_InspectionPanels[i])
      continue;
    panels.SetPanelIcon(slot.id, plEditorUi::IconPath(slot.icon));
    if (panels.IsPanelOpen(slot.target))
      panels.DockPanel(slot.id, slot.target, plEditorUiDockSide::Tab);
    else
      panels.DockPanel(slot.id, "View", slot.side, 0.26f);
    panels.SetCurrentPanel(slot.id);
  }
}

void plUiDocumentAssetDocumentWindow::SetInspection(bool enabled)
{
  if (m_bInspect == enabled)
    return;
  if (enabled)
  {
    if (!m_pFrame || plEditorEngineProcessConnection::GetSingleton()->IsProcessCrashed())
    {
      SetCanvasStatusMessage("Connect the engine process to inspect GameUI");
      return;
    }
    EndDrag(false);
    m_bPanning = false;
    SetInteractMode(false);
    SyncCanvasToolBar();
    m_DesignSelection.Clear();
    for (const auto* obj : GetDocument()->GetSelectionManager()->GetSelection())
      m_DesignSelection.PushBack(obj->GetGuid());
    m_bWasReadOnly = GetDocument()->IsReadOnly();
    GetDocument()->SetReadOnly(true);
    m_bInspect = true;
    BuildInspectionPanels();
    m_RuntimeSize.SetZero();
    m_RuntimePath.Clear();
    m_pCanvasStatusRow->SetPath({});
    m_pCanvasStatusRow->SetDrawStats({}, {});
    m_pCanvasStatusRow->SetTextFitSummary(0, 0);
    SetCanvasStatusMessage("Waiting for screen UI...");
    Inspect("Play");
  }
  else
  {
    m_bInspect = false;
    Inspect("Design");
    GetDocument()->SetReadOnly(m_bWasReadOnly);
    if (m_pFrame)
    {
      for (const auto& slot : s_Slots)
        m_pFrame->RemoveContent(slot.id);
      for (const auto& name : m_DesignTabs)
        m_pFrame->GetPanels().SetCurrentPanel(name);
    }
    for (auto& panel : m_InspectionPanels)
      panel = nullptr;
    SelectElements(m_DesignSelection);
    SyncHierarchySelection();
    UpdateSelectionUi();
  }
  m_pCanvasToolBarView->SetInspection(enabled, false, 1, m_bGameRunning);
}
