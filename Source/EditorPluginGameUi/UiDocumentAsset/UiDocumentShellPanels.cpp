#include <EditorPluginGameUi/EditorPluginGameUiPCH.h>

#include <EditorFramework/EngineShell/AssetDocumentContent.h>
#include <EditorFramework/EngineShell/DocumentFrame.h>
#include <EditorFramework/EngineShell/EngineViewPanel.h>
#include <EditorFramework/EngineShell/WindowContent.h>
#include <EditorPluginGameUi/UiDocumentAsset/UiCanvasViews.h>
#include <EditorPluginGameUi/UiDocumentAsset/UiDocumentAsset.h>
#include <EditorPluginGameUi/UiDocumentAsset/UiDocumentAssetWindow.h>
#include <EditorPluginGameUi/UiDocumentAsset/UiDocumentShellPanels.h>
#include <EditorPluginGameUi/UiDocumentAsset/UiEngineWidgets.h>
#include <EditorUi/Widgets.h>
#include <GuiFoundation/DocumentWindow/DocumentWindow.h>

#include <EditorFramework/EngineShell/QuadViewPanel.h>
#include <EditorPluginGameUi/UiDocumentAsset/UiHierarchyView.h>
#include <EditorPluginGameUi/UiDocumentAsset/UiPaletteView.h>
#include <EditorPluginGameUi/UiDocumentAsset/UiStudioPanel.h>
#include <EditorUi/Surface.h>
#include <Foundation/Strings/TranslationLookup.h>
#include <GuiFoundation/PropertyGrid/EnginePropertyGridWidget.h>
#include <ToolsFoundation/Selection/SelectionManager.h>

namespace
{
  const plRTTI* const s_QuickTypes[] = {plGetStaticRTTI<plUiText>(), plGetStaticRTTI<plUiButton>(), plGetStaticRTTI<plUiImage>(),
    plGetStaticRTTI<plUiPanel>(), plGetStaticRTTI<plUiStackPanel>(), plGetStaticRTTI<plUiToggle>()};
  const char* const s_QuickLabels[] = {"Text", "Button", "Image", "Panel", "Stack", "Toggle"};

  void Block(plUiElement* parent, plRectFloat rect, plColorGammaUB color)
  {
    auto* p = plEditorUi::Panel(parent);
    plGameUiEditor::Place(p, rect);
    p->m_Color = color;
  }

  plUiButton* Tool(plUiElement* parent, plRectFloat rect, plStringView id, plStringView label, bool active = false, plStringView icon = {})
  {
    using namespace plEditorUi;
    auto* b = plGameUiEditor::TextButton(parent, rect, id, label, icon);
    b->m_vCornerRadius = plVec4(5);
    b->m_Color = active ? Selection() : Plate();
    b->m_BorderColor = active ? Accent() : Line();
    b->m_fBorderWidth = 1;
    static_cast<plUiText*>(b->m_Children[0])->m_Color = active ? Accent() : Foreground();
    return b;
  }
}

// Each dock has its own surface. Only the contents change between authoring and inspection,
// so resizing or floating the hierarchy and properties also works in the debugger.
class plUiStudioWorkspace final : public plEditorUiContent
{
public:
  plUiStudioWorkspace(plEditorUiDocumentFrame& frame, plUiDocumentAssetDocumentWindow& window, plStringView id)
    : plEditorUiContent(id)
    , m_Window(&window)
    , m_Id(id)
  {
    if (id == "Canvas")
    {
      m_View = AddChild(plEditorUiQuadViewPanel::CreateViewContent(&window));
      Lend(window.m_pCanvasToolBarView);
      Lend(window.GetHorizontalRuler());
      Lend(window.GetVerticalRuler());
      Lend(window.GetCanvasStatusRow());
      AddInspection(2, plUiStudioPanel::Kind::Timeline);
      window.AttachStudio(&frame);
    }
    else if (id == "Properties")
    {
      auto grid = PL_DEFAULT_NEW(plEditorUiPropertyGrid);
      grid->SetContextWindow(&window);
      grid->FollowSelection(window.GetDocument());
      m_Grid = AddChild(std::move(grid));
      Lend(window.m_pRectTransformView);
      Lend(window.m_pEffectiveStyleView);
      Lend(window.m_pSizeFitView);
      Lend(window.m_pTextFitView);
      AddInspection(1, plUiStudioPanel::Kind::Details);
    }
    else if (id == "Hierarchy")
    {
      Lend(window.m_pHierarchyView);
      AddInspection(0, plUiStudioPanel::Kind::Hierarchy);
    }
    else
    {
      for (auto& panel : window.GetPanels())
        if (panel.m_Desc.m_sId == id)
        {
          m_Tool = panel.m_pContent.Borrow();
          Lend(m_Tool);
          break;
        }
    }
    plDocumentWindow::s_Events.AddEventHandler(plMakeDelegate(&plUiStudioWorkspace::OnWindow, this));
  }

