#include <GameUiTest/GameUiTestPCH.h>

#include <Core/World/World.h>
#include <Core/Graphics/Camera.h>
#include <GameUiPlugin/Components/UiCanvasComponent.h>
#include <GameUiPlugin/Components/UiMessages.h>

namespace
{
  float TriangleArea(const plUiArray<plUiVec2>& triangles)
  {
    float fArea = 0.0f;
    for (plUInt32 i = 0; i + 2 < triangles.size(); i += 3)
    {
      const plUiVec2 a = triangles[i + 1] - triangles[i];
      const plUiVec2 b = triangles[i + 2] - triangles[i];
      fArea += plMath::Abs(a.x * b.y - a.y * b.x) * 0.5f;
    }
    return fArea;
  }
} // namespace

PL_CREATE_SIMPLE_TEST_GROUP(GameUiShapes);

PL_CREATE_SIMPLE_TEST(GameUiShapes, PathFillRule)
{
  // a 10x10 square with a 4x4 square inside
  const char* szRing = "M 0,0 L 10,0 L 10,10 L 0,10 Z M 3,3 L 7,3 L 7,7 L 3,7 Z";

  PL_TEST_BLOCK(plTestBlock::Enabled, "Separate fills both subpaths")
  {
    plUiPathElement path;
    path.SetPathData(szRing);

    plVec2 vMin, vMax;
    PL_TEST_FLOAT(TriangleArea(path.GetTriangles(vMin, vMax)), 100.0f + 16.0f, 0.01f);
  }

  PL_TEST_BLOCK(plTestBlock::Enabled, "Even-odd cuts the hole")
  {
    plUiPathElement path;
    path.SetPathData(szRing);
    path.SetFillRule(plUiPathFillRule::EvenOdd);

    plVec2 vMin, vMax;
    PL_TEST_FLOAT(TriangleArea(path.GetTriangles(vMin, vMax)), 100.0f - 16.0f, 0.01f);
    PL_TEST_VEC2(vMin, plVec2(0.0f), 0.001f);
    PL_TEST_VEC2(vMax, plVec2(10.0f), 0.001f);
  }

  PL_TEST_BLOCK(plTestBlock::Enabled, "Contours for the stroke")
  {
    plUiPathElement path;
    path.SetPathData("M 0,0 L 10,0 L 10,10 Z M 0,20 L 10,20");

    plUiSpan<const plUiPathElement::Contour> contours;
    const plUiArray<plUiVec2>& points = path.GetContourPoints(contours);
    PL_TEST_INT(contours.size(), 2);
    PL_TEST_BOOL(contours[0].m_bClosed);
    PL_TEST_BOOL(!contours[1].m_bClosed);
    PL_TEST_INT(contours[1].m_uiPointCount, 2);
    PL_TEST_INT(points.size(), 5);
  }
}

PL_CREATE_SIMPLE_TEST_GROUP(GameUiWorldSpace);

