#include <EditorPluginGameUi/EditorPluginGameUiPCH.h>

#include <EditorPluginGameUi/UiDocumentAsset/UiAnimationsPanel.h>
#include <EditorUi/Surface.h>
#include <EditorUi/Widgets.h>
#include <Foundation/Algorithm/HashingUtils.h>
#include <Foundation/Math/ColorScheme.h>
#include <Foundation/Math/Math.h>
#include <Foundation/Strings/StringBuilder.h>
#include <Foundation/Strings/TranslationLookup.h>
#include <Foundation/Utilities/ConversionUtils.h>
#include <GameUiPlugin/Elements/UiAnimationClip.h>
#include <GuiFoundation/EngineUi/EngineColorDialog.h>
#include <GuiFoundation/EngineUi/EngineTrackView.h>
#include <GuiFoundation/EngineUi/EngineUiControlStrip.h>

namespace
{
  constexpr float s_fRowHeight = 30.0f;

  const float s_SnapSteps[] = {1.0f / 30.0f, 0.01f, 0.0f};

  plColorGammaUB GetTargetColor(plInt32 iTarget)
  {
    // widget-kind palette from Documentation/GameUI
    switch (iTarget)
    {
      case plUiAnimTarget::OffsetX:
      case plUiAnimTarget::OffsetY:
        return plColorGammaUB(0x33, 0x9A, 0xF0); // blue: placement
      case plUiAnimTarget::Width:
      case plUiAnimTarget::Height:
        return plColorGammaUB(0x22, 0xB8, 0xCF); // cyan: size
      case plUiAnimTarget::Opacity:
        return plColorGammaUB(0x94, 0xD8, 0x2D); // lime: visibility
      case plUiAnimTarget::Scale:
        return plColorGammaUB(0xFC, 0xC4, 0x19); // yellow: scale
      case plUiAnimTarget::Rotation:
        return plColorGammaUB(0xE6, 0x49, 0x80); // pink: rotation
      case plUiAnimTarget::Fill:
        return plColorGammaUB(0xFF, 0x92, 0x2B); // orange: controls
      case plUiAnimTarget::Tint:
      default:
        return plColorGammaUB(0x84, 0x5E, 0xF7); // violet: color
    }
  }

  const char* GetTargetName(plInt32 iTarget)
  {
    switch (iTarget)
    {
      case plUiAnimTarget::OffsetX:
        return "Offset.X";
      case plUiAnimTarget::OffsetY:
        return "Offset.Y";
      case plUiAnimTarget::Opacity:
        return "Opacity";
      case plUiAnimTarget::Scale:
        return "Scale";
      case plUiAnimTarget::Width:
        return "Width";
      case plUiAnimTarget::Height:
        return "Height";
      case plUiAnimTarget::Rotation:
        return "Rotation";
      case plUiAnimTarget::Fill:
        return "Fill";
      case plUiAnimTarget::Tint:
      default:
        return "Tint";
    }
  }

  // The same outgoing easing drives the track view, tint samples and new keys.
  using Easing = double (*)(double);
  Easing GetEasing(plInt32 iEasing)
  {
    switch (iEasing)
    {
      case plUiAnimEasing::EaseIn:
        return [](double t)
        { return t * t; };
      case plUiAnimEasing::EaseOut:
        return [](double t)
        { return 1.0 - (1.0 - t) * (1.0 - t); };
      case plUiAnimEasing::EaseInOut:
        return [](double t)
        { return t < 0.5 ? 2.0 * t * t : 1.0 - 2.0 * (1.0 - t) * (1.0 - t); };
      default:
        return [](double t)
        { return t; };
    }
  }

  plString TrackLabel(const plUiAnimationsPanel::TrackInfo& track)
  {
    plStringBuilder s;
    s.SetFormat("{} . {}", track.m_sElement.IsEmpty() ? "?" : track.m_sElement.GetData(), GetTargetName(track.m_iTarget));
    return s;
  }

  void AddTintRamp(const plUiAnimationsPanel::TrackInfo& track, plEngineTrackLane& lane, bool bExpanded, double fDuration)
  {
    if (bExpanded)
    {
      lane.m_fGradientHeight = 24.0f;
      for (plUInt32 c = 0; c < 3; ++c)
        lane.m_Curves.ExpandAndGetRef().m_Color = plEditorUi::Axis(c);
    }

    auto addStop = [&](double time, const plColor& color)
    {
      lane.m_Gradient.PushBack({time, plColorGammaUB(color)});
      if (bExpanded)
      {
        lane.m_Curves[0].m_Points.PushBack(plVec2d(time, plMath::Saturate(color.r)));
        lane.m_Curves[1].m_Points.PushBack(plVec2d(time, plMath::Saturate(color.g)));
        lane.m_Curves[2].m_Points.PushBack(plVec2d(time, plMath::Saturate(color.b)));
      }
    };

    if (track.m_Keys.IsEmpty())
      return;

    const auto& first = track.m_Keys[0];
    addStop(0.0, first.m_Color);
    if (first.m_fTime > 0.0f)
      addStop(first.m_fTime, first.m_Color);
    for (plUInt32 i = 1; i < track.m_Keys.GetCount(); ++i)
    {
      const auto& a = track.m_Keys[i - 1];
      const auto& b = track.m_Keys[i];
      const auto ease = GetEasing(a.m_iEasing);
      for (plUInt32 s = 1; s <= 16; ++s)
      {
        const float t = s / 16.0f;
        addStop(plMath::Lerp(a.m_fTime, b.m_fTime, t), plMath::Lerp(a.m_Color, b.m_Color, static_cast<float>(ease(t))));
      }
    }
    if (track.m_Keys.PeekBack().m_fTime < fDuration)
      addStop(fDuration, track.m_Keys.PeekBack().m_Color);
  }

  plUInt64 IdOf(const plUuid& guid)
  {
    return plHashingUtils::xxHash64(&guid, sizeof(plUuid)) | 1;
  }

  /// "mm:ss.cc"
  plString FormatTime(float fSeconds)
  {
    const plUInt32 uiCentis = static_cast<plUInt32>(plMath::Round(plMath::Max(fSeconds, 0.0f) * 100.0f));
    plStringBuilder s;
    s.SetFormat("{}:{}.{}", plArgU(uiCentis / 6000, 2, true), plArgU((uiCentis / 100) % 60, 2, true), plArgU(uiCentis % 100, 2, true));
    return s;
  }

  // menu ids of the timeline's menus
  enum MenuId : plUInt32
  {
    EaseLinear = 1,
    EaseIn,
    EaseOut,
    EaseInOut,
    RemoveKeys,
    AddKeyHere,
    SelectAll,
  };
} // namespace

//////////////////////////////////////////////////////////////////////////
// plUiAnimationsPanel

plUiAnimationsPanel::plUiAnimationsPanel()
  : plEditorUiContent("GameUi.Animations")
{
  CreateHeader();

  m_pTimeline = static_cast<plEditorUiTrackView*>(AddChild(plUniquePtr<plEditorUiContent>(PL_DEFAULT_NEW(plEditorUiTrackView, "GameUi.Timeline"))));
  m_pTimeline->SetHeaderWidth(180.0f);
  m_pTimeline->SetPersistKey("GameUi/Animations/TimeUnit");
  m_pTimeline->SetEmptyText(plTranslate("GameUi.Animations.NoClip"));
  m_pTimeline->SetSnapStep(s_SnapSteps[0]);
  m_pTimeline->m_Events.AddEventHandler(plMakeDelegate(&plUiAnimationsPanel::OnTimelineEvent, this));

  CreateKeyEditor();
  RefreshHeader();
  RefreshKeyEditor();
}