  void AddInspection(plUInt32 index, plUiStudioPanel::Kind kind)
  {
    auto panel = PL_DEFAULT_NEW(plUiStudioPanel, kind);
    panel->m_Command = [this](plStringView command, const plVariant& value) {
      if (m_Window && m_Window->m_bInspect)
        m_Window->Inspect(command, value);
    };
    m_Window->m_InspectionPanels[index] = static_cast<plUiStudioPanel*>(AddChild(std::move(panel)));
  }

  ~plUiStudioWorkspace() override
  {
    plDocumentWindow::s_Events.RemoveEventHandler(plMakeDelegate(&plUiStudioWorkspace::OnWindow, this));
    Detach();
  }

private:
  void Lend(plEditorUiContent* child)
  {
    if (child && child->IsReady())
    {
      AddLentChild(*child);
      m_Lent.PushBack(child);
    }
  }

  void OnWindow(const plDocumentWindowEvent& e)
  {
    if (e.m_Type == plDocumentWindowEvent::WindowClosing && e.m_pWindow == m_Window)
      Detach();
  }

  void Detach()
  {
    if (!m_Window)
      return;
    for (auto* child : m_Lent)
      RemoveChild(child);
    if (m_Id == "Canvas")
      m_Window->AttachStudio(nullptr);
    else if (m_Id == "Hierarchy")
      m_Window->m_InspectionPanels[0] = nullptr;
    else if (m_Id == "Properties")
      m_Window->m_InspectionPanels[1] = nullptr;
    m_Window = nullptr;
  }

  const plDocumentObject* Selected() const
  {
    const auto* obj = m_Window->GetDocument()->GetSelectionManager()->GetCurrentObject();
    return obj && obj->GetType()->IsDerivedFrom<plUiElement>() ? obj : nullptr;
  }

  void OnUiEvent(const plMsgUiEvent& event) override
  {
    if (!m_Window)
      return;
    auto& win = *m_Window;
    const auto id = event.m_sIdentifier.GetView();
    if (id == "Design" || id == "Stop" || id == "Test" || id == "Play")
      return win.StudioAction(id);
    if (win.m_bInspect || win.m_bInteractMode)
      return;

    ++win.m_uiStudioRevision;
    for (plUInt32 i = 0; i < PL_ARRAY_SIZE(s_QuickTypes); ++i)
      if (id == s_QuickLabels[i])
        return win.AddElement(s_QuickTypes[i]);

    auto* selected = Selected();
    if (id == "Fold")
    {
      m_Folded = !m_Folded;
      win.m_pHierarchyView->SetAllExpanded(!m_Folded);
    }
    else if (id == "Visibility" && selected)
      win.ToggleElementFlag(selected, false);
    else if (id == "Lock" && selected)
      win.ToggleElementFlag(selected, true);
    else if (id == "Delete" && selected)
      win.RemoveSelectedElements();
    else if (id == "AddState" && selected)
    {
      win.ShowTool("States");
      win.OnAddStateRequested(selected->GetGuid());
    }
    else if (id == "Tab.Design" || id == "Tab.Bindings" || id == "Tab.States" || id == "Tab.Style" || id == "Tab.SizeFit" || id == "Tab.TextFit")
    {
      plStringView tab = id;
      tab.Shrink(4, 0);
      win.m_sInspectorTab = tab;
      if (tab == "States" || tab == "Bindings")
        win.ShowTool(tab);
    }
    else if (id == "Bindings" || id == "States")
      win.ShowTool(id, true);
    else if (id == "Document")
      win.GetDocument()->GetSelectionManager()->SetSelection(win.GetPropertiesObject());
    else
      win.StudioAction(id);
  }