PL_CREATE_SIMPLE_TEST(GameUiWorldSpace, PanelAndRay)
{
  plWorldDesc desc("GameUiWorldSpace");
  plWorld world(desc);
  PL_LOCK(world.GetWriteMarker());

  plGameObjectDesc objectDesc;
  objectDesc.m_LocalPosition = plVec3(0, 0, 1.5f);
  plGameObject* pObject = nullptr;
  world.CreateObject(objectDesc, pObject);

  plUiCanvasComponent* pCanvas = nullptr;
  plUiCanvasComponent::CreateComponent(pObject, pCanvas);
  pCanvas->SetSpace(plUiCanvasSpace::World);
  pCanvas->SetWorldSize(plVec2(0.5f, 0.4f));
  pCanvas->SetPixelsPerMetre(560.0f);

  PL_TEST_BLOCK(plTestBlock::Enabled, "Canvas size follows size and density")
  {
    PL_TEST_VEC2(pCanvas->GetWorldCanvasSize(), plVec2(280.0f, 224.0f), 0.001f);
  }

  PL_TEST_BLOCK(plTestBlock::Enabled, "Canvas to world")
  {
    const plMat4 canvasToWorld = pCanvas->ComputeCanvasToWorld(nullptr);

    // the centre of the canvas is the owner, the panel faces +X: -Y is right, -Z is down
    PL_TEST_VEC3(canvasToWorld.TransformPosition(plVec3(140.0f, 112.0f, 0.0f)), plVec3(0, 0, 1.5f), 0.0001f);
    PL_TEST_VEC3(canvasToWorld.TransformPosition(plVec3(0.0f, 0.0f, 0.0f)), plVec3(0, 0.25f, 1.7f), 0.0001f);
    PL_TEST_VEC3(canvasToWorld.TransformPosition(plVec3(280.0f, 224.0f, 0.0f)), plVec3(0, -0.25f, 1.3f), 0.0001f);
  }

  PL_TEST_BLOCK(plTestBlock::Enabled, "Pointer ray")
  {
    plVec2 vCanvasPos;
    float fDistance = 0.0f;

    // straight at the centre from 2 m in front
    PL_TEST_BOOL(pCanvas->IntersectRay(nullptr, plVec3(2.0f, 0.0f, 1.5f), plVec3(-1.0f, 0.0f, 0.0f), vCanvasPos, fDistance));
    PL_TEST_VEC2(vCanvasPos, plVec2(140.0f, 112.0f), 0.01f);
    PL_TEST_FLOAT(fDistance, 2.0f, 0.0001f);

    // 10 cm to the camera's right (-Y) and 5 cm up
    PL_TEST_BOOL(pCanvas->IntersectRay(nullptr, plVec3(2.0f, -0.1f, 1.55f), plVec3(-1.0f, 0.0f, 0.0f), vCanvasPos, fDistance));
    PL_TEST_VEC2(vCanvasPos, plVec2(140.0f + 56.0f, 112.0f - 28.0f), 0.01f);

    // beside the panel, and pointing away from it
    PL_TEST_BOOL(!pCanvas->IntersectRay(nullptr, plVec3(2.0f, 1.0f, 1.5f), plVec3(-1.0f, 0.0f, 0.0f), vCanvasPos, fDistance));
    PL_TEST_BOOL(!pCanvas->IntersectRay(nullptr, plVec3(2.0f, 0.0f, 1.5f), plVec3(1.0f, 0.0f, 0.0f), vCanvasPos, fDistance));
  }

  PL_TEST_BLOCK(plTestBlock::Enabled, "Pointer ray message")
  {
    plMsgUiPointerRay msg;
    msg.m_vStart = plVec3(2.0f, 0.0f, 1.5f);
    msg.m_vDirection = plVec3(-1.0f, 0.0f, 0.0f);
    pCanvas->OnMsgUiPointerRay(msg);
    PL_TEST_BOOL(msg.m_bHit);
    PL_TEST_VEC2(msg.m_vCanvasPos, plVec2(140.0f, 112.0f), 0.01f);

    // past Reach (4 m by default) along the ray
    msg.m_vStart = plVec3(6.0f, 0.0f, 1.5f);
    pCanvas->OnMsgUiPointerRay(msg);
    PL_TEST_BOOL(!msg.m_bHit);
  }

  PL_TEST_BLOCK(plTestBlock::Enabled, "Distance fade")
  {
    PL_TEST_FLOAT(pCanvas->ComputeDistanceFade(1000.0f), 1.0f, 0.0001f); // no Max Distance: always drawn

    pCanvas->SetMaxDistance(40.0f);
    PL_TEST_FLOAT(pCanvas->ComputeDistanceFade(39.0f), 1.0f, 0.0001f);
    PL_TEST_FLOAT(pCanvas->ComputeDistanceFade(40.0f), 0.0f, 0.0001f);

    pCanvas->SetFadeDistance(5.0f);
    PL_TEST_FLOAT(pCanvas->ComputeDistanceFade(30.0f), 1.0f, 0.0001f);
    PL_TEST_FLOAT(pCanvas->ComputeDistanceFade(37.5f), 0.5f, 0.0001f);
    PL_TEST_FLOAT(pCanvas->ComputeDistanceFade(50.0f), 0.0f, 0.0001f);

    pCanvas->SetMaxDistance(0.0f);
    pCanvas->SetFadeDistance(0.0f);
  }

  PL_TEST_BLOCK(plTestBlock::Enabled, "Constant screen size")
  {
    pCanvas->SetConstantScreenSize(true);

    auto panelWidth = [&](const plCamera& camera)
    {
      const plMat4 canvasToWorld = pCanvas->ComputeCanvasToWorld(&camera);
      return (canvasToWorld.TransformPosition(plVec3(280.0f, 0.0f, 0.0f)) - canvasToWorld.TransformPosition(plVec3::MakeZero())).GetLength();
    };

    // orthographic: a canvas px is the view height over the reference height
    plCamera ortho;
    ortho.SetCameraMode(plCameraMode::OrthoFixedHeight, 2.0f, 0.1f, 100.0f);
    ortho.LookAt(plVec3(5.0f, 0.0f, 1.5f), plVec3(0.0f, 0.0f, 1.5f), plVec3(0, 0, 1));
    PL_TEST_FLOAT(panelWidth(ortho), 280.0f * 2.0f / 1080.0f, 0.0001f);

    // fixed width: the view height comes from the width and the view's aspect
    plCamera orthoWide;
    orthoWide.SetCameraMode(plCameraMode::OrthoFixedWidth, 4.0f, 0.1f, 100.0f);
    orthoWide.LookAt(plVec3(5.0f, 0.0f, 1.5f), plVec3(0.0f, 0.0f, 1.5f), plVec3(0, 0, 1));
    const plMat4 wideToWorld = pCanvas->ComputeCanvasToWorld(&orthoWide, 2.0f);
    const float fWideWidth = (wideToWorld.TransformPosition(plVec3(280.0f, 0.0f, 0.0f)) - wideToWorld.TransformPosition(plVec3::MakeZero())).GetLength();
    PL_TEST_FLOAT(fWideWidth, 280.0f * 2.0f / 1080.0f, 0.0001f);

    // perspective: twice as far, twice as large in the world
    plCamera closeCamera;
    closeCamera.SetCameraMode(plCameraMode::PerspectiveFixedFovY, 60.0f, 0.1f, 100.0f);
    closeCamera.LookAt(plVec3(5.0f, 0.0f, 1.5f), plVec3(0.0f, 0.0f, 1.5f), plVec3(0, 0, 1));
    plCamera farCamera;
    farCamera.SetCameraMode(plCameraMode::PerspectiveFixedFovY, 60.0f, 0.1f, 100.0f);
    farCamera.LookAt(plVec3(10.0f, 0.0f, 1.5f), plVec3(0.0f, 0.0f, 1.5f), plVec3(0, 0, 1));
    PL_TEST_FLOAT(panelWidth(farCamera) / panelWidth(closeCamera), 2.0f, 0.001f);

    // off again: the authored size and density
    pCanvas->SetConstantScreenSize(false);
    PL_TEST_FLOAT(panelWidth(farCamera), 0.5f, 0.0001f);
  }
}