plUiAnimationsPanel::~plUiAnimationsPanel()
{
  m_pTimeline->m_Events.RemoveEventHandler(plMakeDelegate(&plUiAnimationsPanel::OnTimelineEvent, this));
}

void plUiAnimationsPanel::OnUiUpdate()
{
  if (!IsReady())
    return;

  if (m_bPlaying)
  {
    const plTime now = plTime::Now();
    const float fDelta = static_cast<float>((now - m_LastTick).GetSeconds());
    m_LastTick = now;
    if (const ClipInfo* pClip = GetSelectedClip())
    {
      float fNext = m_fPlayhead + fDelta;
      if (fNext >= pClip->m_fDuration)
      {
        if (m_pHeader->IsChecked(m_uiLoop) && pClip->m_fDuration > 0.0f)
          fNext = plMath::Mod(fNext, pClip->m_fDuration);
        else
          PausePlayback();
      }
      SetPlayhead(fNext);
      Scrubbed(pClip->m_sName, m_fPlayhead);
    }
    else
      PausePlayback();
  }

  const plVec2 vSize = GetSurface()->GetLogicalSize();
  if (vSize == m_vPlacedSize)
    return;

  if (vSize.x != m_vPlacedSize.x)
    m_pTimeline->RequestFrameAll();
  m_vPlacedSize = vSize;

  plUiPanel* pRoot = plEditorUi::Panel();
  pRoot->m_Color = plEditorUi::Surface();
  SetDocument(plEditorUi::Finish(pRoot));

  PlaceParts();
}

void plUiAnimationsPanel::PlaceParts()
{
  const plVec2 vSize = m_vPlacedSize;
  const float fHeader = m_pHeader->GetHeight();
  const float fKeys = m_pBottom->GetHeight();
  const float fTimeline = plMath::Max(vSize.y - fHeader - fKeys, 0.0f);
  m_fLanesHeight = plMath::Max(1.0f, fTimeline - plEditorUiTimeRuler::Height);
  SetChildRect(m_pHeader, plRectFloat(0, 0, vSize.x, fHeader));
  SetChildRect(m_pTimeline, plRectFloat(0, fHeader, vSize.x, fTimeline));
  SetChildRect(m_pBottom, plRectFloat(0, fHeader + fTimeline, vSize.x, fKeys));

  m_pTimeline->SetHeaderWidth(plMath::Clamp(vSize.x * 0.26f, 112.0f, 240.0f));
  // Keep the two view names in place. Collapse secondary actions first as the dock narrows.
  const bool bLabels = vSize.x >= 560.0f;
  const bool bWide = vSize.x >= 900.0f;
  const bool bExtraSpace = vSize.x >= 1160.0f;
  m_pHeader->SetVisible(m_uiDuration, bLabels);
  m_pHeader->SetVisible(m_uiTrigger, bWide);
  m_pHeader->SetVisible(m_uiTrackSpacer, bWide);
  m_pHeader->SetVisible(m_uiClipGap, bExtraSpace);
  m_pHeader->SetVisible(m_uiTrackGap, bExtraSpace);
  m_pHeader->SetVisible(m_uiFrame, vSize.x >= 680.0f);
  m_pHeader->SetVisible(m_uiToStart, bLabels);
  m_pHeader->SetVisible(m_uiToEnd, bLabels);
  m_pHeader->SetVisible(m_uiPrevKey, vSize.x >= 350.0f);
  m_pHeader->SetVisible(m_uiNextKey, vSize.x >= 350.0f);
  m_pHeader->SetVisible(m_uiLoop, vSize.x >= 400.0f);
  m_pHeader->SetVisible(m_uiSnap, vSize.x >= 680.0f);
  m_pHeader->SetVisible(m_uiAddTrack, vSize.x >= 350.0f);
  m_pHeader->SetVisible(m_uiAddKey, vSize.x >= 350.0f);
  m_pHeader->SetText(m_uiAddTrack, bLabels ? plTranslate("GameUi.Animations.AddTrack") : "");
  m_pHeader->SetText(m_uiAddKey, bLabels ? plTranslate("GameUi.Animations.AddKeyLabel") : "");
  m_pHeader->SetLead(m_uiClips, bLabels ? plTranslate("GameUi.Animations.ClipLabel") : "");
  m_pHeader->SetLead(m_uiTrack, bLabels ? plTranslate("GameUi.Animations.TrackLabel") : "");
  m_pBottom->SetVisible(m_uiHint, vSize.x >= 400.0f);
  UpdateTimecode();
  RefreshTimeline();
}

void plUiAnimationsPanel::CreateHeader()
{
  using plEditorUi::Icon;
  m_pHeader = static_cast<plEditorUiControlStrip*>(AddChild(plUniquePtr<plEditorUiContent>(PL_DEFAULT_NEW(plEditorUiControlStrip))));

  // Clip and playback. Keep the clock a fixed width so the transport never shifts.
  m_uiClips = m_pHeader->AddDropdown({}, -1, plTranslate("GameUi.Panel.Animations"));
  m_uiAddClip = m_pHeader->AddIconButton(Icon::Add, plTranslate("GameUi.Animations.AddClip"));
  m_uiActions = m_pHeader->AddIconButton(Icon::More, plTranslate("GameUi.Animations.Settings"));
  m_uiDuration = m_pHeader->AddNumberField("", "s", "", plTranslate("GameUi.Animations.DlgDuration"), 74.0f);
  m_uiTrigger = m_pHeader->AddLabel("");
  m_uiClipGap = m_pHeader->AddSpacer();
  m_pHeader->AddSeparator();
  m_uiToStart = m_pHeader->AddIconButton(Icon::ToStart, plTranslate("GameUi.Animations.JumpStartTooltip"));
  m_uiPrevKey = m_pHeader->AddIconButton(Icon::StepBack, plTranslate("GameUi.Animations.PrevKeyTooltip"));
  m_uiPlay = m_pHeader->AddIconButton(Icon::Play, plTranslate("GameUi.Animations.PlayPause"));
  m_pHeader->SetColor(m_uiPlay, plEditorUi::Axis(1));
  m_uiNextKey = m_pHeader->AddIconButton(Icon::StepForward, plTranslate("GameUi.Animations.NextKeyTooltip"));
  m_uiToEnd = m_pHeader->AddIconButton(Icon::ToEnd, plTranslate("GameUi.Animations.JumpEndTooltip"));

  m_uiStop = m_pHeader->AddIconButton(Icon::Stop, plTranslate("GameUi.Animations.Stop"));
  m_uiLoop = m_pHeader->AddIconButton(Icon::Repeat, plTranslate("GameUi.Animations.Loop"), true);
  m_uiTime = m_pHeader->AddCodeWell("", plEditorUi::Accent(), 80.0f);
  m_uiFrame = m_pHeader->AddCodeLabel("", 66.0f);

  // View and track editing, immediately above the lanes.
  m_pHeader->NextRow();
  m_uiKeys = m_pHeader->AddIconTextButton(Icon::Sequence, plTranslate("GameUi.Animations.KeysLabel"), plTranslate("GameUi.Animations.Keys"), true);
  m_uiCurves = m_pHeader->AddIconTextButton(Icon::Curve, plTranslate("GameUi.Animations.CurvesLabel"), plTranslate("GameUi.Animations.Curves"), true);
  m_pHeader->AddSeparator();
  m_uiTrack = m_pHeader->AddDropdown({}, -1, plTranslate("GameUi.Animations.CurveEditorHint"));
  m_uiAddTrack = m_pHeader->AddIconTextButton(Icon::Add, "", plTranslate("GameUi.Animations.AddTrack"));
  m_uiAddKey = m_pHeader->AddIconTextButton(Icon::Key, "", plTranslate("GameUi.Animations.AddKey"));
  m_uiTrackSpacer = m_pHeader->AddSpacer();
  m_uiTrackGap = m_pHeader->AddSpacer();

  plHybridArray<plString, 3> snaps;
  snaps.PushBack(plTranslate("GameUi.Animations.SnapFrame"));
  snaps.PushBack(plTranslate("GameUi.Animations.SnapTenMs"));
  snaps.PushBack(plTranslate("GameUi.Animations.SnapOff"));
  m_uiSnap = m_pHeader->AddDropdown(snaps, 0, plTranslate("GameUi.Animations.SnapTooltip"), 110.0f);
  m_pHeader->SetLead(m_uiSnap, plTranslate("GameUi.Animations.Snap"));

  m_pHeader->m_OnChanged = [this](plUInt32 uiControl, plInt32 iValue)
  { OnHeader(uiControl, iValue); };
}