  bool Active(plStringView id) const
  {
    return m_Window->m_pFrame->GetPanels().IsPanelCurrent(id);
  }

  void OnUiUpdate() override
  {
    if (!m_Window || !m_Window->m_pFrame)
      return;
    const auto size = GetSurface()->GetLogicalSize();
    if (size.x < 1 || size.y < 1)
      return;
    const plUInt32 tools = m_Id == "Properties" ? (Active("Bindings") ? 1 : 0) | (Active("States") ? 2 : 0) : 0;
    if (m_uiRevision == m_Window->m_uiStudioRevision && size == m_Size && tools == m_uiOpenTools)
      return;
    m_uiOpenTools = tools;
    m_uiRevision = m_Window->m_uiStudioRevision;
    m_Size = size;
    Build();
  }

  void Build()
  {
    using namespace plEditorUi;
    auto& win = *m_Window;
    const float w = m_Size.x, h = m_Size.y;
    const plRectFloat full(0, 0, w, h);
    for (plUInt32 i = 0; i < GetChildCount(); ++i)
      SetChildRect(GetChild(i), {0, 0, 0, 0});

    auto* root = Panel();
    root->m_Color = Surface();
    if (m_Id == "Canvas")
      BuildCanvas(root, w, h);
    else if (win.m_bInspect && m_Id == "Hierarchy")
      SetChildRect(win.m_InspectionPanels[0], full);
    else if (win.m_bInspect && m_Id == "Properties")
      SetChildRect(win.m_InspectionPanels[1], full);
    else if (win.m_bInspect || win.m_bInteractMode)
    {
      // A floating or shared panel stays where the user put it, with its editing surface hidden.
      TextAt(root, win.m_bInspect ? "Read only during inspection" : "Testing UI", {10, 6, w - 16, 28}, Muted());
      Tool(root, {10, 40, 135, 28}, "Design", "Back to Design");
    }
    else if (m_Id == "Hierarchy")
      BuildTree(root, w, 0, h);
    else if (m_Id == "Properties")
      BuildInspector(root, 0, 0, w, h);
    else if (m_Tool)
      SetChildRect(m_Tool, full);
    SetDocument(Finish(root));
  }

  void BuildCanvas(plUiPanel* root, float width, float height)
  {
    using namespace plEditorUi;
    auto& win = *m_Window;
    const bool inspect = win.m_bInspect, test = win.m_bInteractMode;
    const float toolbar = test ? 0 : plUiCanvasToolBarView::Height;
    const float trace = inspect ? plMath::Clamp(height * .28f, 116.f, 310.f) : 0;
    const float bar = test ? 38.f : 0.f;
    const float bottom = height - trace - bar;
    if (!test)
      SetChildRect(win.m_pCanvasToolBarView, {0, 0, width, toolbar});
    if (inspect)
      SetChildRect(win.m_InspectionPanels[2], {0, bottom, width, trace});
    else if (test)
    {
      TextAt(root, "TEST UI    /    Input goes to the preview", {12, bottom, width - 146, bar}, Accent());
      Tool(root, {width - 120, bottom + 5, 110, 28}, "Stop", "End test", true, IconPath(Icon::Stop));
    }

    const float ruler = test || inspect ? 0 : plUiRulerView::Thickness;
    const float status = test ? 0 : plUiCanvasStatusRow::GetHeight();
    const float margin = test ? 0 : 12;
    const float y = toolbar + margin;
    const float h = plMath::Max(1.f, bottom - status - y - margin - ruler);
    const float w = plMath::Max(1.f, width - margin * 2 - ruler);
    Block(root, {0, toolbar, width, h + ruler + margin * 2}, Field());
    SetChildRect(win.GetHorizontalRuler(), {margin, y, w + ruler, ruler});
    SetChildRect(win.GetVerticalRuler(), {margin, y + ruler, ruler, h});
    SetChildRect(m_View, {margin + ruler, y + ruler, w, h});
    SetChildRect(win.GetCanvasStatusRow(), {0, bottom - status, width, status});
  }

