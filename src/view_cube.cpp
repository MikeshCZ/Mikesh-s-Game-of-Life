#include "view_cube.hpp"
#include "camera_controller.hpp"
#include <algorithm>
#include <cmath>
#include <raymath.h>
#include <rlgl.h>

#include "raygui.h"

namespace
{
constexpr float CubeSize = 140.0f;   // on screen (logical pixels)
constexpr float Margin = 14.0f;      // from the right edge
constexpr float TopBar = 28.0f;      // height of the HUD bar above
constexpr float ButtonHeight = 22.0f;
constexpr float Split = 0.6f;        // edge / corner zones of a face
constexpr float DragSpeed = 0.01f;   // radians per pixel
constexpr int LabelWidth = 192;
constexpr int LabelHeight = 96;
constexpr float AxisLength = 2.45f;  // from the corner (-1, -1, -1)
constexpr float ViewHeight = 4.3f;   // cube units visible in the texture

// Faces: normal, text right, text up (right x up == normal)
struct Face
{
  Vector3 normal;
  Vector3 right;
  Vector3 up;
  const char *label;
};
const Face Faces[6] = {
  { { 1, 0, 0 }, { 0, 0, -1 }, { 0, 1, 0 }, "RIGHT" },
  { { -1, 0, 0 }, { 0, 0, 1 }, { 0, 1, 0 }, "LEFT" },
  { { 0, 1, 0 }, { 1, 0, 0 }, { 0, 0, -1 }, "TOP" },
  { { 0, -1, 0 }, { 1, 0, 0 }, { 0, 0, 1 }, "BOTTOM" },
  { { 0, 0, 1 }, { 1, 0, 0 }, { 0, 1, 0 }, "FRONT" },
  { { 0, 0, -1 }, { -1, 0, 0 }, { 0, 1, 0 }, "BACK" },
};

Color
Style (int property)
{
  return GetColor (static_cast<unsigned int> (GuiGetStyle (DEFAULT, property)));
}

Color
Mix (Color a, Color b, float t)
{
  auto channel = [t] (unsigned char x, unsigned char y) {
    return static_cast<unsigned char> (x + (y - x) * t);
  };
  return { channel (a.r, b.r), channel (a.g, b.g), channel (a.b, b.b),
           channel (a.a, b.a) };
}

// Point on a face: normal * offset + right * u + up * v
Vector3
FacePoint (const Face &f, float u, float v, float offset)
{
  return { f.normal.x * offset + f.right.x * u + f.up.x * v,
           f.normal.y * offset + f.right.y * u + f.up.y * v,
           f.normal.z * offset + f.right.z * u + f.up.z * v };
}

void
Vertex (Vector3 p)
{
  rlVertex3f (p.x, p.y, p.z);
}

// Counter-clockwise seen from outside
void
FaceQuad (const Face &f, float u0, float v0, float u1, float v1, float offset,
          Color color)
{
  rlColor4ub (color.r, color.g, color.b, color.a);
  Vertex (FacePoint (f, u0, v0, offset));
  Vertex (FacePoint (f, u1, v0, offset));
  Vertex (FacePoint (f, u1, v1, offset));
  Vertex (FacePoint (f, u0, v1, offset));
}

bool
SameRegion (Vector3 a, Vector3 b)
{
  return std::fabs (a.x - b.x) < 0.5f && std::fabs (a.y - b.y) < 0.5f
         && std::fabs (a.z - b.z) < 0.5f;
}
}

void
ViewCube::Load ()
{
  font = GuiGetFont ();
  // Face labels, white (tinted when drawn)
  for (int i = 0; i < 6; i++)
    {
      labels[i] = LoadRenderTexture (LabelWidth, LabelHeight);
      BeginTextureMode (labels[i]);
      // Transparent white: the mipmaps then fade the text out instead of
      // darkening it
      ClearBackground ({ 255, 255, 255, 0 });
      const float base = static_cast<float> (font.baseSize);
      Vector2 size = MeasureTextEx (font, Faces[i].label, base, 1.0f);
      // Whole pixel scale keeps the pixel font crisp
      float scale = std::clamp (std::floor ((LabelWidth - 24.0f) / size.x),
                                1.0f, 4.0f);
      size = Vector2Scale (size, scale);
      // Drawn twice, one pixel apart: heavier strokes survive the
      // downscaling better
      for (int k = 0; k < 2; k++)
        DrawTextEx (font, Faces[i].label,
                    { (LabelWidth - size.x) * 0.5f + k,
                      (LabelHeight - size.y) * 0.5f },
                    base * scale, scale, WHITE);
      EndTextureMode ();
      // Shown much smaller than drawn: mipmaps keep the text readable
      GenTextureMipmaps (&labels[i].texture);
      SetTextureFilter (labels[i].texture, TEXTURE_FILTER_TRILINEAR);
    }
}

void
ViewCube::Unload ()
{
  for (RenderTexture2D &label : labels)
    {
      if (label.id)
        UnloadRenderTexture (label);
      label = {};
    }
  if (target.id)
    UnloadRenderTexture (target);
  target = {};
}