void plUiAnimationsPanel::CreateKeyEditor()
{
  using plEditorUi::Icon;

  m_pBottom = static_cast<plEditorUiControlStrip*>(AddChild(plUniquePtr<plEditorUiContent>(PL_DEFAULT_NEW(plEditorUiControlStrip))));
  m_uiKeyTime = m_pBottom->AddNumberField("T", "s", "", plTranslate("GameUi.Animations.KeyTime"), 74.0f);
  m_uiKeyValue = m_pBottom->AddNumberField("V", "", "", plTranslate("GameUi.Animations.KeyValue"), 76.0f);
  m_uiKeyColor = m_pBottom->AddSwatch(plColorGammaUB(255, 255, 255), plTranslate("GameUi.Animations.KeyColorTooltip"), 76.0f);

  plHybridArray<plString, 4> easings;
  easings.PushBack(plTranslate("plUiAnimEasing::Linear"));
  easings.PushBack(plTranslate("plUiAnimEasing::EaseIn"));
  easings.PushBack(plTranslate("plUiAnimEasing::EaseOut"));
  easings.PushBack(plTranslate("plUiAnimEasing::EaseInOut"));
  m_uiKeyEasing = m_pBottom->AddDropdown(easings, 0, {}, 110.0f);
  m_uiRemoveKey = m_pBottom->AddIconButton(Icon::Clear, plTranslate("GameUi.Animations.RemoveKey"));
  m_uiHint = m_pBottom->AddHint(plTranslate("GameUi.Animations.Hint"));

  m_pBottom->m_OnChanged = [this](plUInt32 uiControl, plInt32 iValue)
  { OnKeyEditor(uiControl, iValue); };
}

//////////////////////////////////////////////////////////////////////////
// Clips

void plUiAnimationsPanel::SetClips(plArrayPtr<const ClipInfo> clips)
{
  const ClipInfo* pPrevious = GetSelectedClip();
  const float fPreviousDuration = pPrevious ? pPrevious->m_fDuration : 0.0f;
  m_Clips.Clear();
  m_Clips.PushBackRange(clips);

  if (!GetSelectedClip())
  {
    if (m_SelectedClip.IsValid())
      StopRequested();
    PausePlayback();
    m_SelectedClip = m_Clips.IsEmpty() ? plUuid() : m_Clips[0].m_Guid;
    m_SelectedTrack = plUuid();
    m_SelectedKey = plUuid();
    m_bCurveMode = false;
    m_fPlayhead = 0.0f;
    m_pTimeline->ClearSelection();
    m_pTimeline->RequestFrameAll();
  }
  if (const ClipInfo* pClip = GetSelectedClip())
  {
    if (fPreviousDuration != pClip->m_fDuration)
      m_pTimeline->RequestFrameAll();
    bool bFound = false;
    for (const auto& track : pClip->m_Tracks)
      bFound |= track.m_Guid == m_SelectedTrack;
    if (!bFound)
    {
      m_SelectedTrack = pClip->m_Tracks.IsEmpty() ? plUuid() : pClip->m_Tracks[0].m_Guid;
      m_bCurveMode = false;
    }
    if (FindKey(m_SelectedKey) == nullptr)
      m_SelectedKey = plUuid();
  }

  SetPlayhead(m_fPlayhead);
  RefreshHeader();
  RefreshTimeline();
  RefreshKeyEditor();
}

plUiAnimationsPanel::ClipInfo* plUiAnimationsPanel::GetSelectedClip()
{
  for (ClipInfo& clip : m_Clips)
  {
    if (clip.m_Guid == m_SelectedClip)
      return &clip;
  }

  return nullptr;
}

const plUiAnimationsPanel::ClipInfo* plUiAnimationsPanel::GetSelectedClip() const
{
  for (const ClipInfo& clip : m_Clips)
  {
    if (clip.m_Guid == m_SelectedClip)
      return &clip;
  }

  return nullptr;
}

void plUiAnimationsPanel::SelectClip(const plUuid& clipGuid)
{
  for (plUInt32 i = 0; i < m_Clips.GetCount(); ++i)
  {
    if (m_Clips[i].m_Guid == clipGuid)
    {
      OnClipSelected(i);
      return;
    }
  }
}

void plUiAnimationsPanel::SelectTrack(const plUuid& trackGuid)
{
  if (const ClipInfo* pClip = GetSelectedClip())
  {
    for (plUInt32 i = 0; i < pClip->m_Tracks.GetCount(); ++i)
    {
      if (pClip->m_Tracks[i].m_Guid == trackGuid)
      {
        SelectRow(i);
        return;
      }
    }
  }
}

void plUiAnimationsPanel::OnClipSelected(plInt32 iClip)
{
  const plUuid clip = iClip >= 0 && iClip < static_cast<plInt32>(m_Clips.GetCount()) ? m_Clips[iClip].m_Guid : plUuid();
  if (clip == m_SelectedClip)
    return;

  PausePlayback();
  m_SelectedClip = clip;
  const ClipInfo* pClip = GetSelectedClip();
  m_SelectedTrack = pClip && !pClip->m_Tracks.IsEmpty() ? pClip->m_Tracks[0].m_Guid : plUuid();
  m_SelectedKey = plUuid();
  m_bCurveMode = false;
  m_fPlayhead = 0.0f;
  m_pTimeline->ClearSelection();
  m_pTimeline->SetVerticalOffset(0.0f);
  m_pTimeline->RequestFrameAll();
  RefreshHeader();
  RefreshTimeline();
  RefreshKeyEditor();
  StopRequested();
}