  void BuildTree(plUiPanel* root, float w, float y, float h)
  {
    using namespace plEditorUi;
    auto& win = *m_Window;
    Tool(root, {8, y + 5, 84, 25}, "Palette", "Insert", false, IconPath(Icon::Add));
    Tool(root, {w - 110, y + 5, 102, 25}, "Fold", m_Folded ? "Expand all" : "Collapse all");
    const float quick = h > 435 ? 177.f : 0;
    SetChildRect(win.m_pHierarchyView, {0, y + 42, w - 1, h - 42 - quick});
    if (!quick)
      return;
    y += h - quick;
    Block(root, {0, y, w, 1}, Line());
    TextAt(root, "Quick insert", {13, y, w - 90, 42}, Foreground(), FontSize + 1);
    Tool(root, {w - 79, y + 7, 69, 27}, "Palette", "See all");
    const float step = (w - 16) / 3;
    for (plUInt32 i = 0; i < PL_ARRAY_SIZE(s_QuickTypes); ++i)
    {
      auto* b = Tool(root, {11 + step * (i % 3), y + 43 + 62 * (i / 3), step - 6, 56}, s_QuickLabels[i], s_QuickLabels[i]);
      auto* label = static_cast<plUiText*>(b->m_Children[0]);
      Fill(label, plVec4(0, 26, 0, 2));
      label->m_HAlign = plUiTextHAlign::Center;
      auto* glyph = SvgImage(b, MonochromeIconPath(plGameUiEditor::TypeIconPath(s_QuickTypes[i])));
      plGameUiEditor::Place(glyph, {(step - 26) / 2, 8, 20, 20});
      glyph->m_Color = Accent();
    }
  }

