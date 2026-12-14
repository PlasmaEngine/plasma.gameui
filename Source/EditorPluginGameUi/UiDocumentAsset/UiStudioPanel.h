#pragma once

#include <EditorUi/Content.h>
#include <EditorUi/SearchField.h>
#include <EditorUi/Tree.h>
#include <Foundation/Types/Variant.h>

/// Runtime panels have no document, object accessor or input bridge to the game.
class plUiStudioPanel final : public plEditorUiContent, private plEditorUiTreeAdapter
{
public:
  enum class Kind { Hierarchy, Details, Timeline };
  explicit plUiStudioPanel(Kind kind);
  void SetFrame(const plVariant& frame);
  plDelegate<void(plStringView, const plVariant&)> m_Command;

private:
  void OnUiUpdate() override;
  void OnUiEvent(const plMsgUiEvent& event) override;
  void GetChildren(plUInt64 parent, plDynamicArray<plUInt64>& out_children) const override;
  plUInt64 GetParent(plUInt64 id) const override;
  void GetRow(plUInt64 id, plEditorUiTreeRow& out_row) const override;
  void UpdateTree();
  void BuildTimeline(plUiPanel* root);
  void BuildDetails(plUiPanel* root);

  struct Item
  {
    plUInt64 m_uiParent = 0;
    plDynamicArray<plUInt64> m_Children;
    plString m_Label, m_State;
  };
  Kind m_Kind;
  plVariant m_Frame;
  plHashTable<plUInt64, Item> m_Items;
  plUniquePtr<plEditorUiSearchField> m_Search;
  plUniquePtr<plEditorUiTree> m_Tree;
  plVec2 m_Size = plVec2::MakeZero();
  bool m_bDirty = true;
  bool m_bSync = false;
  plUInt32 m_uiTab = 0;
};