void plUiAnimationsPanel::RefreshHeader()
{
  const ClipInfo* pClip = GetSelectedClip();
  plDynamicArray<plString> clips, tracks;
  plInt32 iClip = -1, iTrack = -1;
  for (const auto& clip : m_Clips)
  {
    if (clip.m_Guid == m_SelectedClip)
      iClip = static_cast<plInt32>(clips.GetCount());
    clips.PushBack(clip.m_sName.IsEmpty() ? "?" : clip.m_sName.GetData());
  }
  if (pClip)
  {
    for (const auto& track : pClip->m_Tracks)
    {
      if (track.m_Guid == m_SelectedTrack)
        iTrack = static_cast<plInt32>(tracks.GetCount());
      tracks.PushBack(TrackLabel(track));
    }
  }
  m_pHeader->SetChoices(m_uiClips, clips, iClip);
  m_pHeader->SetChoices(m_uiTrack, tracks, iTrack);
  for (plUInt32 id : {m_uiClips, m_uiDuration, m_uiAddTrack, m_uiToStart, m_uiPrevKey, m_uiPlay, m_uiNextKey, m_uiToEnd})
    m_pHeader->SetEnabled(id, pClip != nullptr);
  for (plUInt32 id : {m_uiTrack, m_uiAddKey, m_uiCurves})
    m_pHeader->SetEnabled(id, iTrack >= 0);
  m_pHeader->SetChecked(m_uiKeys, !m_bCurveMode);
  m_pHeader->SetChecked(m_uiCurves, m_bCurveMode);
  m_pBottom->SetText(m_uiHint, plTranslate(m_bCurveMode ? "GameUi.Animations.CurveHint" : "GameUi.Animations.Hint"));

  if (!pClip)
  {
    m_pHeader->SetText(m_uiDuration, "");
    m_pHeader->SetText(m_uiTrigger, plTranslate("GameUi.Animations.NoClip"));
    UpdateTimecode();
    return;
  }

  plStringBuilder s;
  s.SetFormat("{}", plArgF(pClip->m_fDuration, 2));
  m_pHeader->SetText(m_uiDuration, s);

  s.Clear();
  if (!pClip->m_sPlayOnEvent.IsEmpty())
    s.AppendFormat("{} {}", plTranslate("GameUi.Animations.PlaysOn"), pClip->m_sPlayOnEvent);

  if (!pClip->m_sEntry.IsEmpty())
    s.AppendFormat("{}{} {} ({})", s.IsEmpty() ? "" : " - ", plTranslate("GameUi.Animations.DrivenBy"), pClip->m_sEntry, plTranslate(pClip->m_bValueMode ? "GameUi.Animations.ModeValue" : "GameUi.Animations.ModeTrigger"));

  if (s.IsEmpty())
    s = plTranslate("GameUi.Animations.NoTriggerHint");

  m_pHeader->SetText(m_uiTrigger, s);
  UpdateTimecode();
}

void plUiAnimationsPanel::OnHeader(plUInt32 uiControl, plInt32 iValue)
{
  const ClipInfo* pClip = GetSelectedClip();

  if (uiControl == m_uiAddClip)
    AddClipRequested();
  else if (uiControl == m_uiClips)
    OnClipSelected(iValue);
  else if (uiControl == m_uiActions)
    ShowActions();
  else if (uiControl == m_uiSnap)
    m_pTimeline->SetSnapStep(s_SnapSteps[plMath::Clamp(iValue, 0, 2)]);
  else if (uiControl == m_uiStop)
  {
    PausePlayback();
    SetPlayhead(0.0f);
    StopRequested();
  }
  else if (uiControl == m_uiKeys || uiControl == m_uiCurves)
    SetCurveMode(uiControl == m_uiCurves);
  else if (!pClip)
    return;
  else if (uiControl == m_uiAddTrack)
    AddTrackRequested(pClip->m_Guid);
  else if (uiControl == m_uiTrack)
    SelectRow(iValue);
  else if (uiControl == m_uiAddKey)
  {
    for (plUInt32 i = 0; i < m_Rows.GetCount(); ++i)
    {
      if (pClip->m_Tracks[m_Rows[i]].m_Guid == m_SelectedTrack)
      {
        InsertKey(i, SnapTime(m_fPlayhead));
        break;
      }
    }
  }
  else if (uiControl == m_uiDuration)
  {
    double fDuration = 0.0;
    if (plConversionUtils::StringToFloat(m_pHeader->GetText(m_uiDuration), fDuration).Succeeded() && plMath::Abs(static_cast<float>(fDuration) - pClip->m_fDuration) > 0.001f)
      ClipDurationChanged(pClip->m_Guid, plMath::Clamp(static_cast<float>(fDuration), 0.01f, 3600.0f));
    else
      RefreshHeader();
  }
  else if (uiControl == m_uiToStart)
    JumpToTime(0.0f);
  else if (uiControl == m_uiPrevKey)
    StepToNeighborKey(false);
  else if (uiControl == m_uiPlay)
    TogglePlayback();
  else if (uiControl == m_uiNextKey)
    StepToNeighborKey(true);
  else if (uiControl == m_uiToEnd)
    JumpToTime(pClip->m_fDuration);
}

//////////////////////////////////////////////////////////////////////////
// Playhead

void plUiAnimationsPanel::SetPlayhead(float fTime)
{
  const ClipInfo* pClip = GetSelectedClip();
  const float fDuration = pClip != nullptr ? plMath::Max(pClip->m_fDuration, 0.0001f) : 1.0f;
  m_fPlayhead = plMath::Clamp(fTime, 0.0f, fDuration);

  m_pTimeline->SetPlayhead(m_fPlayhead);
  UpdateTimecode();
}

float plUiAnimationsPanel::SnapTime(float fTime) const
{
  return static_cast<float>(m_pTimeline->Snap(fTime));
}

void plUiAnimationsPanel::UpdateTimecode()
{
  m_pHeader->SetText(m_uiTime, FormatTime(m_fPlayhead));
  if (m_pHeader->IsVisible(m_uiFrame))
  {
    plStringBuilder frame;
    frame.SetFormat("f {}", static_cast<int>(plMath::Round(m_fPlayhead * 30.0f)));
    m_pHeader->SetText(m_uiFrame, frame);
  }
}

void plUiAnimationsPanel::TogglePlayback()
{
  const ClipInfo* pClip = GetSelectedClip();
  if (!pClip || m_bPlaying)
  {
    PausePlayback();
    return;
  }
  if (m_fPlayhead >= pClip->m_fDuration)
    SetPlayhead(0.0f);
  m_bPlaying = true;
  m_LastTick = plTime::Now();
  m_pHeader->SetIcon(m_uiPlay, plEditorUi::Icon::Pause);
}

void plUiAnimationsPanel::PausePlayback()
{
  m_bPlaying = false;
  m_pHeader->SetIcon(m_uiPlay, plEditorUi::Icon::Play);
}

void plUiAnimationsPanel::JumpToTime(float fTime)
{
  const ClipInfo* pClip = GetSelectedClip();
  if (pClip == nullptr)
    return;

  PausePlayback();
  SetPlayhead(fTime);
  Scrubbed(pClip->m_sName, m_fPlayhead);
}

void plUiAnimationsPanel::StepToNeighborKey(bool bNext)
{
  const ClipInfo* pClip = GetSelectedClip();
  if (pClip == nullptr)
    return;

  constexpr float fEpsilon = 0.0005f;
  float fBest = bNext ? pClip->m_fDuration : 0.0f;
  bool bFound = false;

  for (const TrackInfo& track : pClip->m_Tracks)
  {
    for (const KeyInfo& key : track.m_Keys)
    {
      if (bNext && key.m_fTime > m_fPlayhead + fEpsilon && (!bFound || key.m_fTime < fBest))
      {
        fBest = key.m_fTime;
        bFound = true;
      }
      else if (!bNext && key.m_fTime < m_fPlayhead - fEpsilon && (!bFound || key.m_fTime > fBest))
      {
        fBest = key.m_fTime;
        bFound = true;
      }
    }
  }

  // no neighbor key: fall to the clip bounds
  JumpToTime(bFound ? fBest : (bNext ? pClip->m_fDuration : 0.0f));
}