  void BuildInspector(plUiPanel* root, float x, float y, float w, float h)
  {
    using namespace plEditorUi;
    auto& win = *m_Window;
    auto* selected = Selected();
    auto* current = win.GetDocument()->GetSelectionManager()->GetCurrentObject();
    const auto file = win.GetDocument()->GetDocumentPath().GetFileName();
    plStringBuilder title(file);
    if (current && current->GetType()->FindPropertyByName("Name"))
    {
      const plVariant name = current->GetTypeAccessor().GetValue("Name");
      if (name.IsA<plString>() && !name.Get<plString>().IsEmpty())
        title = name.Get<plString>();
      else
        title = plTranslate(current->GetType()->GetTypeName());
    }
    const auto glyph = selected ? plGameUiEditor::TypeIconPath(selected->GetType()) : plGameUiEditor::IconPath("Palette");
    Block(root, {x + 12, y + 12, 36, 36}, Selection());
    auto* icon = SvgImage(root, MonochromeIconPath(glyph));
    plGameUiEditor::Place(icon, {x + 20, y + 20, 20, 20});
    icon->m_Color = Accent();
    TextAt(root, title, {x + 59, y + 7, w - (selected ? 140 : 68), 24}, Foreground(), FontSize + 2);
    TextAt(root, current ? current->GetType()->GetTypeName() : "UI Document", {x + 59, y + 30, w - 66, 20}, Muted(), FontSize - 1);
    if (selected)
    {
      const bool visible = selected->GetTypeAccessor().GetValue("Visible").ConvertTo<bool>();
      auto* b = Tool(root, {x + w - 75, y + 7, 64, 25}, "Visibility", visible ? "Hide" : "Show");
      b->m_Color = Field();
    }
    const auto& tab = win.m_sInspectorTab;
    const float tw = (w - 24) / 3;
    Tool(root, {x + 8, y + 58, tw, 30}, "Tab.Design", "Design", tab == "Design");
    Tool(root, {x + 12 + tw, y + 58, tw, 30}, "Tab.Bindings", "Bindings", tab == "Bindings");
    Tool(root, {x + 16 + tw * 2, y + 58, tw, 30}, "Tab.States", "States", tab == "States");
    const float half = (w - 24) / 2;
    Tool(root, {x + 8, y + 98, half, 30}, "AddBinding", "Add binding", true, IconPath(Icon::Add));
    Tool(root, {x + 16 + half, y + 98, half, 30}, "Bindings", "Mock data", Active("Bindings"), IconPath(Icon::List));
    const float bottom = y + h - 42;
    Block(root, {x, y + 139, w, 1}, Line());
    Block(root, {x, bottom, w, 1}, Line());
    Tool(root, {x + 8, bottom + 7, tw, 28}, "Tab.Style", "Style", tab == "Style");
    Tool(root, {x + 12 + tw, bottom + 7, tw, 28}, "Tab.SizeFit", "Size fit", tab == "SizeFit");
    Tool(root, {x + 16 + tw * 2, bottom + 7, tw, 28}, "Tab.TextFit", "Text fit", tab == "TextFit");
    y += 140;
    if (tab == "Style" || tab == "SizeFit" || tab == "TextFit")
    {
      const plEditorUiContent* page = win.m_pEffectiveStyleView;
      if (tab == "SizeFit")
        page = win.m_pSizeFitView;
      if (tab == "TextFit")
        page = win.m_pTextFitView;
      SetChildRect(page, {x, y, w, bottom - y});
      return;
    }

    if (tab == "Bindings" || tab == "States")
    {
      const bool bindings = tab == "Bindings";
      TextAt(root, bindings ? "BLACKBOARD BINDINGS" : "WIDGET STATES", {x + 13, y, w - 20, 36}, Muted(), FontSize - 1);
      y += 36;
      plUInt32 rows = 0;
      auto entry = [&](plStringView name, plStringView value) {
        if (y + 80 > bottom)
          return;
        Block(root, {x + 9, y, w - 18, 31}, Field());
        TextAt(root, name, {x + 16, y, w * .44f - 16, 31}, Foreground());
        TextAt(root, value, {x + w * .44f, y, w * .56f - 14, 31}, Accent());
        ++rows;
        y += 35;
      };
      if (selected && bindings)
      {
        plDynamicArray<plString> properties;
        win.GetBindablePropertiesForType(selected->GetType(), properties);
        for (const auto& p : properties)
        {
          const auto v = selected->GetTypeAccessor().GetValue(p);
          if (v.IsA<plString>() && !v.Get<plString>().IsEmpty())
            entry(plTranslate(win.GetBindingPropertyDisplayName(p)), v.Get<plString>());
        }
      }
      else if (selected)
      {
        for (auto* child : selected->GetChildren())
          if (child->GetParentProperty() == "States")
            entry(child->GetTypeAccessor().GetValue("Name").ConvertTo<plString>(), child->GetTypeAccessor().GetValue("Entry").ConvertTo<plString>());
      }
      if (!rows)
      {
        TextAt(root, !selected ? "Select a widget in the hierarchy" : bindings ? "No bindings on this widget" : "No states on this widget",
          {x + 13, y, w - 20, 32}, Muted());
        y += 36;
      }
      if (!bindings && selected)
        Tool(root, {x + 10, y, 106, 28}, "AddState", "Add state", true, IconPath(Icon::Add));
      Tool(root, {x + w - 153, y, 142, 28}, bindings ? "Bindings" : "States", Active(tab) ? "Hide editor" : "Open editor");
      y += 40;
    }
    else if (selected && bottom - y > 255)
    {
      TextAt(root, "LAYOUT", {x + 12, y, 120, 34}, Muted(), FontSize - 1);
      const bool locked = selected->GetTypeAccessor().GetValue("EditorLocked").ConvertTo<bool>();
      Tool(root, {x + w - 86, y + 5, 76, 24}, "Lock", locked ? "Unlock" : "Lock", locked);
      y += 34;
      const float rh = win.m_pRectTransformView->GetHeight();
      SetChildRect(win.m_pRectTransformView, {x, y, w, rh});
      y += rh;
      Block(root, {x, y, w, 1}, Line());
    }
    TextAt(root, "PROPERTIES", {x + 12, y, 120, 34}, Muted(), FontSize - 1);
    if (selected)
    {
      Tool(root, {x + w - 162, y + 5, 84, 24}, "Document", "Document");
      Tool(root, {x + w - 72, y + 5, 62, 24}, "Delete", "Delete");
    }
    y += 35;
    if (bottom > y)
      SetChildRect(m_Grid, {x, y, w, bottom - y});
  }

