#pragma once

#include <EditorUi/Content.h>
#include <Foundation/Containers/DynamicArray.h>
#include <Foundation/Containers/HashTable.h>
#include <Foundation/Math/Color.h>
#include <Foundation/Strings/String.h>
#include <Foundation/Time/Time.h>
#include <Foundation/Types/ArrayPtr.h>
#include <Foundation/Types/Delegate.h>
#include <Foundation/Types/Uuid.h>

class plEditorUiControlStrip;
class plEditorUiTrackView;
struct plEngineTrackViewEvent;

/// \brief Bottom panel of the UI Document editor: the "lite animation clips" timeline - named keyframe clips with
/// property tracks (element . target) over the document, triggered by events or blackboard entries.
///
/// A clip picker and transport share one track view. Double-clicking a key focuses that track in the same
/// viewport, preserving zoom and selection. Clip settings open in the property grid.
///
/// The panel never writes to the document: edits go out through the delegates, which the window applies through
/// accessor transactions. Edits of several keys at once, and curve drags, arrive between EditsBegin and EditsEnd, so
/// they are one undo step.
class plUiAnimationsPanel : public plEditorUiContent
{
public:
  struct KeyInfo
  {
    plUuid m_Guid;
    float m_fTime = 0.0f;
    float m_fValue = 0.0f;
    plColor m_Color = plColor::White;
    plInt32 m_iEasing = 0;
  };

  struct TrackInfo
  {
    plUuid m_Guid;
    plString m_sElement;
    plInt32 m_iTarget = 0; ///< plUiAnimTarget value
    bool m_bElementFound = true;
    plDynamicArray<KeyInfo> m_Keys; ///< sorted by time
  };

  struct ClipInfo
  {
    plUuid m_Guid;
    plString m_sName;
    float m_fDuration = 0.8f;
    plString m_sPlayOnEvent;
    plString m_sEntry;
    bool m_bValueMode = false;
    plDynamicArray<TrackInfo> m_Tracks;
  };

  plUiAnimationsPanel();
  ~plUiAnimationsPanel();

  /// Rebuilds the panel; keeps the clip/key selection when the guids still exist.
  void SetClips(plArrayPtr<const ClipInfo> clips);
  void SelectClip(const plUuid& clipGuid);
  void SelectTrack(const plUuid& trackGuid);

  ClipInfo* GetSelectedClip();
  const ClipInfo* GetSelectedClip() const;
  float GetPlayhead() const { return m_fPlayhead; }
  void SetPlayhead(float fTime);

  /// Snaps a time to the grid selected in the Snap dropdown (frame / 10 ms / off).
  float SnapTime(float fTime) const;
  bool IsKeySelected(const plUuid& keyGuid) const;
  bool IsTrackSelected(const plUuid& trackGuid) const { return m_SelectedTrack == trackGuid; }

  bool IsCurveMode() const { return m_bCurveMode; }
  plEditorUiTrackView* GetTimeline() const { return m_pTimeline; }
  plEditorUiControlStrip* GetHeader() const { return m_pHeader; }
  plEditorUiControlStrip* GetKeyEditor() const { return m_pBottom; }

  /// \name What the panel asks of the document window, which sets the delegates.
  ///@{
  plDelegate<void()> m_OnAddClipRequested;
  plDelegate<void(const plUuid&)> m_OnRemoveClipRequested;
  plDelegate<void(const plUuid&)> m_OnClipActivated; ///< select the clip object in the property grid
  plDelegate<void(const plUuid&, float)> m_OnClipDurationChanged;

  plDelegate<void(const plUuid&)> m_OnAddTrackRequested; ///< clip
  plDelegate<void(const plUuid&)> m_OnRemoveTrackRequested;

  plDelegate<plUuid(const plUuid&, const KeyInfo&)> m_OnAddKeyRequested; ///< returns the inserted key for selection
  plDelegate<void(const plUuid&)> m_OnRemoveKeyRequested;
  plDelegate<void(const plUuid&, float)> m_OnKeyMoved; ///< key, new time
  plDelegate<void(const KeyInfo&)> m_OnKeyEdited;      ///< the key's new values

  /// The edits until EditsEnd are one undo step; bCommit false undoes them.
  plDelegate<void(plStringView)> m_OnEditsBegin;
  plDelegate<void(bool)> m_OnEditsEnd;