//////////////////////////////////////////////////////////////////////////
// Timeline

void plUiAnimationsPanel::RefreshTimeline()
{
  const ClipInfo* pClip = GetSelectedClip();
  m_Rows.Clear();
  m_Keys.Clear();
  plEngineTrackContent content;
  content.m_uiFramesPerSecond = 30;
  content.m_fDuration = pClip ? plMath::Max(pClip->m_fDuration, 0.0001f) : 1.0;
  m_pTimeline->SetEmptyText(plTranslate(pClip ? "GameUi.Animations.NoTracks" : "GameUi.Animations.NoClip"));

  for (plUInt32 i = 0; pClip && i < pClip->m_Tracks.GetCount(); ++i)
  {
    const auto& track = pClip->m_Tracks[i];
    const bool bSelected = track.m_Guid == m_SelectedTrack;
    if (m_bCurveMode && !bSelected)
      continue;

    const plUInt32 uiLane = m_Rows.GetCount();
    m_Rows.PushBack(i);
    auto& lane = content.m_Lanes.ExpandAndGetRef();
    lane.m_sLabel = GetTargetName(track.m_iTarget);
    lane.m_sSubLabel = track.m_sElement;
    lane.m_bHighlighted = bSelected;
    lane.m_bAddButton = m_vPlacedSize.x >= 540.0f;
    lane.m_fHeight = m_bCurveMode ? m_fLanesHeight : s_fRowHeight;
    const auto color = GetTargetColor(track.m_iTarget);
    lane.m_Swatches.PushBack(color);
    if (!track.m_bElementFound)
      lane.m_LabelColor = plEditorUi::Warning();

    const bool bTint = track.m_iTarget == plUiAnimTarget::Tint;
    if (bTint)
      AddTintRamp(track, lane, m_bCurveMode, content.m_fDuration);
    else
    {
      lane.m_bCurve = true;
      lane.m_bCompactCurve = !m_bCurveMode;
      lane.m_CurveColors.PushBack(color);
      double fMin = track.m_Keys.IsEmpty() ? 0.0 : track.m_Keys[0].m_fValue;
      double fMax = fMin;
      for (const KeyInfo& key : track.m_Keys)
      {
        fMin = plMath::Min(fMin, static_cast<double>(key.m_fValue));
        fMax = plMath::Max(fMax, static_cast<double>(key.m_fValue));
      }
      const double fMargin = fMin == fMax ? plMath::Max(1.0, plMath::Abs(fMin) * 0.12) : (fMax - fMin) * (m_bCurveMode ? 0.15 : 0.02);
      lane.m_fValueMin = fMin - fMargin;
      lane.m_fValueMax = fMax + fMargin;
    }

    for (const KeyInfo& key : track.m_Keys)
    {
      auto& item = content.m_Keys.ExpandAndGetRef();
      item.m_uiId = IdOf(key.m_Guid);
      item.m_uiLane = uiLane;
      item.m_fTime = key.m_fTime;
      item.m_fValue = key.m_fValue;
      item.m_Easing = GetEasing(key.m_iEasing);
      item.m_bSwatch = bTint;
      item.m_Color = bTint ? plColorGammaUB(key.m_Color) : color;
      m_Keys.Insert(item.m_uiId, KeyRef{key.m_Guid, track.m_Guid});
    }
  }

  m_pTimeline->SetContent(std::move(content));
  m_pTimeline->SetPlayhead(m_fPlayhead);

  // the key editor's key is selected in the view
  if (m_SelectedKey.IsValid() && m_pTimeline->GetSelectedKeys().IsEmpty())
  {
    const plUInt64 uiKey = IdOf(m_SelectedKey);
    m_pTimeline->SetSelectedKeys(plMakeArrayPtr(&uiKey, 1));
  }
}

void plUiAnimationsPanel::OnTimelineEvent(const plEngineTrackViewEvent& e)
{
  using Type = plEngineTrackViewEvent::Type;

  const ClipInfo* pClip = GetSelectedClip();
  if (pClip == nullptr)
    return;

  const float fDuration = pClip->m_fDuration;

  switch (e.m_Type)
  {
    case Type::Scrub:
      JumpToTime(static_cast<float>(e.m_fTime));
      break;

    case Type::SelectionChanged:
      SyncKeySelection();
      break;

    case Type::MoveKeys:
    case Type::MoveCurveKeys:
    case Type::ScaleKeys:
    {
      // Snapshot before the accessor transaction can rebuild the tracks.
      plDynamicArray<KeyRef> keys;
      GetSelectedKeys(keys);
      plDynamicArray<KeyInfo> edits;
      for (const KeyRef& ref : keys)
      {
        const KeyInfo* pKey = FindKey(ref.m_KeyGuid);
        if (!pKey)
          continue;
        KeyInfo& edit = edits.ExpandAndGetRef();
        edit = *pKey;
        if (e.m_Type == Type::ScaleKeys)
          edit.m_fTime = SnapTime(static_cast<float>(e.m_fPivot + (pKey->m_fTime - e.m_fPivot) * e.m_fFactor));
        else
          edit.m_fTime += static_cast<float>(e.m_fDelta);
        edit.m_fTime = plMath::Clamp(edit.m_fTime, 0.0f, fDuration);
        if (e.m_Type == Type::MoveCurveKeys)
          edit.m_fValue += static_cast<float>(e.m_fValue);
      }
      if (edits.IsEmpty())
        break;

      EditsBegin(e.m_Type == Type::ScaleKeys ? "Retime UI Animation Keys" : "Move UI Animation Keys");
      for (const KeyInfo& edit : edits)
      {
        if (e.m_Type == Type::MoveCurveKeys)
          KeyEdited(edit.m_Guid, edit.m_fTime, edit.m_fValue, edit.m_Color, edit.m_iEasing);
        else
          KeyMoved(edit.m_Guid, edit.m_fTime);
      }
      EditsEnd(true);
      JumpToTime(edits.PeekBack().m_fTime);
      break;
    }

    case Type::LaneButton:
      InsertKey(e.m_iLane, SnapTime(m_fPlayhead));
      break;

    case Type::AddKey:
      InsertKey(e.m_iLane, static_cast<float>(e.m_fTime), m_bCurveMode ? &e.m_fValue : nullptr);
      break;

    case Type::DeleteSelection:
    {
      plDynamicArray<KeyRef> keys;
      GetSelectedKeys(keys);

      EditsBegin("Remove UI Animation Keys");
      for (const KeyRef& ref : keys)
        RemoveKeyRequested(ref.m_KeyGuid);
      EditsEnd(true);
      break;
    }

    case Type::KeyActivated:
    {
      KeyRef ref;
      if (!m_Keys.TryGetValue(e.m_uiId, ref))
        break;
      const KeyInfo* pKey = FindKey(ref.m_KeyGuid);
      if (!pKey)
        break;
      const float fTime = pKey->m_fTime;
      m_SelectedTrack = ref.m_TrackGuid;
      m_SelectedKey = ref.m_KeyGuid;
      m_pTimeline->SetSelectedKeys(plMakeArrayPtr(&e.m_uiId, 1));
      SetCurveMode(!m_bCurveMode);
      JumpToTime(fTime);
      break;
    }

    case Type::LaneClicked:
      if (e.m_iLane >= 0 && static_cast<plUInt32>(e.m_iLane) < m_Rows.GetCount())
        SelectRow(m_Rows[e.m_iLane]);
      break;

    case Type::ContextMenu:
      OnTimelineMenu(e);
      break;

    case Type::KeyPress:
    {
      const plEditorUiKeyEvent& key = *e.m_pKey;
      if (key.m_uiModifiers == 0 && key.m_Key == plEditorUiKeyEvent::Key::Space)
      {
        TogglePlayback();
        key.m_bHandled = true;
        break;
      }
      if (key.m_uiModifiers == 0 && key.m_Key == plEditorUiKeyEvent::Key::Character)
      {
        switch (key.m_uiCharacter)
        {
          case 'c':
          case 'C':
            SetCurveMode(true);
            break;
          case 'k':
          case 'K':
            SetCurveMode(false);
            break;
          case 'i':
          case 'I':
            OnHeader(m_uiAddKey, 0);
            break;
          case ' ':
            TogglePlayback();
            break;
          default:
            return;
        }
        key.m_bHandled = true;
        break;
      }
      if (key.m_Key == plEditorUiKeyEvent::Key::Character && key.m_uiModifiers == plEditorUiPointerEvent::Control && (key.m_uiCharacter == 'a' || key.m_uiCharacter == 'A'))
      {
        plDynamicArray<plUInt64> all;
        for (auto it = m_Keys.GetIterator(); it.IsValid(); ++it)
          all.PushBack(it.Key());
        m_pTimeline->SetSelectedKeys(all);
        SyncKeySelection();
        key.m_bHandled = true;
      }
      break;
    }

    default:
      break;
  }
}

