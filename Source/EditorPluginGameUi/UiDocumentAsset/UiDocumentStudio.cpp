#include <EditorPluginGameUi/EditorPluginGameUiPCH.h>
#include <EditorFramework/EngineShell/DocumentFrame.h>
#include <EditorPluginGameUi/UiDocumentAsset/UiDocumentAssetWindow.h>
#include <EditorPluginGameUi/UiDocumentAsset/UiStudioPanel.h>
#include <EditorUi/Widgets.h>
#include <ToolsFoundation/Selection/SelectionManager.h>

plEvent<const plDocument*> plUiDocumentAssetDocumentWindow::s_ModeChanged;

namespace
{
  // The shell restores saved layouts after CreatePanels. Upgrade the old button strip once,
  // leaving split, floating and auto-hidden tool arrangements alone.
  void UpgradeBottomTools(plEditorUiDockManager& panels)
  {
    constexpr const char* key = "GameUi/TabbedBottomTools";
    if (!plEditorUi::LoadSetting(key).IsEmpty())
      return;
    plEditorUi::SaveSetting(key, "1");

    const char* tools[] = {"Animations", "Bindings", "States"};
    const char* anchor = nullptr;
    for (const char* id : tools)
    {
      if (panels.IsInShell(id) || panels.IsPanelUnpinned(id) || panels.GetPanelHost(id) != &panels.GetHost())
        return;
      if (!panels.IsPanelOpen(id))
        continue;
      if (anchor || panels.IsInSameArea(id, "Canvas") || panels.IsInSameArea(id, "Properties") || panels.IsInSameArea(id, "Hierarchy"))
        return;
      anchor = id;
    }
    if (!panels.IsPanelCurrent("Canvas") || panels.IsInShell("Canvas"))
      return;
    if (!anchor)
    {
      anchor = "Animations";
      panels.OpenPanel(anchor);
      panels.DockPanel(anchor, "Canvas", plEditorUiDockSide::Bottom, .30f);
    }
    for (const char* id : tools)
    {
      if (panels.IsPanelOpen(id))
        continue;
      panels.OpenPanel(id);
      panels.DockPanel(id, anchor, plEditorUiDockSide::Tab);
    }
    panels.SetCurrentPanel(anchor);
  }
}

void plUiDocumentAssetDocumentWindow::AttachStudio(plEditorUiDocumentFrame* frame)
{
  m_pFrame = frame;
  ++m_uiStudioRevision;
  m_HiddenPanels.Clear();
  m_OpenedPanels.Clear();
  m_PreviousTabs.Clear();
  if (!frame)
  {
    for (auto& panel : m_InspectionPanels)
      panel = nullptr;
  }
  else
    m_Timers.Start(plTime::MakeZero(), [this]() {
      if (!m_pFrame)
        return;
      UpgradeBottomTools(m_pFrame->GetPanels());
      if (m_bGameRunning && !m_bInspect)
        SetInspection(true);
      else
        SyncWorkspaceMode();
    });
}

void plUiDocumentAssetDocumentWindow::ShowTool(plStringView id, bool toggle)
{
  if (!m_pFrame || m_bInspect || m_bInteractMode)
    return;
  auto& panels = m_pFrame->GetPanels();
  if (toggle && panels.IsPanelCurrent(id))
  {
    panels.ClosePanel(id);
    return;
  }
  panels.OpenPanel(id);
  panels.SetCurrentPanel(id);
}

void plUiDocumentAssetDocumentWindow::SyncWorkspaceMode()
{
  ++m_uiStudioRevision;
  if (!m_pFrame)
    return;
  auto& panels = m_pFrame->GetPanels();
  // A slot moved to the main shell can be shared between documents. Never close those slots
  // or move floating panels back into the document just to switch modes.
  if (m_bInspect || m_bInteractMode)
  {
    // Closing a tab selects its neighbour. Capture the active tabs before any close,
    // then close the bottom group backwards so reopening appends tabs in their original order.
    const char* tools[] = {"Canvas", "Hierarchy", "Properties", "Palette", "States", "Bindings", "Animations"};
    for (const char* id : tools)
      if (panels.IsPanelCurrent(id))
        m_PreviousTabs.PushBack(id);
    for (const char* id : tools)
    {
      const bool needed = plStringView(id) == "Canvas" || (m_bInspect && (plStringView(id) == "Hierarchy" || plStringView(id) == "Properties"));
      if (needed && !panels.IsPanelOpen(id))
      {
        m_OpenedPanels.PushBack(id);
        panels.OpenPanel(id);
      }
      if (!needed && panels.IsPanelOpen(id) && !panels.IsInShell(id) && !panels.IsPanelUnpinned(id) &&
          panels.GetPanelHost(id) == &panels.GetHost())
      {
        m_HiddenPanels.PushBack(id);
        panels.ClosePanel(id);
      }
    }
    if (m_bInspect)
    {
      panels.SetCurrentPanel("Hierarchy");
      panels.SetCurrentPanel("Properties");
    }
    panels.SetCurrentPanel("Canvas");
  }
  else
  {
    for (plUInt32 i = m_HiddenPanels.GetCount(); i-- > 0;)
      panels.OpenPanel(m_HiddenPanels[i]);
    for (const auto& id : m_OpenedPanels)
      panels.ClosePanel(id);
    for (const auto& id : m_PreviousTabs)
      panels.SetCurrentPanel(id);
    m_HiddenPanels.Clear();
    m_OpenedPanels.Clear();
    m_PreviousTabs.Clear();
  }
  s_ModeChanged.Broadcast(GetDocument());
}

void plUiDocumentAssetDocumentWindow::StudioAction(plStringView action)
{
  if (!m_pFrame)
    return;

  ++m_uiStudioRevision;
  if (action == "Design" || action == "Stop")
  {
    SetInspection(false);
    if (m_bInteractMode)
      OnCanvasToolBarChanged(plUiCanvasToolBarView::Control::Interact, 0);
  }
  else if (m_bInspect && action != "Play")
    Inspect(action);
  else if (action == "Play")
    SetInspection(!m_bInspect);
  else if (action == "Test")
    OnCanvasToolBarChanged(plUiCanvasToolBarView::Control::Interact, !m_bInteractMode);
  else if (action == "Rotate")
  {
    if (!m_vDeviceResolution.x)
      SetDevicePreset(1);
    plMath::Swap(m_vDeviceResolution.x, m_vDeviceResolution.y);
    m_vPan.SetZero();
    RefreshCanvasView();
  }
  else if (action == "In" || action == "Out")
  {
    m_fZoom = plMath::Clamp(GetCanvasScale() * (action == "In" ? 1.25f : 0.8f), 0.05f, 8.f);
    RefreshCanvasView();
  }
  else if (action == "Palette")
    ShowTool("Palette");
  else if (action == "Hierarchy")
  {
    ShowTool("Hierarchy");
    m_sInspectorTab = "Design";
  }
  else if (action == "AddBinding")
  {
    m_sInspectorTab = "Bindings";
    OnAddBindingRequested();
  }
  else if (action == "Bindings" || action == "States" || action == "Animations")
    ShowTool(action);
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
    SelectElements(m_DesignSelection);
    SyncHierarchySelection();
    UpdateSelectionUi();
  }
  SyncWorkspaceMode();
  m_pCanvasToolBarView->SetInspection(enabled, false, 1, m_bGameRunning);
}