  plDelegate<void(plStringView, float)> m_OnScrubbed; ///< engine preview: evaluate the clip at the time
  plDelegate<void(plStringView)> m_OnPlayRequested;
  plDelegate<void()> m_OnStopRequested; ///< also clears the scrub preview
  ///@}

protected:
  void OnUiUpdate() override;

private:
  // what the delegates are told; nothing for a delegate that is not set
  void AddClipRequested();
  void RemoveClipRequested(const plUuid& clipGuid);
  void ClipActivated(const plUuid& clipGuid);
  void ClipDurationChanged(const plUuid& clipGuid, float fNewDuration);
  void AddTrackRequested(const plUuid& clipGuid);
  void RemoveTrackRequested(const plUuid& trackGuid);
  void InsertKey(plInt32 iLane, float fTime, const double* pValue = nullptr);
  void RemoveKeyRequested(const plUuid& keyGuid);
  void KeyMoved(const plUuid& keyGuid, float fNewTime);
  void KeyEdited(const plUuid& keyGuid, float fTime, float fValue, const plColor& color, plInt32 iEasing);
  void EditsBegin(plStringView sName);
  void EditsEnd(bool bCommit);
  void Scrubbed(plStringView sClipName, float fTime);
  void PlayRequested(plStringView sClipName);
  void StopRequested();

  void PlaceParts();
  void SetCurveMode(bool bCurves);
  void TogglePlayback();
  void PausePlayback();
  void ShowActions();

  struct KeyRef
  {
    plUuid m_KeyGuid;
    plUuid m_TrackGuid;
  };

  void CreateHeader();
  void CreateKeyEditor();
  void OnHeader(plUInt32 uiControl, plInt32 iValue);
  void OnKeyEditor(plUInt32 uiControl, plInt32 iValue);
  void OnTimelineEvent(const plEngineTrackViewEvent& e);
  void OnTimelineMenu(const plEngineTrackViewEvent& e);

  void OnClipSelected(plInt32 iClip);
  void SelectRow(plInt32 iRow);
  void RevealSelectedTrack();
  void SyncKeySelection();

  void RefreshHeader();
  void RefreshTimeline();
  void RefreshKeyEditor();
  void UpdateTimecode();
  void JumpToTime(float fTime);
  void StepToNeighborKey(bool bNext);

  const KeyInfo* FindKey(const plUuid& keyGuid, const TrackInfo** out_pTrack = nullptr) const;
  void GetSelectedKeys(plDynamicArray<KeyRef>& out_keys) const;
  void EmitKeyEdited(plUInt32 uiControl);
  void PickKeyColor();
  void RemoveSelectedTrack();
  void SetSelectedEasing(plInt32 iEasing);

  // the parts are child contents
  plEditorUiControlStrip* m_pHeader = nullptr;
  plEditorUiTrackView* m_pTimeline = nullptr;
  plEditorUiControlStrip* m_pBottom = nullptr;
  plVec2 m_vPlacedSize = plVec2::MakeZero();

  // header controls
  plUInt32 m_uiClips = 0;
  plUInt32 m_uiAddClip = 0;
  plUInt32 m_uiActions = 0;
  plUInt32 m_uiTrack = 0;
  plUInt32 m_uiTrackSpacer = 0;
  plUInt32 m_uiTrackGap = 0;
  plUInt32 m_uiAddTrack = 0;
  plUInt32 m_uiAddKey = 0;
  plUInt32 m_uiKeys = 0;
  plUInt32 m_uiCurves = 0;
  plUInt32 m_uiLoop = 0;
  plUInt32 m_uiDuration = 0;
  plUInt32 m_uiTrigger = 0;
  plUInt32 m_uiClipGap = 0;
  plUInt32 m_uiToStart = 0;
  plUInt32 m_uiPrevKey = 0;
  plUInt32 m_uiPlay = 0;
  plUInt32 m_uiNextKey = 0;
  plUInt32 m_uiToEnd = 0;
  plUInt32 m_uiTime = 0;
  plUInt32 m_uiFrame = 0;
  plUInt32 m_uiSnap = 0;
  plUInt32 m_uiStop = 0;

  // key editor controls
  plUInt32 m_uiKeyTime = 0;
  plUInt32 m_uiKeyValue = 0;
  plUInt32 m_uiKeyColor = 0;
  plUInt32 m_uiKeyEasing = 0;
  plUInt32 m_uiRemoveKey = 0;
  plUInt32 m_uiHint = 0;

  plDynamicArray<ClipInfo> m_Clips;
  plUuid m_SelectedClip;
  plUuid m_SelectedTrack;
  plUuid m_SelectedKey;
  float m_fPlayhead = 0.0f;

  plHashTable<plUInt64, KeyRef> m_Keys; ///< timeline key id -> key
  plDynamicArray<plUInt32> m_Rows;      ///< visible lane -> track index
  bool m_bCurveMode = false;
  bool m_bPlaying = false;
  plTime m_LastTick;
  float m_fLanesHeight = 0.0f;
  float m_fSavedScroll = 0.0f;
};
