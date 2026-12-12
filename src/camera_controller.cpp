#include "camera_controller.hpp"
#include <algorithm>
#include <cmath>
#include <raymath.h>

namespace
{
constexpr float MaxPitch = 89.0f * DEG2RAD;
constexpr float LookSpeed = 0.0035f; // radians per pixel

Vector3
DirectionFrom (float yaw, float pitch)
{
  return { std::cos (pitch) * std::cos (yaw), std::sin (pitch),
           std::cos (pitch) * std::sin (yaw) };
}
}

void
CameraController::Setup (Vector3 center, float size)
{
  sceneCenter = center;
  sceneSize = size;
  flySpeed = size * 0.35f;
  ResetView ();
}

void
CameraController::ResetView ()
{
  mode = ViewMode::Orbit;
  pivot = sceneCenter;
  distance = sceneSize * 1.9f;
  yaw = -2.2f;
  pitch = -0.38f;
  velocity = { 0, 0, 0 };
  position = Vector3Subtract (pivot, Vector3Scale (Forward (), distance));
}

void
CameraController::SetBounds (Vector3 min, Vector3 max)
{
  hasBounds = true;
  boundsMin = min;
  boundsMax = max;
}

float
CameraController::EffectiveDistance () const
{
  if (!hasBounds)
    return distance;
  // Ray from the pivot backwards to the eye: where does it leave the box?
  Vector3 back = Vector3Negate (Forward ());
  float limit = distance;
  const float p[3] = { pivot.x, pivot.y, pivot.z };
  const float d[3] = { back.x, back.y, back.z };
  const float lo[3] = { boundsMin.x, boundsMin.y, boundsMin.z };
  const float hi[3] = { boundsMax.x, boundsMax.y, boundsMax.z };
  for (int a = 0; a < 3; a++)
    {
      if (std::fabs (d[a]) < 1e-5f)
        continue;
      float t = ((d[a] > 0.0f ? hi[a] : lo[a]) - p[a]) / d[a];
      limit = std::min (limit, std::max (t, 0.1f));
    }
  return limit;
}

Vector3
CameraController::Forward () const
{
  return DirectionFrom (yaw, pitch);
}

Vector3
CameraController::Position () const
{
  if (mode == ViewMode::Orbit)
    {
      return Vector3Subtract (pivot,
                              Vector3Scale (Forward (), EffectiveDistance ()));
    }
  return position;
}

Camera3D
CameraController::GetCamera () const
{
  Camera3D camera{};
  camera.position = Position ();
  camera.target = Vector3Add (camera.position, Forward ());
  camera.up = { 0.0f, 1.0f, 0.0f };
  camera.fovy = fovy;
  camera.projection = CAMERA_PERSPECTIVE;
  return camera;
}

void
CameraController::SetMode (ViewMode newMode)
{
  if (newMode == mode)
    {
      return;
    }
  if (newMode == ViewMode::Fly)
    {
      // Keep the exact view, just start flying from the orbit eye
      position = Position ();
      distance = EffectiveDistance ();
      velocity = { 0, 0, 0 };
    }
  else
    {
      // Orbit around the point we are looking at, at the distance of the
      // scene center, so the view does not jump
      float d = Vector3Distance (position, sceneCenter);
      distance = std::max (d, sceneSize * 0.1f);
      pivot = Vector3Add (position, Vector3Scale (Forward (), distance));
    }
  mode = newMode;
}

void
CameraController::ToggleMode ()
{
  SetMode (mode == ViewMode::Orbit ? ViewMode::Fly : ViewMode::Orbit);
}

void
CameraController::Update (float dt, bool mouseAllowed, bool keyboardAllowed,
                          bool wheelAllowed)
{
  // Right mouse button grabs the mouse for looking around / orbiting
  bool shift = IsKeyDown (KEY_LEFT_SHIFT) || IsKeyDown (KEY_RIGHT_SHIFT);
  if (!looking && !panning && mouseAllowed
      && IsMouseButtonPressed (MOUSE_BUTTON_RIGHT))
    {
      if (mode == ViewMode::Orbit && shift)
        {
          panning = true;
        }
      else
        {
          looking = true;
          DisableCursor ();
          skipMouseDelta = true; // the first delta after locking jumps
        }
    }
  if (!panning && mouseAllowed && mode == ViewMode::Orbit
      && IsMouseButtonPressed (MOUSE_BUTTON_MIDDLE))
    {
      panning = true;
    }
  if (looking && !IsMouseButtonDown (MOUSE_BUTTON_RIGHT))
    {
      looking = false;
      EnableCursor ();
    }
  if (panning && !IsMouseButtonDown (MOUSE_BUTTON_RIGHT)
      && !IsMouseButtonDown (MOUSE_BUTTON_MIDDLE))
    {
      panning = false;
    }

  Vector2 mouseDelta = GetMouseDelta ();
  if (skipMouseDelta)
    {
      mouseDelta = { 0, 0 };
      skipMouseDelta = false;
    }
  float wheel = (mouseAllowed && wheelAllowed) ? GetMouseWheelMove () : 0.0f;

  if (mode == ViewMode::Orbit)
    {
      UpdateOrbit (dt, mouseDelta, wheel, mouseAllowed);
    }
  else
    {
      UpdateFly (dt, mouseDelta, wheel, mouseAllowed, keyboardAllowed);
    }
}