Rectangle
ViewCube::CubeBounds () const
{
  return { static_cast<float> (GetScreenWidth ()) - CubeSize - Margin,
           TopBar + 12.0f, CubeSize, CubeSize };
}

Rectangle
ViewCube::ButtonBounds () const
{
  Rectangle cube = CubeBounds ();
  return { cube.x + 8.0f, cube.y + cube.height + 4.0f, cube.width - 16.0f,
           ButtonHeight };
}

Vector2
ViewCube::PointInCube (Vector2 relative) const
{
  Rectangle cube = CubeBounds ();
  return { cube.x + relative.x * cube.width, cube.y + relative.y * cube.height };
}

bool
ViewCube::WantsMouse (Vector2 mouse) const
{
  return pressed || CheckCollisionPointRec (mouse, CubeBounds ())
         || CheckCollisionPointRec (mouse, ButtonBounds ());
}

Camera3D
ViewCube::CubeCamera (const Camera3D &view) const
{
  Vector3 forward = Vector3Normalize (Vector3Subtract (view.target, view.position));
  Camera3D camera{};
  const float distance = 9.0f;
  camera.position = Vector3Scale (forward, -distance);
  camera.target = { 0, 0, 0 };
  camera.up = view.up;
  if (view.projection == CAMERA_ORTHOGRAPHIC)
    {
      camera.projection = CAMERA_ORTHOGRAPHIC;
      camera.fovy = ViewHeight;
    }
  else
    {
      camera.projection = CAMERA_PERSPECTIVE;
      camera.fovy = 2.0f * std::atan (0.5f * ViewHeight / distance) * RAD2DEG;
    }
  return camera;
}

bool
ViewCube::Pick (Vector2 mouse, const Camera3D &view, Vector3 &region) const
{
  Rectangle bounds = CubeBounds ();
  if (!CheckCollisionPointRec (mouse, bounds))
    return false;
  Ray ray = GetScreenToWorldRayEx ({ mouse.x - bounds.x, mouse.y - bounds.y },
                                   CubeCamera (view),
                                   static_cast<int> (bounds.width),
                                   static_cast<int> (bounds.height));
  RayCollision hit = GetRayCollisionBox (ray, { { -1, -1, -1 }, { 1, 1, 1 } });
  if (!hit.hit)
    return false;
  // The face, plus the edges or the corner when near them
  const float p[3] = { hit.point.x, hit.point.y, hit.point.z };
  const float n[3] = { hit.normal.x, hit.normal.y, hit.normal.z };
  float r[3];
  for (int a = 0; a < 3; a++)
    {
      if (std::fabs (n[a]) > 0.5f)
        r[a] = n[a] > 0.0f ? 1.0f : -1.0f;
      else
        r[a] = p[a] > Split ? 1.0f : (p[a] < -Split ? -1.0f : 0.0f);
    }
  region = { r[0], r[1], r[2] };
  return true;
}

void
ViewCube::Update (CameraController &camera, Vector2 mouse, bool mouseAllowed)
{
  const Camera3D view = camera.GetCamera ();
  hovering = mouseAllowed && !dragging && Pick (mouse, view, hover);

  if (mouseAllowed && IsMouseButtonPressed (MOUSE_BUTTON_LEFT)
      && CheckCollisionPointRec (mouse, CubeBounds ()))
    {
      pressed = true;
      dragging = false;
      pressPosition = mouse;
      lastMouse = mouse;
    }
  if (!pressed)
    return;

  if (IsMouseButtonDown (MOUSE_BUTTON_LEFT))
    {
      // Dragging turns the cube (and the scene) with the mouse
      if (!dragging && Vector2Distance (mouse, pressPosition) > 3.0f)
        dragging = true;
      if (dragging)
        {
          camera.Rotate ((mouse.x - lastMouse.x) * DragSpeed,
                         -(mouse.y - lastMouse.y) * DragSpeed);
        }
      lastMouse = mouse;
      return;
    }

  // Released: a click looks from the face, edge or corner under the mouse
  Vector3 region;
  if (!dragging && Pick (mouse, view, region))
    camera.ViewFrom (region);
  pressed = false;
  dragging = false;
}

