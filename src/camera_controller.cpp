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
  BuildCinematicPath ();
  ResetView ();
}

void
CameraController::BuildCinematicPath ()
{
  // Key points relative to the scene (center + offset * size): a wide shot,
  // low over the glossy floor, around the cube, high above it, a close pass
  struct Key
  {
    Vector3 eye;
    Vector3 target;
  };
  static const Key keys[] = {
    { { 1.80f, 0.15f, 1.60f }, { 0.0f, 0.00f, 0.0f } },
    { { 1.25f, -0.47f, 1.85f }, { 0.0f, -0.10f, 0.0f } },
    { { -0.60f, -0.50f, 1.75f }, { 0.0f, -0.05f, 0.0f } },
    { { -1.75f, -0.10f, 0.60f }, { 0.0f, 0.00f, 0.0f } },
    { { -1.30f, 0.80f, -1.10f }, { 0.0f, -0.10f, 0.0f } },
    { { 0.30f, 1.05f, -0.40f }, { 0.0f, 0.00f, 0.05f } },
    { { 1.15f, 0.50f, -1.15f }, { 0.0f, 0.00f, 0.0f } },
    { { 0.78f, 0.02f, 0.55f }, { 0.0f, 0.05f, 0.0f } },
    { { 1.55f, -0.30f, 1.05f }, { 0.0f, 0.00f, 0.0f } },
  };
  pathEyes.clear ();
  pathTargets.clear ();
  for (const Key &k : keys)
    {
      pathEyes.push_back (Vector3Add (sceneCenter, Vector3Scale (k.eye, sceneSize)));
      pathTargets.push_back (
          Vector3Add (sceneCenter, Vector3Scale (k.target, sceneSize)));
    }
  // Segment lengths for (almost) constant speed
  pathLengths.assign (1, 0.0f);
  const size_t count = pathEyes.size ();
  for (size_t i = 0; i < count; i++)
    {
      float length = Vector3Distance (pathEyes[i], pathEyes[(i + 1) % count]);
      pathLengths.push_back (pathLengths.back () + length);
    }
  // A full loop in about 75 seconds
  pathSpeed = pathLengths.back () / 75.0f;
}

namespace
{
Vector3
CatmullRom (Vector3 p0, Vector3 p1, Vector3 p2, Vector3 p3, float t)
{
  float t2 = t * t;
  float t3 = t2 * t;
  auto axis = [&] (float a, float b, float c, float d) {
    return 0.5f * (2.0f * b + (-a + c) * t + (2.0f * a - 5.0f * b + 4.0f * c - d) * t2
                   + (-a + 3.0f * b - 3.0f * c + d) * t3);
  };
  return { axis (p0.x, p1.x, p2.x, p3.x), axis (p0.y, p1.y, p2.y, p3.y),
           axis (p0.z, p1.z, p2.z, p3.z) };
}
}

void
CameraController::CinematicPose (float distance, Vector3 &eye,
                                 Vector3 &target) const
{
  const int count = static_cast<int> (pathEyes.size ());
  const float total = pathLengths.back ();
  distance = std::fmod (distance, total);
  if (distance < 0.0f)
    distance += total;
  int segment = 0;
  while (segment < count - 1 && pathLengths[segment + 1] < distance)
    segment++;
  float length = pathLengths[segment + 1] - pathLengths[segment];
  float t = length > 0.0f ? (distance - pathLengths[segment]) / length : 0.0f;
  auto at = [&] (const std::vector<Vector3> &points, int offset) {
    return points[(segment + offset + count) % count];
  };
  eye = CatmullRom (at (pathEyes, -1), at (pathEyes, 0), at (pathEyes, 1),
                    at (pathEyes, 2), t);
  target = CatmullRom (at (pathTargets, -1), at (pathTargets, 0),
                       at (pathTargets, 1), at (pathTargets, 2), t);
}