void
CameraController::UpdateOrbit (float dt, Vector2 mouseDelta, float wheel,
                               bool mouse)
{
  if (looking)
    {
      float ySign = invertY ? -1.0f : 1.0f;
      yaw += mouseDelta.x * LookSpeed * sensitivity;
      pitch -= mouseDelta.y * LookSpeed * sensitivity * ySign;
    }
  else if (autoRotate)
    {
      yaw += dt * 0.12f;
    }
  pitch = std::clamp (pitch, -MaxPitch, MaxPitch);

  if (panning && mouse)
    {
      Vector3 forward = Forward ();
      Vector3 right = Vector3Normalize (
          Vector3CrossProduct (forward, { 0.0f, 1.0f, 0.0f }));
      Vector3 up = Vector3CrossProduct (right, forward);
      float k = distance * 0.0016f;
      pivot = Vector3Add (pivot, Vector3Scale (right, -mouseDelta.x * k));
      pivot = Vector3Add (pivot, Vector3Scale (up, mouseDelta.y * k));
      if (hasBounds)
        pivot = Vector3Clamp (pivot, boundsMin, boundsMax);
    }

  if (wheel != 0.0f)
    {
      distance *= std::pow (0.88f, wheel);
      distance = std::clamp (distance, sceneSize * 0.05f, sceneSize * 8.0f);
    }
}

void
CameraController::UpdateFly (float dt, Vector2 mouseDelta, float wheel,
                             bool mouse, bool keyboard)
{
  (void)mouse;
  if (looking)
    {
      float ySign = invertY ? -1.0f : 1.0f;
      yaw += mouseDelta.x * LookSpeed * sensitivity;
      pitch -= mouseDelta.y * LookSpeed * sensitivity * ySign;
      pitch = std::clamp (pitch, -MaxPitch, MaxPitch);
    }

  if (wheel != 0.0f)
    {
      flySpeed *= std::pow (1.2f, wheel);
      flySpeed = std::clamp (flySpeed, sceneSize * 0.01f, sceneSize * 5.0f);
    }

  Vector3 forward = Forward ();
  Vector3 right = Vector3Normalize (
      Vector3CrossProduct (forward, { 0.0f, 1.0f, 0.0f }));
  Vector3 wish{ 0, 0, 0 };
  if (keyboard)
    {
      if (IsKeyDown (KEY_W))
        wish = Vector3Add (wish, forward);
      if (IsKeyDown (KEY_S))
        wish = Vector3Subtract (wish, forward);
      if (IsKeyDown (KEY_D))
        wish = Vector3Add (wish, right);
      if (IsKeyDown (KEY_A))
        wish = Vector3Subtract (wish, right);
      if (IsKeyDown (KEY_E))
        wish.y += 1.0f;
      if (IsKeyDown (KEY_Q))
        wish.y -= 1.0f;
    }

  float speed = flySpeed;
  if (keyboard && (IsKeyDown (KEY_LEFT_SHIFT) || IsKeyDown (KEY_RIGHT_SHIFT)))
    speed *= 4.0f;
  if (keyboard
      && (IsKeyDown (KEY_LEFT_CONTROL) || IsKeyDown (KEY_RIGHT_CONTROL)))
    speed *= 0.25f;

  Vector3 target{ 0, 0, 0 };
  if (Vector3Length (wish) > 0.0f)
    {
      target = Vector3Scale (Vector3Normalize (wish), speed);
    }

  // Smooth acceleration and braking
  float blend = 1.0f - std::exp (-dt * 8.0f);
  velocity = Vector3Lerp (velocity, target, blend);
  position = Vector3Add (position, Vector3Scale (velocity, dt));
  if (hasBounds)
    position = Vector3Clamp (position, boundsMin, boundsMax);
}
