#pragma once

/// \brief The UI document's panels in the engine shell.
///
/// The shell shows a UI document's canvas, its properties and the panels and rows its window declares by itself
/// (plEngineAssetDocumentContentProvider); this provider puts the canvas's rulers and status row along the edges of the
/// view and arranges the panels: Hierarchy and Palette on the left, property and layout tabs on the right,
/// and Animations, Bindings and States below the canvas. The UI font window's
/// preview goes below its properties.
namespace plUiDocumentShellPanels
{
  void Register();
  void Unregister();
} // namespace plUiDocumentShellPanels