void
CameraController::AdoptPose (Vector3 eye, Vector3 target)
{
  Vector3 dir = Vector3Normalize (Vector3Subtract (target, eye));
  pitch = std::asin (std::clamp (dir.y, -1.0f, 1.0f));
  yaw = std::atan2 (dir.z, dir.x);
  position = eye;
  velocity = { 0, 0, 0 };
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

void
CameraController::SetOrbitSphere (Vector3 center, float radius)
{
  hasSphere = true;
  sphereCenter = center;
  sphereRadius = radius;
}

Vector3
CameraController::ClampToSphere (Vector3 point) const
{
  if (!hasSphere)
    return point;
  Vector3 offset = Vector3Subtract (point, sphereCenter);
  float length = Vector3Length (offset);
  if (length <= sphereRadius)
    return point;
  return Vector3Add (sphereCenter, Vector3Scale (offset, sphereRadius / length));
}

float
CameraController::EffectiveDistance () const
{
  Vector3 back = Vector3Negate (Forward ());
  float limit = distance;
  if (hasSphere)
    {
      // Ray from the pivot backwards to the eye: where does it leave the
      // sphere? (|m + t * back| = r, m = pivot - center). A pivot outside
      // the sphere (after free flight into a corner) keeps just the box.
      Vector3 m = Vector3Subtract (pivot, sphereCenter);
      float b = Vector3DotProduct (m, back);
      float c = Vector3DotProduct (m, m) - sphereRadius * sphereRadius;
      if (c <= 0.0f)
        {
          float t = -b + std::sqrt (b * b - c);
          limit = std::min (limit, std::max (t, 0.1f));
        }
    }
  if (!hasBounds)
    return limit;
  // ... and where does it leave the box (floor and ceiling)?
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
  if (mode == ViewMode::Cinematic)
    return cinematicEye;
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
  camera.target = mode == ViewMode::Cinematic
                      ? cinematicTarget
                      : Vector3Add (camera.position, Forward ());
  camera.up = { 0.0f, 1.0f, 0.0f };
  // The cinematic path was framed for 50 degrees at the default 60
  camera.fovy = mode == ViewMode::Cinematic ? fovy * (50.0f / 60.0f) : fovy;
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
  if (mode == ViewMode::Cinematic)
    {
      // Continue from where the flight is now
      AdoptPose (cinematicEye, cinematicTarget);
    }
  if (newMode == ViewMode::Cinematic)
    {
      // Start at the key point nearest to the current eye and blend in
      Camera3D current = GetCamera ();
      blendEye = current.position;
      blendTarget = current.target;
      blend = 0.0f;
      float best = 1e30f;
      for (size_t i = 0; i < pathEyes.size (); i++)
        {
          float d = Vector3Distance (pathEyes[i], current.position);
          if (d < best)
            {
              best = d;
              pathDistance = pathLengths[i];
            }
        }
      cinematicEye = blendEye;
      cinematicTarget = blendTarget;
    }
  else if (newMode == ViewMode::Fly)
    {
      // Keep the exact view, just start flying from the orbit eye
      position = Position ();
      distance = EffectiveDistance ();
      velocity = { 0, 0, 0 };
    }
  else if (mode != ViewMode::Cinematic || newMode == ViewMode::Orbit)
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
  switch (mode)
    {
    case ViewMode::Orbit:
      SetMode (ViewMode::Fly);
      break;
    case ViewMode::Fly:
      SetMode (ViewMode::Cinematic);
      break;
    default:
      SetMode (ViewMode::Orbit);
      break;
    }
}

void
CameraController::UpdateCinematic (float dt, bool mouse, bool keyboard)
{
  // Any attempt to steer hands the camera over to free flight
  bool steer = (mouse && IsMouseButtonPressed (MOUSE_BUTTON_RIGHT))
               || (keyboard
                   && (IsKeyDown (KEY_W) || IsKeyDown (KEY_A) || IsKeyDown (KEY_S)
                       || IsKeyDown (KEY_D) || IsKeyDown (KEY_E)
                       || IsKeyDown (KEY_Q)));
  if (steer)
    {
      SetMode (ViewMode::Fly);
      return;
    }

  pathDistance += pathSpeed * dt;
  Vector3 eye;
  Vector3 target;
  CinematicPose (pathDistance, eye, target);
  if (blend < 1.0f)
    {
      blend = std::min (blend + dt / 2.5f, 1.0f);
      float t = blend * blend * (3.0f - 2.0f * blend);
      eye = Vector3Lerp (blendEye, eye, t);
      target = Vector3Lerp (blendTarget, target, t);
    }
  if (hasBounds)
    eye = Vector3Clamp (eye, boundsMin, boundsMax);
  cinematicEye = eye;
  cinematicTarget = target;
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

  if (mode == ViewMode::Cinematic)
    {
      UpdateCinematic (dt, mouseAllowed, keyboardAllowed);
    }
  else if (mode == ViewMode::Orbit)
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
      pivot = ClampToSphere (pivot);
    }

  if (wheel != 0.0f)
    {
      // Start from the distance actually used, so zooming in after zooming
      // out against the walls reacts right away
      distance = std::min (distance, EffectiveDistance ());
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