  plUiDocumentAssetDocumentWindow* m_Window;
  plHybridArray<plEditorUiContent*, 16> m_Lent;
  plEditorUiContent* m_View = nullptr;
  plEditorUiContent* m_Grid = nullptr;
  plEditorUiContent* m_Tool = nullptr;
  plString m_Id;
  plVec2 m_Size = plVec2::MakeZero();
  plUInt32 m_uiRevision = 0;
  plUInt32 m_uiOpenTools = 0;
  bool m_Folded = false;
};

namespace
{
  class StudioProvider final : public plEditorUiDocumentContentProvider
  {
    bool Matches(const plDocument* doc) const override
    {
      return doc->GetDynamicRTTI()->IsDerivedFrom<plUiDocumentAssetDocument>() &&
             plEngineAssetDocumentContentProvider::FindEngineWindow(doc) != nullptr;
    }

    void CreatePanels(plEditorUiDocumentFrame& frame) const override
    {
      auto* window = dynamic_cast<plUiDocumentAssetDocumentWindow*>(frame.GetContextWindow());
      if (!window)
        return;
      using Role = plEditorUiDockRole;
      using Side = plEditorUiDockSide;
      using plEditorUi::Icon;
      auto& docks = frame.GetPanels();
      auto add = [&](const char* id, const char* title, Role role, Icon icon) {
        frame.AddContent({id, title, role}, PL_DEFAULT_NEW(plUiStudioWorkspace, frame, *window, id));
        docks.SetPanelIcon(id, plEditorUi::IconPath(icon));
      };
      add("Canvas", "Canvas", Role::Center, Icon::Grid);
      add("Properties", "Properties", Role::Right, Icon::Properties);
      docks.DockPanel("Properties", "Canvas", Side::Right, .22f);
      add("Hierarchy", "Hierarchy", Role::Left, Icon::Tree);
      docks.DockPanel("Hierarchy", "Canvas", Side::Left, .22f);
      add("Palette", "Insert", Role::Left, Icon::Add);
      docks.DockPanel("Palette", "Hierarchy", Side::Tab);
      docks.ClosePanel("Palette");
      add("Animations", "Animations", Role::Bottom, Icon::AnimationClip);
      docks.DockPanel("Animations", "Canvas", Side::Bottom, .30f);
      add("Bindings", "Mock data", Role::Bottom, Icon::List);
      docks.DockPanel("Bindings", "Animations", Side::Tab);
      add("States", "States", Role::Bottom, Icon::Layers);
      docks.DockPanel("States", "Animations", Side::Tab);
      docks.SetCurrentPanel("Animations");
      docks.SetCurrentPanel("Canvas");
    }
  };

  StudioProvider s_UiDocumentPanelsProvider;

  /// The font window's preview (plUiFontAssetDocumentWindow) goes below its properties.
  void ArrangeFont(plEditorUiDockManager& ref_panels)
  {
    ref_panels.SetPanelIcon("FontPreview", plGameUiEditor::IconPath("Font"));
    ref_panels.DockPanel("FontPreview", "Properties", plEditorUiDockSide::Bottom, 0.45f);
  }
} // namespace

void plUiDocumentShellPanels::Register()
{
  plEditorUiDocumentContentProvider::Register(&s_UiDocumentPanelsProvider);
  plWindowContentProvider::SetDefaultArrangement("UI Font", &ArrangeFont);
}

void plUiDocumentShellPanels::Unregister()
{
  plWindowContentProvider::SetDefaultArrangement("UI Font", nullptr);
  plEditorUiDocumentContentProvider::Unregister(&s_UiDocumentPanelsProvider);
}
