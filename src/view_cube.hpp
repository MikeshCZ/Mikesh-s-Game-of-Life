#pragma once
#include <raylib.h>

class CameraController;

// Navigation cube in the top right corner, like in 3D modelling programs.
// It turns with the camera and shows where the front, top, ... of the
// laboratory are. A click on a face, an edge or a corner turns the view to
// look from there, dragging the cube rotates the orbit. Below it: the home
// view and the perspective / orthographic switch. Axes X, Y and Z start at
// one corner.
//
// Faces: front = +Z, back = -Z, right = +X, left = -X, top = +Y,
// bottom = -Y.
class ViewCube
{
public:
  // Call after the GUI theme is loaded (uses its font and colors)
  void Load ();
  void Unload ();

  // Is the mouse over the cube or its buttons, or is the cube being
  // dragged? (The 3D view should ignore the mouse then.)
  bool WantsMouse (Vector2 mouse) const;
  // Screen point at this relative position (0..1) in the cube's square
  Vector2 PointInCube (Vector2 relative) const;

  // Mouse handling, call before the camera update. mouseAllowed == false
  // when another window of the interface has the mouse.
  void Update (CameraController &camera, Vector2 mouse, bool mouseAllowed);

  // Draw in screen space after the 3D scene. view: the camera of the
  // scene. resetView is set when the home button was clicked.
  void Draw (const Camera3D &view, CameraController &camera, bool &resetView);

private:
  Rectangle CubeBounds () const;
  Rectangle ButtonBounds () const;
  // Camera looking at the cube (edge 2, centered at the origin) from the
  // direction the scene camera looks from
  Camera3D CubeCamera (const Camera3D &view) const;
  // Face, edge or corner under the mouse as a vector with components -1, 0
  // or 1 (e.g. (0, 0, 1) = front face, (1, 1, 0) = top right edge)
  bool Pick (Vector2 mouse, const Camera3D &view, Vector3 &region) const;
  void DrawCube (const Camera3D &cubeCamera) const;

  RenderTexture2D target{};
  RenderTexture2D labels[6]{};
  Font font{};

  bool hovering = false;
  Vector3 hover{ 0, 0, 0 };
  bool pressed = false; // left button went down on the cube
  bool dragging = false;
  Vector2 pressPosition{ 0, 0 };
  Vector2 lastMouse{ 0, 0 };
};
