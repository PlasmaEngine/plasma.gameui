#include <GameUiTest/GameUiTestPCH.h>
#include <EnginePluginGameUi/UiDocumentAsset/UiInspectionHistory.h>

#if PL_ENABLED(PL_COMPILE_FOR_DEVELOPMENT)
PL_CREATE_SIMPLE_TEST_GROUP(GameUiStudio);

PL_CREATE_SIMPLE_TEST(GameUiStudio, ScreenPicking)
{
  plUiInspector::Frame frame;
  frame.m_Viewport = plRectFloat(0, 0, 1280, 720);
  plVec2 offset;
  PL_TEST_FLOAT(frame.Fit(plVec2(640, 480), offset), 0.5f, 0.001f);
  PL_TEST_BOOL(offset == plVec2(0, 60));
  PL_TEST_FLOAT(frame.Fit(plVec2(1600, 720), offset), 1.0f, 0.001f);
  PL_TEST_BOOL(offset == plVec2(160, 0));
  PL_TEST_INT(frame.Pick(plVec2(50, 50)), 0);
  for (plUInt32 i = 0; i < 2; ++i)
  {
    auto& nodes = frame.m_Layers.ExpandAndGetRef().m_Canvas.m_Nodes;
    for (plUInt32 j = 0; j < 2; ++j)
    {
      auto& node = nodes.ExpandAndGetRef();
      node.m_uiKey = i * 2 + j + 1;
      node.m_bVisible = true;
      node.m_uiTriangles = 2;
      node.m_Visual = {{plVec2(0, 0), plVec2(100, 0), plVec2(100, 100), plVec2(0, 100)}};
      node.m_Clip = plRectFloat(10, 0, 90, 100);
    }
  }
  const plVec2 point(50, 50);
  PL_TEST_INT(frame.Pick(point), 2);
  PL_TEST_INT(frame.Pick(point, 2), 1);
  PL_TEST_INT(frame.Pick(point, 1), 4);
  PL_TEST_INT(frame.Pick(point, 3), 2);
  PL_TEST_INT(frame.Pick(plVec2(5, 50)), 0);
  frame.m_Layers[0].m_Canvas.m_Nodes[1].m_bVisible = false;
  PL_TEST_INT(frame.Pick(point), 1);
}

PL_CREATE_SIMPLE_TEST(GameUiStudio, FreezeAndRetention)
{
  plUiInspectionHistory history;
  history.Seek(10);
  PL_TEST_BOOL(!history.Frozen());
  auto sample = [](plUInt64 n, plUInt64 bytes) -> plUiInspector::Snapshot {
    plSharedPtr<plUiInspector::Frame> frame = PL_DEFAULT_NEW(plUiInspector::Frame);
    frame->m_uiNumber = n;
    frame->m_uiBytes = bytes;
    return frame;
  };
  for (plUInt32 i = 0; i < 130; ++i)
    PL_TEST_BOOL(history.Append(sample(i, 1024)));
  PL_TEST_INT(history.Frames().GetCount(), 120);
  PL_TEST_INT(history.Current()->m_uiNumber, 129);
  PL_TEST_BOOL(!history.Append(history.Current()));
  history.Seek(0);
  PL_TEST_BOOL(history.Frozen());
  PL_TEST_INT(history.Current()->m_uiNumber, 10);
  PL_TEST_BOOL(!history.Append(sample(130, 1024)));
  PL_TEST_INT(history.Current()->m_uiNumber, 10);
  history.Seek(999);
  PL_TEST_INT(history.Index(), 119);
  history.Seek(4);
  history.Toggle();
  PL_TEST_BOOL(!history.Frozen());
  PL_TEST_INT(history.Current()->m_uiNumber, 129);
  for (plUInt32 i = 0; i < 6; ++i)
    history.Append(sample(150 + i, 16 * 1024 * 1024));
  PL_TEST_INT(history.Frames().GetCount(), 4);
  PL_TEST_INT(history.Current()->m_uiNumber, 155);
}

PL_CREATE_SIMPLE_TEST(GameUiStudio, EventSelection)
{
  using namespace plUiInspector;
  plUiInspectionHistory history;
  for (plUInt32 i = 0; i < 3; ++i)
  {
    plSharedPtr<Frame> frame = PL_DEFAULT_NEW(Frame);
    frame->m_uiNumber = 20 + i * 10;
    auto& canvas = frame->m_Layers.ExpandAndGetRef().m_Canvas;
    canvas.m_uiId = 8;
    for (plUInt32 j = 0; j < i; ++j)
    {
      auto& node = canvas.m_Nodes.ExpandAndGetRef();
      node.m_uiKey = 100 + j;
      node.m_sName = "Play";
      auto& e = frame->m_Events.ExpandAndGetRef();
      e.m_uiCanvas = 8;
      e.m_uiSerial = j + 1;
      e.m_uiNumber = 29 + 10 * j;
      e.m_Target = "Play";
    }
    history.Append(frame);
  }
  plUInt64 key = 50;
  PL_TEST_BOOL(!history.FindEvent(3, key));
  PL_TEST_BOOL(!history.Frozen());
  PL_TEST_BOOL(history.FindEvent(1, key));
  PL_TEST_BOOL(history.Frozen());
  PL_TEST_INT(history.Index(), 1);
  PL_TEST_INT(key, 100);
  key = 51;
  PL_TEST_BOOL(history.FindEvent(2, key));
  PL_TEST_INT(history.Index(), 2);
  PL_TEST_INT(key, 51);
}

PL_CREATE_SIMPLE_TEST(GameUiStudio, ReaderLifetime)
{
  using namespace plUiInspector;
  Watch(101, true);
  Watch(102, true);
  PL_TEST_BOOL(!Latest(101));
  plSharedPtr<Frame> frame = PL_DEFAULT_NEW(Frame);
  Display(101, frame, 42, 1);
  Display(102, frame, 7, 2);
  PL_TEST_INT(frame->GetRefCount(), 3);
  Unwatch(101);
  PL_TEST_INT(frame->GetRefCount(), 2);
  Unwatch(102);
  PL_TEST_INT(frame->GetRefCount(), 1);
  Watch(101, false);
  PL_TEST_BOOL(!Latest(101));
  Unwatch(101);
}
#endif
