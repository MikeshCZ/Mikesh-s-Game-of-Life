#include "cell_painter.hpp"
#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <raymath.h>

bool
CellPainter::PlaneCell (Vector3 origin, Vector3 dir, int axis, int layer,
                        int cell[3])
{
  const float o[3] = { origin.x, origin.y, origin.z };
  const float d[3] = { dir.x, dir.y, dir.z };
  if (std::fabs (d[axis]) < 1e-6f)
    return false;
  float t = (layer + 0.5f - o[axis]) / d[axis];
  if (t <= 0.0f)
    return false;
  for (int a = 0; a < 3; a++)
    {
      cell[a] = static_cast<int> (std::floor (o[a] + d[a] * t));
    }
  cell[axis] = layer;
  return true;
}

void
CellPainter::Update (const Camera3D &camera, World &world, Vector3 gridOrigin,
                     float cellSize, bool mouseAllowed)
{
  hasPreview = false;
  if (!mouseAllowed)
    {
      painting = false;
      return;
    }

  const bool erase = IsKeyDown (KEY_LEFT_SHIFT) || IsKeyDown (KEY_RIGHT_SHIFT);
  bool buttonDown = IsMouseButtonDown (MOUSE_BUTTON_LEFT);
  bool buttonPressed = IsMouseButtonPressed (MOUSE_BUTTON_LEFT);
  if (simulated >= 0)
    {
      buttonDown = simulated == 1;
      buttonPressed = buttonDown && !simulatedWasDown;
      simulatedWasDown = buttonDown;
    }
  Ray ray = GetScreenToWorldRay (GetMousePosition (), camera);
  // Ray in grid coordinates: one unit = one cell
  Vector3 origin = Vector3Scale (Vector3Subtract (ray.position, gridOrigin),
                                 1.0f / cellSize);
  Vector3 dir = ray.direction;
  const int n = world.Size ();

  edits.clear ();

  if (!painting)
    {
      // Find the target cell and the plane a stroke would follow
      int target[3];
      int targetAxis = 0;
      bool valid = false;
      CellHit hit;
      bool hasHit = world.Raycast (origin, dir, static_cast<float> (n) * 4.0f,
                                   hit);
      if (hasHit)
        {
          for (int a = 0; a < 3; a++)
            if (hit.normal[a] != 0)
              targetAxis = a;
          const int *cell = erase ? hit.cell : hit.previous;
          if (world.IsInside (cell[0], cell[1], cell[2]))
            {
              for (int a = 0; a < 3; a++)
                target[a] = cell[a];
              valid = true;
            }
        }
      if (!valid && !erase)
        {
          // Empty space: section plane or the middle plane facing us
          const Section &section = world.GetSection ();
          int planeLayer = n / 2;
          if (world.IsPlanar ())
            {
              // The 2D game: its only (horizontal) layer
              targetAxis = 1;
              planeLayer = 0;
            }
          else if (section.mode != SectionMode::Off)
            {
              targetAxis = section.axis;
              planeLayer = std::clamp (section.position, 0, n - 1);
            }
          else
            {
              const float f[3] = { std::fabs (dir.x), std::fabs (dir.y),
                                   std::fabs (dir.z) };
              targetAxis = (f[0] > f[1] && f[0] > f[2]) ? 0 : (f[1] > f[2] ? 1 : 2);
            }
          valid = PlaneCell (origin, dir, targetAxis, planeLayer, target)
                  && world.IsInside (target[0], target[1], target[2]);
        }

      if (valid)
        {
          hasPreview = true;
          previewErase = erase;
          for (int a = 0; a < 3; a++)
            preview[a] = target[a];

          if (buttonPressed)
            {
              painting = true;
              erasing = erase;
              axis = targetAxis;
              layer = target[targetAxis];
              for (int a = 0; a < 3; a++)
                last[a] = target[a];
              edits.push_back ({ target[0], target[1], target[2],
                                 static_cast<uint8_t> (erase ? 0 : 1) });
            }
        }
    }
  else
    {
      // Continue the stroke on the locked plane
      int cell[3];
      if (PlaneCell (origin, dir, axis, layer, cell)
          && world.IsInside (cell[0], cell[1], cell[2]))
        {
          hasPreview = true;
          previewErase = erasing;
          for (int a = 0; a < 3; a++)
            preview[a] = cell[a];
          bool moved = cell[0] != last[0] || cell[1] != last[1]
                       || cell[2] != last[2];
          if (moved)
            {
              // Fill the line from the last cell, the mouse can skip cells
              // between two frames
              int delta[3];
              int steps = 0;
              for (int a = 0; a < 3; a++)
                {
                  delta[a] = cell[a] - last[a];
                  steps = std::max (steps, std::abs (delta[a]));
                }
              for (int i = 1; i <= steps; i++)
                {
                  int c[3];
                  for (int a = 0; a < 3; a++)
                    c[a] = last[a]
                           + static_cast<int> (std::lround (
                               static_cast<float> (delta[a]) * i / steps));
                  uint8_t state = world.ShownState (c[0], c[1], c[2]);
                  if (erasing ? state != 0 : state == 0)
                    {
                      edits.push_back ({ c[0], c[1], c[2],
                                         static_cast<uint8_t> (erasing ? 0 : 1) });
                    }
                }
              for (int a = 0; a < 3; a++)
                last[a] = cell[a];
            }
        }
      if (!buttonDown)
        {
          painting = false;
        }
    }

  world.ApplyEdits (edits);
}

void
CellPainter::DrawPreview (Vector3 gridOrigin, float cellSize) const
{
  if (!hasPreview)
    return;
  Vector3 center{ gridOrigin.x + (preview[0] + 0.5f) * cellSize,
                  gridOrigin.y + (preview[1] + 0.5f) * cellSize,
                  gridOrigin.z + (preview[2] + 0.5f) * cellSize };
  Color color = previewErase ? Color{ 255, 90, 50, 255 }
                             : Color{ 90, 240, 255, 255 };
  DrawCubeWires (center, cellSize * 1.04f, cellSize * 1.04f, cellSize * 1.04f,
                 color);
  DrawCubeWires (center, cellSize * 0.7f, cellSize * 0.7f, cellSize * 0.7f,
                 Fade (color, 0.5f));
}