void plUiAnimationsPanel::OnTimelineMenu(const plEngineTrackViewEvent& e)
{
  using Target = plEngineTrackViewEvent::Target;

  plEditorUiMenu menu;
  if (e.m_Target == Target::Key)
  {
    auto& ease = menu.AddSubmenu("Easing");
    const char* szEasings[] = {"plUiAnimEasing::Linear", "plUiAnimEasing::EaseIn", "plUiAnimEasing::EaseOut", "plUiAnimEasing::EaseInOut"};
    for (plUInt32 i = 0; i < 4; ++i)
    {
      auto& item = ease.m_Children.ExpandAndGetRef();
      item.m_sLabel = plTranslate(szEasings[i]);
      item.m_uiId = MenuId::EaseLinear + i;
    }

    menu.AddSeparator();
    auto& remove = menu.AddAction(plTranslate("GameUi.Animations.RemoveKey"), MenuId::RemoveKeys, "Del");
    remove.m_sIcon = plEditorUi::IconPath(plEditorUi::Icon::Clear);
    remove.m_bDanger = true;
  }
  else
  {
    if (e.m_iLane >= 0)
      menu.AddAction("Add Key Here", MenuId::AddKeyHere).m_sIcon = plEditorUi::IconPath(plEditorUi::Icon::Add);
    menu.AddAction("Select All Keys", MenuId::SelectAll, "Ctrl+A");
  }

  const plInt32 iLane = e.m_iLane;
  const double fTime = e.m_fTime;
  m_pTimeline->ShowContextMenu(e.m_vPosition, std::move(menu), [this, iLane, fTime](plUInt32 uiId)
    {
    if (uiId >= MenuId::EaseLinear && uiId <= MenuId::EaseInOut)
    {
      SetSelectedEasing(static_cast<plInt32>(uiId - MenuId::EaseLinear));
    }
    else if (uiId == MenuId::RemoveKeys)
    {
      plEngineTrackViewEvent remove;
      remove.m_Type = plEngineTrackViewEvent::Type::DeleteSelection;
      OnTimelineEvent(remove);
    }
    else if (uiId == MenuId::AddKeyHere)
    {
      InsertKey(iLane, static_cast<float>(fTime));
    }
    else if (uiId == MenuId::SelectAll)
    {
      plDynamicArray<plUInt64> all;
      for (auto it = m_Keys.GetIterator(); it.IsValid(); ++it)
        all.PushBack(it.Key());
      m_pTimeline->SetSelectedKeys(all);
      SyncKeySelection();
    } });
}

void plUiAnimationsPanel::SelectRow(plInt32 iRow)
{
  const ClipInfo* pClip = GetSelectedClip();
  if (!pClip || iRow < 0 || static_cast<plUInt32>(iRow) >= pClip->m_Tracks.GetCount())
    return;
  m_SelectedTrack = pClip->m_Tracks[iRow].m_Guid;
  m_SelectedKey = plUuid();
  m_pTimeline->ClearSelection();
  RefreshHeader();
  RefreshTimeline();
  RefreshKeyEditor();
  RevealSelectedTrack();
}

void plUiAnimationsPanel::RevealSelectedTrack()
{
  if (m_bCurveMode)
    return;
  const plInt32 iRow = m_pHeader->GetSelected(m_uiTrack);
  if (iRow >= 0)
  {
    const float fOffset = m_pTimeline->GetVerticalOffset();
    const float fTop = iRow * s_fRowHeight;
    if (fTop < fOffset || fTop + s_fRowHeight > fOffset + m_fLanesHeight)
      m_pTimeline->SetVerticalOffset(fTop);
  }
}

void plUiAnimationsPanel::SyncKeySelection()
{
  // the key clicked last drives the key editor and selects its track's row
  const auto& selection = m_pTimeline->GetSelectedKeys();
  KeyRef ref;
  if (!selection.IsEmpty() && m_Keys.TryGetValue(selection.PeekBack(), ref))
  {
    const bool bRowChanged = ref.m_TrackGuid != m_SelectedTrack;
    m_SelectedKey = ref.m_KeyGuid;
    m_SelectedTrack = ref.m_TrackGuid;
    if (selection.GetCount() == 1)
    {
      if (const KeyInfo* pKey = FindKey(m_SelectedKey))
        JumpToTime(pKey->m_fTime);
    }

    if (bRowChanged)
    {
      RefreshTimeline();
      RefreshHeader();
    }
  }
  else
  {
    m_SelectedKey = plUuid();
  }

  RefreshKeyEditor();
}

bool plUiAnimationsPanel::IsKeySelected(const plUuid& keyGuid) const
{
  return m_pTimeline->GetSelectedKeys().Contains(IdOf(keyGuid));
}

void plUiAnimationsPanel::GetSelectedKeys(plDynamicArray<KeyRef>& out_keys) const
{
  out_keys.Clear();
  for (plUInt64 uiKey : m_pTimeline->GetSelectedKeys())
  {
    KeyRef ref;
    if (m_Keys.TryGetValue(uiKey, ref))
      out_keys.PushBack(ref);
  }
}

const plUiAnimationsPanel::KeyInfo* plUiAnimationsPanel::FindKey(const plUuid& keyGuid, const TrackInfo** out_pTrack) const
{
  for (const ClipInfo& clip : m_Clips)
  {
    for (const TrackInfo& track : clip.m_Tracks)
    {
      for (const KeyInfo& key : track.m_Keys)
      {
        if (key.m_Guid == keyGuid)
        {
          if (out_pTrack != nullptr)
            *out_pTrack = &track;
          return &key;
        }
      }
    }
  }

  return nullptr;
}

