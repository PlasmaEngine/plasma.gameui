#include <GameUiTest/GameUiTestPCH.h>

#include <GameUiPlugin/Elements/UiTouchControls.h>

namespace
{
  using Pointer = plUiTouchTracker::Pointer;
  using Control = plUiTouchTracker::Control;

  Pointer MakePointer(plUInt32 uiId, float x, float y, bool bPressed)
  {
    Pointer pointer;
    pointer.m_uiId = uiId;
    pointer.m_vPosition.Set(x, y);
    pointer.m_bDown = true;
    pointer.m_bPressed = bPressed;
    return pointer;
  }

  Control MakeControl(const plUiElement* pElement, const plRectFloat& rect, bool bEnabled = true)
  {
    Control control;
    control.m_Instance.m_pElement = pElement;
    control.m_Rect = rect;
    control.m_bEnabled = bEnabled;
    return control;
  }
} // namespace

PL_CREATE_SIMPLE_TEST_GROUP(GameUiTouchControls);

PL_CREATE_SIMPLE_TEST(GameUiTouchControls, StickMath)
{
  PL_TEST_BLOCK(plTestBlock::Enabled, "Dead zone")
  {
    PL_TEST_VEC2(plUiTouchTracker::ComputeStickValue(plVec2(10.0f, 0.0f), 100.0f, 0.15f), plVec2::MakeZero(), 0.0001f);
    PL_TEST_VEC2(plUiTouchTracker::ComputeStickValue(plVec2(0.0f, 15.0f), 100.0f, 0.15f), plVec2::MakeZero(), 0.0001f);
    PL_TEST_VEC2(plUiTouchTracker::ComputeStickValue(plVec2::MakeZero(), 100.0f, 0.0f), plVec2::MakeZero(), 0.0001f);
  }

  PL_TEST_BLOCK(plTestBlock::Enabled, "Rescaled between dead zone and radius, y up")
  {
    // 60 px of 100 with a 20 % dead zone is half way
    PL_TEST_VEC2(plUiTouchTracker::ComputeStickValue(plVec2(60.0f, 0.0f), 100.0f, 0.2f), plVec2(0.5f, 0.0f), 0.0001f);
    PL_TEST_VEC2(plUiTouchTracker::ComputeStickValue(plVec2(0.0f, -100.0f), 100.0f, 0.2f), plVec2(0.0f, 1.0f), 0.0001f);
    PL_TEST_VEC2(plUiTouchTracker::ComputeStickValue(plVec2(0.0f, 100.0f), 100.0f, 0.0f), plVec2(0.0f, -1.0f), 0.0001f);
  }

  PL_TEST_BLOCK(plTestBlock::Enabled, "Radius clamp")
  {
    const plVec2 vValue = plUiTouchTracker::ComputeStickValue(plVec2(300.0f, 400.0f), 100.0f, 0.1f);
    PL_TEST_FLOAT(vValue.GetLength(), 1.0f, 0.0001f);
    PL_TEST_VEC2(vValue, plVec2(0.6f, -0.8f), 0.0001f);

    PL_TEST_VEC2(plUiTouchTracker::ClampToRadius(plVec2(300.0f, 400.0f), 100.0f), plVec2(60.0f, 80.0f), 0.0001f);
    PL_TEST_VEC2(plUiTouchTracker::ClampToRadius(plVec2(30.0f, 40.0f), 100.0f), plVec2(30.0f, 40.0f), 0.0001f);
  }

  PL_TEST_BLOCK(plTestBlock::Enabled, "Stick centre")
  {
    const plRectFloat zone(100.0f, 200.0f, 400.0f, 300.0f);

    // fixed: the zone centre, wherever the finger lands
    PL_TEST_VEC2(plUiTouchTracker::ComputeStickCenter(zone, plVec2(120.0f, 210.0f), false, 50.0f), plVec2(300.0f, 350.0f), 0.0001f);

    // floating: the touch point, kept a radius away from the zone's edges
    PL_TEST_VEC2(plUiTouchTracker::ComputeStickCenter(zone, plVec2(250.0f, 300.0f), true, 50.0f), plVec2(250.0f, 300.0f), 0.0001f);
    PL_TEST_VEC2(plUiTouchTracker::ComputeStickCenter(zone, plVec2(110.0f, 490.0f), true, 50.0f), plVec2(150.0f, 450.0f), 0.0001f);

    // a zone narrower than the base centres on that axis
    PL_TEST_VEC2(plUiTouchTracker::ComputeStickCenter(plRectFloat(0.0f, 0.0f, 60.0f, 400.0f), plVec2(10.0f, 100.0f), true, 50.0f), plVec2(30.0f, 100.0f), 0.0001f);
  }
}