void
ViewCube::DrawCube (const Camera3D &cubeCamera) const
{
  const Color background = Style (BACKGROUND_COLOR);
  const Color base = Style (BASE_COLOR_NORMAL);
  const Color line = Style (BORDER_COLOR_NORMAL);
  const Color highlight = Style (BORDER_COLOR_FOCUSED);
  const Color text{ 225, 248, 255, 255 };
  const Color textOnHighlight = background;
  const Vector3 light = Vector3Normalize ({ 0.3f, 1.0f, 0.6f });

  BeginMode3D (cubeCamera);

  // Faces: a line colored plate with the 9 zones inset on it
  rlBegin (RL_QUADS);
  for (const Face &f : Faces)
    {
      float shade = 0.2f + 0.8f * std::max (Vector3DotProduct (f.normal, light), 0.0f);
      FaceQuad (f, -1.0f, -1.0f, 1.0f, 1.0f, 1.0f, Fade (line, 0.9f));
      const float edges[4] = { -1.0f, -Split, Split, 1.0f };
      for (int i = 0; i < 3; i++)
        for (int j = 0; j < 3; j++)
          {
            Vector3 zone = FacePoint (f, static_cast<float> (i - 1),
                                      static_cast<float> (j - 1), 1.0f);
            bool lit = hovering && SameRegion (zone, hover);
            Color c = lit ? highlight
                          : Mix (Mix (background, base, 0.55f), line,
                                 0.05f + 0.25f * shade);
            const float inset = 0.03f;
            FaceQuad (f, edges[i] + inset, edges[j] + inset,
                      edges[i + 1] - inset, edges[j + 1] - inset, 1.004f, c);
          }
    }
  rlEnd ();

  // Labels
  for (int k = 0; k < 6; k++)
    {
      const Face &f = Faces[k];
      bool lit = hovering && SameRegion (f.normal, hover);
      Color c = lit ? textOnHighlight : text;
      rlSetTexture (labels[k].texture.id);
      rlBegin (RL_QUADS);
      rlColor4ub (c.r, c.g, c.b, c.a);
      const float w = 0.62f;
      const float h = w * LabelHeight / LabelWidth;
      rlTexCoord2f (0.0f, 0.0f);
      Vertex (FacePoint (f, -w, -h, 1.008f));
      rlTexCoord2f (1.0f, 0.0f);
      Vertex (FacePoint (f, w, -h, 1.008f));
      rlTexCoord2f (1.0f, 1.0f);
      Vertex (FacePoint (f, w, h, 1.008f));
      rlTexCoord2f (0.0f, 1.0f);
      Vertex (FacePoint (f, -w, h, 1.008f));
      rlEnd ();
      rlSetTexture (0);
    }

  // Axes from the left bottom back corner
  const Vector3 origin{ -1.0f, -1.0f, -1.0f };
  const float length = AxisLength;
  DrawCylinderEx (origin, { origin.x + length, origin.y, origin.z }, 0.045f,
                  0.045f, 8, { 235, 80, 90, 255 });
  DrawCylinderEx (origin, { origin.x, origin.y + length, origin.z }, 0.045f,
                  0.045f, 8, { 120, 220, 90, 255 });
  DrawCylinderEx (origin, { origin.x, origin.y, origin.z + length }, 0.045f,
                  0.045f, 8, { 80, 150, 255, 255 });
  EndMode3D ();
}

void
ViewCube::Draw (const Camera3D &view, CameraController &camera,
                bool &resetView)
{
  const Rectangle bounds = CubeBounds ();
  const float scale = GetWindowScaleDPI ().x;
  const int pixels = std::max (1, static_cast<int> (std::lround (CubeSize * scale)));
  if (target.id == 0 || target.texture.width != pixels)
    {
      if (target.id)
        UnloadRenderTexture (target);
      target = LoadRenderTexture (pixels, pixels);
      SetTextureFilter (target.texture, TEXTURE_FILTER_BILINEAR);
    }

  const Camera3D cubeCamera = CubeCamera (view);
  // Draw into the texture (the batch must not carry over between targets)
  rlDrawRenderBatchActive ();
  BeginTextureMode (target);
  ClearBackground (BLANK);
  DrawCube (cubeCamera);
  EndTextureMode ();

  DrawTexturePro (target.texture,
                  { 0, 0, static_cast<float> (pixels), -static_cast<float> (pixels) },
                  bounds, { 0, 0 }, 0.0f, Fade (WHITE, 0.94f));

  // Axis names at the tips
  const float length = AxisLength;
  const struct
  {
    Vector3 tip;
    const char *name;
    Color color;
  } axes[3] = {
    { { -1.0f + length + 0.25f, -1.0f, -1.0f }, "X", { 255, 110, 120, 255 } },
    { { -1.0f, -1.0f + length + 0.25f, -1.0f }, "Y", { 140, 235, 110, 255 } },
    { { -1.0f, -1.0f, -1.0f + length + 0.25f }, "Z", { 110, 170, 255, 255 } },
  };
  const float textSize = static_cast<float> (font.baseSize);
  for (const auto &axis : axes)
    {
      Vector2 p = GetWorldToScreenEx (axis.tip, cubeCamera,
                                      static_cast<int> (bounds.width),
                                      static_cast<int> (bounds.height));
      Vector2 size = MeasureTextEx (font, axis.name, textSize, 1.0f);
      DrawTextEx (font, axis.name,
                  { bounds.x + p.x - size.x * 0.5f, bounds.y + p.y - size.y * 0.5f },
                  textSize, 1.0f, axis.color);
    }

  // Home view, perspective / orthographic
  Rectangle buttons = ButtonBounds ();
  const float gap = 4.0f;
  const float homeWidth = 30.0f;
  if (GuiButton ({ buttons.x, buttons.y, homeWidth, buttons.height }, "#185#"))
    resetView = true;
  if (GuiButton ({ buttons.x + homeWidth + gap, buttons.y,
                   buttons.width - homeWidth - gap, buttons.height },
                 camera.Orthographic () ? "ORTHO" : "PERSP"))
    camera.SetOrthographic (!camera.Orthographic ());
}