//////////////////////////////////////////////////////////////////////////
// Both modes use one ruler, so switching never resets horizontal zoom or snapping.
void plUiAnimationsPanel::SetCurveMode(bool bCurves)
{
  bCurves &= m_SelectedTrack.IsValid();
  if (bCurves && !m_bCurveMode)
    m_fSavedScroll = m_pTimeline->GetVerticalOffset();
  const bool bReturning = !bCurves && m_bCurveMode;
  m_bCurveMode = bCurves;
  RefreshHeader();
  RefreshTimeline();
  RefreshKeyEditor();
  if (bReturning)
  {
    m_pTimeline->SetVerticalOffset(m_fSavedScroll);
    RevealSelectedTrack();
  }
}

void plUiAnimationsPanel::ShowActions()
{
  enum : plUInt32
  {
    Settings = 1,
    Trigger,
    AddTrack,
    AddKey,
    PrevKey,
    NextKey,
    Loop,
    RemoveTrack,
    RemoveClip,
    SnapFrame,
    SnapMs,
    SnapOff
  };
  plEditorUiMenu menu;
  const bool bClip = GetSelectedClip() != nullptr;
  menu.AddAction(plTranslate("GameUi.Animations.Settings"), Settings).m_bEnabled = bClip;
  menu.AddAction(plTranslate("GameUi.Animations.PlayTooltip"), Trigger).m_bEnabled = bClip;
  if (!m_pHeader->IsVisible(m_uiAddTrack))
  {
    menu.AddSeparator();
    menu.AddAction(plTranslate("GameUi.Animations.AddTrack"), AddTrack).m_bEnabled = bClip;
    menu.AddAction(plTranslate("GameUi.Animations.AddKey"), AddKey).m_bEnabled = m_SelectedTrack.IsValid();
    menu.AddAction(plTranslate("GameUi.Animations.PrevKeyTooltip"), PrevKey).m_bEnabled = bClip;
    menu.AddAction(plTranslate("GameUi.Animations.NextKeyTooltip"), NextKey).m_bEnabled = bClip;
  }
  if (!m_pHeader->IsVisible(m_uiLoop))
  {
    auto& loop = menu.AddAction(plTranslate("GameUi.Animations.Loop"), Loop);
    loop.m_bCheckable = true;
    loop.m_bChecked = m_pHeader->IsChecked(m_uiLoop);
  }
  if (!m_pHeader->IsVisible(m_uiSnap))
  {
    menu.AddHeader(plTranslate("GameUi.Animations.Snap"));
    const char* options[] = {"GameUi.Animations.SnapFrame", "GameUi.Animations.SnapTenMs", "GameUi.Animations.SnapOff"};
    for (plUInt32 i = 0; i < PL_ARRAY_SIZE(options); ++i)
    {
      auto& action = menu.AddAction(plTranslate(options[i]), SnapFrame + i);
      action.m_bCheckable = true;
      action.m_bChecked = m_pHeader->GetSelected(m_uiSnap) == static_cast<plInt32>(i);
    }
  }
  menu.AddSeparator();
  menu.AddAction(plTranslate("GameUi.Animations.RemoveTrack"), RemoveTrack).m_bEnabled = m_SelectedTrack.IsValid();
  menu.AddAction(plTranslate("GameUi.Animations.RemoveClip"), RemoveClip).m_bEnabled = bClip;
  m_pHeader->ShowMenu(m_uiActions, menu, [this](plUInt32 id)
    {
      const auto* pClip = GetSelectedClip();
      if (id == AddTrack)
        m_pHeader->Activate(m_uiAddTrack);
      else if (id == AddKey)
        m_pHeader->Activate(m_uiAddKey);
      else if (id == PrevKey)
        m_pHeader->Activate(m_uiPrevKey);
      else if (id == NextKey)
        m_pHeader->Activate(m_uiNextKey);
      else if (id == Loop)
        m_pHeader->Activate(m_uiLoop);
      else if (id >= SnapFrame && id <= SnapOff)
        m_pHeader->Activate(m_uiSnap, id - SnapFrame);
      else if (pClip)
      {
        PausePlayback();
        const plUuid guid = pClip->m_Guid;
        if (id == Settings)
          ClipActivated(guid);
        else if (id == Trigger)
          PlayRequested(pClip->m_sName);
        else if (id == RemoveClip)
          RemoveClipRequested(guid);
        else if (id == RemoveTrack)
          RemoveSelectedTrack();
      } });
}

//////////////////////////////////////////////////////////////////////////
// Key editor

void plUiAnimationsPanel::RefreshKeyEditor()
{
  const TrackInfo* pTrack = nullptr;
  const KeyInfo* pKey = m_SelectedKey.IsValid() ? FindKey(m_SelectedKey, &pTrack) : nullptr;
  const bool bTint = pTrack != nullptr && pTrack->m_iTarget == plUiAnimTarget::Tint;

  m_pBottom->SetVisible(m_uiKeyValue, !bTint);
  m_pBottom->SetVisible(m_uiKeyColor, bTint);
  m_pBottom->SetEnabled(m_uiKeyTime, pKey != nullptr);
  m_pBottom->SetEnabled(m_uiKeyValue, pKey != nullptr && !bTint);
  m_pBottom->SetEnabled(m_uiKeyColor, pKey != nullptr && bTint);
  m_pBottom->SetEnabled(m_uiKeyEasing, pKey != nullptr);
  m_pBottom->SetEnabled(m_uiRemoveKey, pKey != nullptr);

  plStringBuilder s;
  if (pKey != nullptr)
  {
    s.SetFormat("{}", plArgF(pKey->m_fTime, 3));
    m_pBottom->SetText(m_uiKeyTime, s);
    s.SetFormat("{}", plArgF(pKey->m_fValue, 3));
    m_pBottom->SetText(m_uiKeyValue, bTint ? plStringView() : s.GetView());
    m_pBottom->SetSelected(m_uiKeyEasing, plMath::Clamp(pKey->m_iEasing, 0, 3));
  }
  else
  {
    m_pBottom->SetText(m_uiKeyTime, "");
    m_pBottom->SetText(m_uiKeyValue, "");
  }

  // the swatch shows a Tint key's colour, else a neutral well
  m_pBottom->SetColor(m_uiKeyColor, pKey != nullptr && bTint ? plColorGammaUB(pKey->m_Color.WithAlpha(1.0f)) : plEditorUi::Raised());
}

void plUiAnimationsPanel::OnKeyEditor(plUInt32 uiControl, plInt32 iValue)
{
  if (uiControl == m_uiKeyTime || uiControl == m_uiKeyValue)
    EmitKeyEdited(uiControl);
  else if (uiControl == m_uiKeyColor)
    PickKeyColor();
  else if (uiControl == m_uiKeyEasing)
    SetSelectedEasing(iValue);
  else if (uiControl == m_uiRemoveKey)
  {
    plEngineTrackViewEvent remove;
    remove.m_Type = plEngineTrackViewEvent::Type::DeleteSelection;
    OnTimelineEvent(remove);
  }
}

void plUiAnimationsPanel::EmitKeyEdited(plUInt32 uiControl)
{
  const KeyInfo* pKey = FindKey(m_SelectedKey);
  const ClipInfo* pClip = GetSelectedClip();
  if (!pKey || !pClip)
    return;

  double fInput = 0;
  if (plConversionUtils::StringToFloat(m_pBottom->GetText(uiControl), fInput).Failed())
  {
    RefreshKeyEditor();
    return;
  }
  // Never round the untouched field through its formatted display text.
  const float fTime = uiControl == m_uiKeyTime ? plMath::Clamp(static_cast<float>(fInput), 0.0f, pClip->m_fDuration) : pKey->m_fTime;
  const float fValue = uiControl == m_uiKeyValue ? static_cast<float>(fInput) : pKey->m_fValue;
  KeyEdited(m_SelectedKey, fTime, fValue, pKey->m_Color, pKey->m_iEasing);
  JumpToTime(fTime);
}