PL_CREATE_SIMPLE_TEST(GameUiTouchControls, TouchOwnership)
{
  plUiTouchJoystick joystick;
  joystick.m_bFloating = true;
  joystick.m_fRadius = 100.0f;
  joystick.m_fDeadZone = 0.0f;

  plUiTouchButton button;

  // the button lies inside the stick's zone and draws on top of it
  const plUiElementInstance stickInstance{&joystick, 0};
  const plUiElementInstance buttonInstance{&button, 0};
  plHybridArray<Control, 2> controls;
  controls.PushBack(MakeControl(&joystick, plRectFloat(0.0f, 0.0f, 600.0f, 600.0f)));
  controls.PushBack(MakeControl(&button, plRectFloat(450.0f, 450.0f, 100.0f, 100.0f)));

  plUiTouchTracker tracker;
  plHybridArray<plUiElementInstance, 4> pressed;
  plHybridArray<Pointer, 4> pointers;

  PL_TEST_BLOCK(plTestBlock::Enabled, "Stick finger over the button")
  {
    pointers.PushBack(MakePointer(0, 200.0f, 200.0f, true));
    tracker.Update(pointers, controls, pressed);
    PL_TEST_BOOL(tracker.IsOwned(0));
    PL_TEST_BOOL(tracker.FindStick(stickInstance) != nullptr);
    PL_TEST_VEC2(tracker.FindStick(stickInstance)->m_vCenter, plVec2(200.0f, 200.0f), 0.0001f);

    // dragging onto the button moves the stick and leaves the button alone
    pointers[0] = MakePointer(0, 500.0f, 500.0f, false);
    tracker.Update(pointers, controls, pressed);
    PL_TEST_BOOL(pressed.IsEmpty());
    PL_TEST_BOOL(!tracker.IsButtonPressed(buttonInstance));

    const plUiTouchTracker::Stick* pStick = tracker.FindStick(stickInstance);
    PL_TEST_FLOAT(pStick->m_vValue.GetLength(), 1.0f, 0.0001f);
    PL_TEST_FLOAT(pStick->m_vKnobOffset.GetLength(), 100.0f, 0.001f);
  }

  PL_TEST_BLOCK(plTestBlock::Enabled, "Second finger presses the button while the stick is held")
  {
    pointers.PushBack(MakePointer(1, 500.0f, 480.0f, true));
    tracker.Update(pointers, controls, pressed);
    PL_TEST_INT(pressed.GetCount(), 1);
    PL_TEST_BOOL(pressed[0] == buttonInstance);
    PL_TEST_BOOL(tracker.IsButtonPressed(buttonInstance));
    PL_TEST_BOOL(tracker.FindStick(stickInstance) != nullptr);

    // held: no second press
    pointers[1] = MakePointer(1, 700.0f, 700.0f, false);
    tracker.Update(pointers, controls, pressed);
    PL_TEST_BOOL(pressed.IsEmpty());
    PL_TEST_BOOL(tracker.IsButtonPressed(buttonInstance));

    pointers.RemoveAtAndCopy(1);
    tracker.Update(pointers, controls, pressed);
    PL_TEST_BOOL(!tracker.IsButtonPressed(buttonInstance));
    PL_TEST_BOOL(!tracker.IsOwned(1));
    PL_TEST_BOOL(tracker.FindStick(stickInstance) != nullptr);
  }

  PL_TEST_BLOCK(plTestBlock::Enabled, "A busy stick swallows another finger")
  {
    pointers.PushBack(MakePointer(2, 50.0f, 50.0f, true));
    tracker.Update(pointers, controls, pressed);
    PL_TEST_BOOL(tracker.IsOwned(2));
    PL_TEST_INT(tracker.FindStick(stickInstance)->m_uiPointer, 0);

    // the stick finger lifts: the stick resets, the swallowed finger does not take over
    pointers.RemoveAtAndCopy(0);
    pointers[0].m_bPressed = false;
    tracker.Update(pointers, controls, pressed);
    PL_TEST_BOOL(tracker.FindStick(stickInstance) == nullptr);
    PL_TEST_BOOL(tracker.IsOwned(2));

    pointers.Clear();
    tracker.Update(pointers, controls, pressed);
    PL_TEST_BOOL(!tracker.IsOwned(2));
    PL_TEST_INT(tracker.GetSticks().GetCount(), 0);
  }

  PL_TEST_BLOCK(plTestBlock::Enabled, "Fingers that start elsewhere stay free")
  {
    pointers.PushBack(MakePointer(3, 800.0f, 800.0f, true));
    tracker.Update(pointers, controls, pressed);
    PL_TEST_BOOL(!tracker.IsOwned(3));

    // sliding onto the button later does not press it
    pointers[0] = MakePointer(3, 500.0f, 500.0f, false);
    tracker.Update(pointers, controls, pressed);
    PL_TEST_BOOL(!tracker.IsOwned(3));
    PL_TEST_BOOL(!tracker.IsButtonPressed(buttonInstance));
    pointers.Clear();
    tracker.Update(pointers, controls, pressed);
  }

  PL_TEST_BLOCK(plTestBlock::Enabled, "Disabled and vanished controls")
  {
    controls[1].m_bEnabled = false;
    pointers.PushBack(MakePointer(4, 500.0f, 500.0f, true));
    tracker.Update(pointers, controls, pressed);
    PL_TEST_BOOL(pressed.IsEmpty());
    PL_TEST_BOOL(tracker.IsOwned(4));
    PL_TEST_BOOL(tracker.FindStick(stickInstance) == nullptr);

    pointers.Clear();
    tracker.Update(pointers, controls, pressed);
    controls[1].m_bEnabled = true;

    // a held button whose control goes away lets go; the finger stays swallowed until it lifts
    pointers.PushBack(MakePointer(5, 500.0f, 500.0f, true));
    tracker.Update(pointers, controls, pressed);
    PL_TEST_BOOL(tracker.IsButtonPressed(buttonInstance));

    controls.PopBack();
    pointers[0] = MakePointer(5, 500.0f, 500.0f, false);
    tracker.Update(pointers, controls, pressed);
    PL_TEST_BOOL(!tracker.IsButtonPressed(buttonInstance));
    PL_TEST_BOOL(tracker.IsOwned(5));
    PL_TEST_BOOL(tracker.FindStick(stickInstance) == nullptr);
  }
}
