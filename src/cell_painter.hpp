#pragma once
#include "world.hpp"
#include <raylib.h>
#include <vector>

// Drawing and erasing cells with the mouse.
//
// Left click adds a cell on the face under the cursor, Shift + left click
// removes the cell under the cursor. While the button is held the cursor
// paints along the plane picked by the first click, so the strokes stay flat
// instead of piling up towards the camera. Without any cell under the cursor
// new cells go onto the section plane (when a section is shown) or onto the
// middle plane of the grid facing the camera.
class CellPainter
{
public:
  // Process the mouse for this frame and apply the edits to the world.
  // mouseAllowed == false (cursor over the UI, camera control) cancels.
  void Update (const Camera3D &camera, World &world, Vector3 gridOrigin,
               float cellSize, bool mouseAllowed);

  // Wireframe box at the target cell, call between BeginMode3D/EndMode3D
  void DrawPreview (Vector3 gridOrigin, float cellSize) const;

  bool IsPainting () const { return painting; }

  // Testing aid: replace the left mouse button by a scripted state
  // (-1 = real mouse, 0 = up, 1 = held down)
  void SimulateButton (int state) { simulated = state; }

private:
  // Cell where the ray crosses the plane axis = layer (grid coordinates)
  static bool PlaneCell (Vector3 origin, Vector3 dir, int axis, int layer,
                         int cell[3]);

  bool painting = false;
  bool erasing = false;
  int axis = 0;  // locked plane while painting
  int layer = 0;
  int last[3] = { -1, -1, -1 };

  bool hasPreview = false;
  bool previewErase = false;
  int preview[3] = { 0, 0, 0 };
  int simulated = -1;
  bool simulatedWasDown = false;
  std::vector<CellEdit> edits;
};