void plUiAnimationsPanel::SetSelectedEasing(plInt32 iEasing)
{
  // Every selected key in one undo step, including tint keys.
  plDynamicArray<KeyRef> keys;
  GetSelectedKeys(keys);

  EditsBegin("Set UI Animation Easing");
  for (const KeyRef& ref : keys)
  {
    if (const KeyInfo* pKey = FindKey(ref.m_KeyGuid))
    {
      const KeyInfo key = *pKey;
      KeyEdited(key.m_Guid, key.m_fTime, key.m_fValue, key.m_Color, iEasing);
    }
  }
  EditsEnd(true);
}

void plUiAnimationsPanel::PickKeyColor()
{
  const KeyInfo* pKey = FindKey(m_SelectedKey);
  if (pKey == nullptr)
    return;

  // the editor colour dialog with alpha: the key follows every change, OK keeps it as one undo step, Cancel undoes it
  const KeyInfo key = *pKey;
  plColor color = key.m_Color;

  EditsBegin("Edit UI Animation Key");

  const bool bPicked = plEngineColorDialog::PickColor(color, true, false, {}, [this, key](const plColor& preview)
    { KeyEdited(key.m_Guid, key.m_fTime, key.m_fValue, preview, key.m_iEasing); });

  if (bPicked)
    KeyEdited(key.m_Guid, key.m_fTime, key.m_fValue, color, key.m_iEasing);

  EditsEnd(bPicked);
}

void plUiAnimationsPanel::RemoveSelectedTrack()
{
  const plUuid track = m_SelectedTrack;
  if (track.IsValid())
    RemoveTrackRequested(track);
}

//////////////////////////////////////////////////////////////////////////
// What the delegates are told

void plUiAnimationsPanel::AddClipRequested()
{
  if (m_OnAddClipRequested.IsValid())
    m_OnAddClipRequested();
}

void plUiAnimationsPanel::RemoveClipRequested(const plUuid& clipGuid)
{
  if (m_OnRemoveClipRequested.IsValid())
    m_OnRemoveClipRequested(clipGuid);
}

void plUiAnimationsPanel::ClipActivated(const plUuid& clipGuid)
{
  if (m_OnClipActivated.IsValid())
    m_OnClipActivated(clipGuid);
}

void plUiAnimationsPanel::ClipDurationChanged(const plUuid& clipGuid, float fNewDuration)
{
  if (m_OnClipDurationChanged.IsValid())
    m_OnClipDurationChanged(clipGuid, fNewDuration);
}

void plUiAnimationsPanel::AddTrackRequested(const plUuid& clipGuid)
{
  if (m_OnAddTrackRequested.IsValid())
    m_OnAddTrackRequested(clipGuid);
}

void plUiAnimationsPanel::RemoveTrackRequested(const plUuid& trackGuid)
{
  if (m_OnRemoveTrackRequested.IsValid())
    m_OnRemoveTrackRequested(trackGuid);
}

void plUiAnimationsPanel::InsertKey(plInt32 iLane, float fTime, const double* pValue)
{
  const ClipInfo* pClip = GetSelectedClip();
  if (!pClip || iLane < 0 || static_cast<plUInt32>(iLane) >= m_Rows.GetCount())
    return;

  const TrackInfo& track = pClip->m_Tracks[m_Rows[iLane]];
  const plUuid trackGuid = track.m_Guid;
  fTime = plMath::Clamp(fTime, 0.0f, pClip->m_fDuration);
  KeyInfo key;
  if (track.m_iTarget == plUiAnimTarget::Scale || track.m_iTarget == plUiAnimTarget::Fill || track.m_iTarget == plUiAnimTarget::Opacity)
    key.m_fValue = 1.0f;

  // Evaluate at the insertion time. A double-click in the expanded graph supplies a new value instead.
  const KeyInfo* pPrevious = nullptr;
  for (const KeyInfo& next : track.m_Keys)
  {
    if (plMath::Abs(next.m_fTime - fTime) < 0.00001f)
    {
      key = next;
      break;
    }
    if (next.m_fTime > fTime)
    {
      const KeyInfo& prev = pPrevious ? *pPrevious : next;
      const float t = pPrevious ? (fTime - prev.m_fTime) / (next.m_fTime - prev.m_fTime) : 0.0f;
      const float fWeight = static_cast<float>(GetEasing(prev.m_iEasing)(t));
      key.m_fValue = plMath::Lerp(prev.m_fValue, next.m_fValue, fWeight);
      key.m_Color = plMath::Lerp(prev.m_Color, next.m_Color, fWeight);
      key.m_iEasing = prev.m_iEasing;
      break;
    }
    pPrevious = &next;
    key.m_fValue = next.m_fValue;
    key.m_Color = next.m_Color;
    key.m_iEasing = next.m_iEasing;
  }
  if (!key.m_Guid.IsValid() && m_OnAddKeyRequested.IsValid())
  {
    key.m_fTime = fTime;
    if (pValue && track.m_iTarget != plUiAnimTarget::Tint)
      key.m_fValue = static_cast<float>(*pValue);
    key.m_Guid = m_OnAddKeyRequested(trackGuid, key);
  }
  if (!key.m_Guid.IsValid())
    return;

  m_SelectedTrack = trackGuid;
  m_SelectedKey = key.m_Guid;
  m_pTimeline->ClearSelection();
  RefreshHeader();
  RefreshTimeline();
  RefreshKeyEditor();
  JumpToTime(key.m_fTime);
}

void plUiAnimationsPanel::RemoveKeyRequested(const plUuid& keyGuid)
{
  if (m_OnRemoveKeyRequested.IsValid())
    m_OnRemoveKeyRequested(keyGuid);
}

void plUiAnimationsPanel::KeyMoved(const plUuid& keyGuid, float fNewTime)
{
  if (m_OnKeyMoved.IsValid())
    m_OnKeyMoved(keyGuid, fNewTime);
}

void plUiAnimationsPanel::KeyEdited(const plUuid& keyGuid, float fTime, float fValue, const plColor& color, plInt32 iEasing)
{
  if (!m_OnKeyEdited.IsValid())
    return;

  KeyInfo key;
  key.m_Guid = keyGuid;
  key.m_fTime = fTime;
  key.m_fValue = fValue;
  key.m_Color = color;
  key.m_iEasing = iEasing;
  m_OnKeyEdited(key);
}

void plUiAnimationsPanel::EditsBegin(plStringView sName)
{
  if (m_OnEditsBegin.IsValid())
    m_OnEditsBegin(sName);
}

void plUiAnimationsPanel::EditsEnd(bool bCommit)
{
  if (m_OnEditsEnd.IsValid())
    m_OnEditsEnd(bCommit);
}

void plUiAnimationsPanel::Scrubbed(plStringView sClipName, float fTime)
{
  if (m_OnScrubbed.IsValid())
    m_OnScrubbed(sClipName, fTime);
}

void plUiAnimationsPanel::PlayRequested(plStringView sClipName)
{
  if (m_OnPlayRequested.IsValid())
    m_OnPlayRequested(sClipName);
}

void plUiAnimationsPanel::StopRequested()
{
  if (m_OnStopRequested.IsValid())
    m_OnStopRequested();
}
