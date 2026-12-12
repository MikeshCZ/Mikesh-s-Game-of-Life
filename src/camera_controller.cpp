#include "camera_controller.hpp"
#include <algorithm>
#include <cmath>
#include <raymath.h>

namespace
{
constexpr float MaxPitch = 89.0f * DEG2RAD;  // mouse look
constexpr float ViewPitch = 90.0f * DEG2RAD; // views from the view cube
constexpr float LookSpeed = 0.0035f; // radians per pixel
constexpr float AnimationDuration = 0.45f; // seconds
constexpr float MarkerDuration = 5.0f;     // pivot marker fade out
constexpr double DoubleClickTime = 0.4;    // seconds between the clicks
constexpr float DoubleClickRadius = 8.0f;  // pixels between the clicks
// Default orbit distance, relative to the scene size
constexpr float DefaultDistance = 1.9f;
// The 2D game: size of the view of the layer from above, relative to the
// scene size (the layer and its frame with a small margin)
constexpr float PlanarViewSize = 1.15f;
constexpr float PlanarMaxZoom = 16.0f;  // 1 = the whole layer
constexpr float PlanarZoomStep = 1.15f; // per notch of the wheel

// Unlock the cursor and put it back where it was. raylib's EnableCursor
// always moves it to the middle of the window.
void
ReleaseCursor (Vector2 position)
{
  EnableCursor ();
  SetMousePosition (static_cast<int> (position.x),
                    static_cast<int> (position.y));
}

// Does the ray from o along d (t >= 0) pass through the box?
bool
RayHitsBox (Vector3 o, Vector3 d, Vector3 lo, Vector3 hi)
{
  const float p[3] = { o.x, o.y, o.z };
  const float v[3] = { d.x, d.y, d.z };
  const float a[3] = { lo.x, lo.y, lo.z };
  const float b[3] = { hi.x, hi.y, hi.z };
  float tmin = 0.0f;
  float tmax = 1e6f;
  for (int k = 0; k < 3; k++)
    {
      if (std::fabs (v[k]) < 1e-7f)
        {
          if (p[k] < a[k] || p[k] > b[k])
            return false;
          continue;
        }
      float t0 = (a[k] - p[k]) / v[k];
      float t1 = (b[k] - p[k]) / v[k];
      if (t0 > t1)
        std::swap (t0, t1);
      tmin = std::max (tmin, t0);
      tmax = std::min (tmax, t1);
    }
  return tmin < tmax;
}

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
  animating = false;
  pivot = sceneCenter;
  distance = sceneSize * DefaultDistance;
  offsetRight = offsetUp = 0.0f;
  // The 2D game: straight from above, the front at the bottom of the
  // screen, the layer filling the view
  yaw = planar ? -0.5f * PI : -2.2f;
  pitch = planar ? -ViewPitch : -0.38f;
  if (planar)
    {
      pivot = planarCenter;
      distance = sceneSize; // (the view size is fixed, see OrthoHeight)
      planarZoom = 1.0f;
    }
  autoRotate = autoRotate && !planar;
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
CameraController::FreeDistance (Vector3 from, Vector3 back, float wanted) const
{
  float limit = wanted;
  if (hasSphere)
    {
      // Ray from the pivot backwards to the eye: where does it leave the
      // sphere? (|m + t * back| = r, m = pivot - center). A pivot outside
      // the sphere (after free flight into a corner) keeps just the box.
      Vector3 m = Vector3Subtract (from, sphereCenter);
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
  const float p[3] = { from.x, from.y, from.z };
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
CameraController::OrbitOffset () const
{
  return Vector3Add (Vector3Add (Vector3Scale (Right (), offsetRight),
                                 Vector3Scale (Up (), offsetUp)),
                     Vector3Scale (Forward (), -distance));
}

float
CameraController::OrbitScale () const
{
  Vector3 offset = OrbitOffset ();
  float length = Vector3Length (offset);
  if (length < 1e-4f)
    return 1.0f;
  return FreeDistance (pivot, Vector3Scale (offset, 1.0f / length), length)
         / length;
}

void
CameraController::ScaleOrbit (float factor)
{
  distance *= factor;
  offsetRight *= factor;
  offsetUp *= factor;
}

Vector3
CameraController::Forward () const
{
  return DirectionFrom (yaw, pitch);
}

Vector3
CameraController::Right () const
{
  // From the heading alone, so it stays valid looking straight down
  return { -std::sin (yaw), 0.0f, std::cos (yaw) };
}

Vector3
CameraController::Up () const
{
  return Vector3CrossProduct (Right (), Forward ());
}

float
CameraController::PivotMarker () const
{
  if (mode != ViewMode::Orbit)
    return 0.0f;
  // Smooth fade out over the whole duration
  float t = std::clamp (markerTime / MarkerDuration, 0.0f, 1.0f);
  return t * t * (3.0f - 2.0f * t);
}

float
CameraController::OrthoEyeDistance () const
{
  // Deepest corner of the scene cube behind the pivot
  Vector3 back = Vector3Negate (Forward ());
  float deepest = 0.0f;
  for (int i = 0; i < 8; i++)
    {
      Vector3 corner{ sceneCenter.x + ((i & 1) ? 0.5f : -0.5f) * sceneSize,
                      sceneCenter.y + ((i & 2) ? 0.5f : -0.5f) * sceneSize,
                      sceneCenter.z + ((i & 4) ? 0.5f : -0.5f) * sceneSize };
      deepest = std::max (
          deepest, Vector3DotProduct (Vector3Subtract (corner, pivot), back));
    }
  return deepest + sceneSize * 0.1f;
}

Vector3
CameraController::OrthoEye () const
{
  Vector3 axis = Vector3Add (pivot, Vector3Add (Vector3Scale (Right (), offsetRight),
                                                Vector3Scale (Up (), offsetUp)));
  Vector3 back = Vector3Negate (Forward ());
  return Vector3Add (axis,
                     Vector3Scale (back, FreeDistance (axis, back, OrthoEyeDistance ())));
}

float
CameraController::OrthoHeight () const
{
  float wanted = 2.0f * distance * std::tan (0.5f * fovy * DEG2RAD);
  // The 2D game: the whole layer with its frame, also in narrow (portrait)
  // windows, whatever the field of view
  if (planar)
    return PlanarBaseHeight () / planarZoom;
  if (!hasHall)
    return wanted;
  // The rays of an orthographic view start on the rectangle around the eye.
  // As long as each of them goes through the hall, the view shows nothing
  // but the hall (from outside, its walls are invisible). Checking the four
  // corners is enough: the hall and the rectangle are convex.
  const Vector3 eye = OrthoEye ();
  const Vector3 right = Right ();
  const Vector3 up = Up ();
  const Vector3 forward = Forward ();
  auto fits = [&] (float half) {
    for (int k = 0; k < 4; k++)
      {
        float sx = (k & 1) ? 1.0f : -1.0f;
        float sy = (k & 2) ? 1.0f : -1.0f;
        Vector3 o = Vector3Add (eye, Vector3Add (Vector3Scale (right, sx * half * aspect),
                                                 Vector3Scale (up, sy * half)));
        if (!RayHitsBox (o, forward, hallMin, hallMax))
          return false;
      }
    return true;
  };
  float half = wanted * 0.5f;
  if (fits (half))
    return wanted;
  // Largest size that still fits
  float low = 0.0f;
  float high = half;
  for (int i = 0; i < 20; i++)
    {
      float mid = 0.5f * (low + high);
      if (fits (mid))
        low = mid;
      else
        high = mid;
    }
  return std::max (2.0f * low, sceneSize * 0.05f);
}

Vector3
CameraController::Position () const
{
  if (mode == ViewMode::Cinematic)
    return cinematicEye;
  if (mode == ViewMode::Orbit)
    {
      // Shortened as a whole, so the pivot stays where it is on the screen
      return Vector3Add (pivot, Vector3Scale (OrbitOffset (), OrbitScale ()));
    }
  return position;
}

Camera3D
CameraController::GetCamera () const
{
  Camera3D camera{};
  if (UsesOrthographic ())
    {
      // Just behind the whole cell cube, so nothing of it gets clipped and
      // the rig under the ceiling doesn't get in the way; fovy is the view
      // height
      camera.position = OrthoEye ();
      camera.target = Vector3Add (camera.position, Forward ());
      camera.up = Up ();
      camera.fovy = OrthoHeight ();
      camera.projection = CAMERA_ORTHOGRAPHIC;
      return camera;
    }
  camera.position = Position ();
  camera.target = mode == ViewMode::Cinematic
                      ? cinematicTarget
                      : Vector3Add (camera.position, Forward ());
  camera.up = mode == ViewMode::Cinematic ? Vector3{ 0.0f, 1.0f, 0.0f } : Up ();
  // The cinematic path was framed for 50 degrees at the default 60
  camera.fovy = mode == ViewMode::Cinematic ? fovy * (50.0f / 60.0f) : fovy;
  camera.projection = CAMERA_PERSPECTIVE;
  return camera;
}

void
CameraController::SetOrthographic (bool enabled)
{
  if (enabled == orthographic)
    return;
  // The orthographic view uses the orbit distance for its size: start from
  // the distance actually seen, so the framing stays the same
  if (enabled && mode == ViewMode::Orbit && !planar)
    ScaleOrbit (OrbitScale ());
  orthographic = enabled;
}

bool
CameraController::TakePivotClick (Vector2 &screenPosition)
{
  if (!pivotClick)
    return false;
  pivotClick = false;
  screenPosition = pivotClickPosition;
  return true;
}

void
CameraController::StartAnimation (float newYaw, float newPitch,
                                  Vector3 newPivot, float newDistance)
{
  // Turn the short way round
  float delta = std::remainder (newYaw - yaw, 2.0f * PI);
  startYaw = yaw;
  endYaw = yaw + delta;
  startPitch = pitch;
  endPitch = std::clamp (newPitch, -ViewPitch, ViewPitch);
  startOffsetRight = offsetRight;
  startOffsetUp = offsetUp;
  startPivot = pivot;
  endPivot = newPivot;
  startDistance = distance;
  endDistance = newDistance;
  turning = false;
  animationTime = 0.0f;
  animating = true;
  autoRotate = false;
}

void
CameraController::UpdateAnimation (float dt)
{
  animationTime += dt;
  float t = std::min (animationTime / AnimationDuration, 1.0f);
  float s = t * t * (3.0f - 2.0f * t);
  yaw = startYaw + (endYaw - startYaw) * s;
  pitch = startPitch + (endPitch - startPitch) * s;
  // The pivot moves to the middle of the screen
  offsetRight = startOffsetRight * (1.0f - s);
  offsetUp = startOffsetUp * (1.0f - s);
  pivot = Vector3Lerp (startPivot, endPivot, s);
  distance = startDistance + (endDistance - startDistance) * s;
  if (turning)
    {
      // Turning on the spot: the eye stays, the offsets follow the turn
      Vector3 v = Vector3Subtract (turnEye, pivot);
      offsetRight = Vector3DotProduct (v, Right ());
      offsetUp = Vector3DotProduct (v, Up ());
      distance = std::max (-Vector3DotProduct (v, Forward ()), 0.01f);
    }
  if (t >= 1.0f && turning)
    {
      offsetRight = offsetUp = 0.0f;
      distance = Vector3Distance (turnEye, pivot);
      turning = false;
    }
  if (t >= 1.0f)
    {
      animating = false;
      yaw = std::remainder (yaw, 2.0f * PI);
    }
}

void
CameraController::SetPivot (Vector3 point)
{
  if (planar)
    return;
  if (mode != ViewMode::Orbit)
    SetMode (ViewMode::Orbit);
  animating = false;
  // First the same view around the new pivot: the eye's offset from it in
  // the camera's own axes
  const Camera3D camera = GetCamera ();
  Vector3 offset = Vector3Subtract (camera.position, point);
  const float depth = -Vector3DotProduct (offset, Forward ());
  if (!orthographic && depth < sceneSize * 0.01f)
    return; // at or behind the camera
  pivot = point;
  offsetRight = Vector3DotProduct (offset, Right ());
  offsetUp = Vector3DotProduct (offset, Up ());
  markerTime = MarkerDuration;
  if (orthographic)
    {
      // No eye to turn around: slide until the pivot is in the middle (the
      // view keeps its size, which is the distance)
      StartAnimation (yaw, pitch, pivot, distance);
      return;
    }
  // Then turn on the spot until the pivot is in the middle
  distance = depth;
  Vector3 look = Vector3Normalize (Vector3Negate (offset));
  StartAnimation (std::atan2 (look.z, look.x),
                  std::asin (std::clamp (look.y, -1.0f, 1.0f)), pivot, distance);
  turning = true;
  turnEye = camera.position;
}

float
CameraController::PlanarBaseHeight () const
{
  // The whole layer with its frame, also in narrow (portrait) windows,
  // whatever the field of view
  return sceneSize * PlanarViewSize * std::max (1.0f, 1.0f / aspect);
}

void
CameraController::ZoomPlanar (float factor, Vector2 screenPoint)
{
  const float oldHeight = OrthoHeight ();
  const float newZoom = std::clamp (planarZoom * factor, 1.0f, PlanarMaxZoom);
  if (newZoom == planarZoom)
    return;
  // The point of the layer under the mouse (the view looks straight down)
  const float w = static_cast<float> (std::max (GetScreenWidth (), 1));
  const float h = static_cast<float> (std::max (GetScreenHeight (), 1));
  const float u = screenPoint.x / w * 2.0f - 1.0f;
  const float v = 1.0f - screenPoint.y / h * 2.0f;
  const float halfHeight = 0.5f * oldHeight;
  const Vector3 point = Vector3Add (
      pivot, Vector3Add (Vector3Scale (Right (), u * halfHeight * aspect),
                         Vector3Scale (Up (), v * halfHeight)));
  planarZoom = newZoom;
  // ... stays where it is on the screen
  const float scale = OrthoHeight () / oldHeight;
  pivot = Vector3Subtract (point,
                           Vector3Scale (Vector3Subtract (point, pivot), scale));
  ClampPlanarView ();
}

void
CameraController::ClampPlanarView ()
{
  // Never beyond what the whole view shows (zoomed out fully: centered)
  const float base = PlanarBaseHeight ();
  const float height = OrthoHeight ();
  const float maxX = 0.5f * (base - height) * aspect;
  const float maxZ = 0.5f * (base - height);
  pivot.x = std::clamp (pivot.x, planarCenter.x - maxX, planarCenter.x + maxX);
  pivot.z = std::clamp (pivot.z, planarCenter.z - maxZ, planarCenter.z + maxZ);
  pivot.y = planarCenter.y;
}

void
CameraController::SetPlanar (bool enabled, Vector3 center)
{
  planar = enabled;
  planarCenter = center;
  // Unlock the cursor only when looking around locked it, otherwise the
  // mouse would jump to the middle of the window
  if (looking)
    ReleaseCursor (lookStart);
  looking = false;
  panning = false;
  ResetView ();
}

void
CameraController::ViewFrom (Vector3 direction)
{
  if (planar)
    return;
  if (mode != ViewMode::Orbit)
    SetMode (ViewMode::Orbit);
  Vector3 d = Vector3Normalize (direction);
  float newYaw = yaw;
  if (std::fabs (d.x) > 1e-4f || std::fabs (d.z) > 1e-4f)
    {
      // Looking towards -d
      newYaw = std::atan2 (-d.z, -d.x);
    }
  else
    {
      // Straight from above / below: keep the heading, rounded to a side
      newYaw = std::round (yaw / (0.5f * PI)) * (0.5f * PI);
    }
  float newPitch = std::asin (std::clamp (-d.y, -1.0f, 1.0f));
  StartAnimation (newYaw, newPitch, pivot, distance);
}

void
CameraController::FocusCenter ()
{
  if (planar)
    return;
  if (mode != ViewMode::Orbit)
    SetMode (ViewMode::Orbit);
  markerTime = MarkerDuration;
  // Same direction, the cube in the middle at the default distance
  StartAnimation (yaw, pitch, sceneCenter, sceneSize * DefaultDistance);
}

void
CameraController::Rotate (float deltaYaw, float deltaPitch)
{
  if (planar)
    return;
  if (mode != ViewMode::Orbit)
    SetMode (ViewMode::Orbit);
  animating = false;
  yaw += deltaYaw;
  pitch = std::clamp (pitch + deltaPitch, -ViewPitch, ViewPitch);
}

void
CameraController::SetMode (ViewMode newMode)
{
  if (newMode == mode || planar)
    {
      return;
    }
  animating = false;
  // Free flight and the cinematic path don't handle looking straight down
  pitch = std::clamp (pitch, -MaxPitch, MaxPitch);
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
      distance *= OrbitScale ();
      velocity = { 0, 0, 0 };
    }
  else if (mode != ViewMode::Cinematic || newMode == ViewMode::Orbit)
    {
      // Orbit around the point we are looking at, at the distance of the
      // scene center, so the view does not jump
      float d = Vector3Distance (position, sceneCenter);
      distance = std::max (d, sceneSize * 0.1f);
      pivot = Vector3Add (position, Vector3Scale (Forward (), distance));
      offsetRight = offsetUp = 0.0f;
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
  // The camera of the 2D game doesn't turn or pan, the wheel only zooms in
  // towards the mouse
  if (planar)
    {
      looking = panning = middleDown = animating = false;
      pivotClick = false;
      markerTime = 0.0f;
      float wheel = (mouseAllowed && wheelAllowed) ? GetMouseWheelMove () : 0.0f;
      if (wheel != 0.0f)
        ZoomPlanar (std::pow (PlanarZoomStep, wheel), GetMousePosition ());
      ClampPlanarView (); // (also after the window changed its shape)
      return;
    }
  // Right mouse button grabs the mouse for looking around / orbiting
  bool shift = IsKeyDown (KEY_LEFT_SHIFT) || IsKeyDown (KEY_RIGHT_SHIFT);
  if (!looking && !panning && mouseAllowed
      && IsMouseButtonPressed (MOUSE_BUTTON_RIGHT))
    {
      if (mode == ViewMode::Orbit && (shift || planar))
        {
          // (the 2D view can't turn: the right button pans as well)
          panning = true;
        }
      else
        {
          looking = true;
          lookStart = GetMousePosition ();
          DisableCursor ();
          skipMouseDelta = true; // the first delta after locking jumps
        }
    }
  // Middle button: dragging pans the orbit, a click without moving picks
  // a new pivot
  if (mouseAllowed && IsMouseButtonPressed (MOUSE_BUTTON_MIDDLE))
    {
      middleDown = true;
      middleStart = GetMousePosition ();
      middleTravel = 0.0f;
      middlePivot = pivot;
      if (!panning && mode == ViewMode::Orbit)
        panning = true;
    }
  if (middleDown)
    {
      middleTravel = std::max (
          middleTravel, Vector2Distance (middleStart, GetMousePosition ()));
      if (!IsMouseButtonDown (MOUSE_BUTTON_MIDDLE))
        {
          middleDown = false;
          if (middleTravel < 4.0f && mode != ViewMode::Cinematic)
            {
              // Undo the tiny pan of the click
              if (mode == ViewMode::Orbit)
                pivot = middlePivot;
              const double now = GetTime ();
              if (now - lastClickTime < DoubleClickTime
                  && Vector2Distance (lastClickPosition, middleStart)
                         < DoubleClickRadius)
                {
                  // Double click: back to the middle of the cube
                  FocusCenter ();
                  lastClickTime = -1.0;
                }
              else
                {
                  pivotClick = true;
                  pivotClickPosition = middleStart;
                  lastClickTime = now;
                  lastClickPosition = middleStart;
                }
            }
        }
    }
  if (looking && !IsMouseButtonDown (MOUSE_BUTTON_RIGHT))
    {
      looking = false;
      ReleaseCursor (lookStart);
    }
  if (panning && !IsMouseButtonDown (MOUSE_BUTTON_RIGHT)
      && !IsMouseButtonDown (MOUSE_BUTTON_MIDDLE))
    {
      panning = false;
    }

  markerTime = std::max (markerTime - dt, 0.0f);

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
      // Taking over the camera stops an animation
      if (animating
          && (looking || wheel != 0.0f
              || (panning && middleTravel >= 4.0f)))
        animating = false;
      if (animating)
        UpdateAnimation (dt);
      else
        UpdateOrbit (dt, mouseDelta, wheel, mouseAllowed);
    }
  else
    {
      UpdateFly (dt, mouseDelta, keyboardAllowed);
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
      pitch = std::clamp (pitch, -MaxPitch, MaxPitch);
    }
  else if (autoRotate)
    {
      yaw += dt * 0.12f;
    }
  // (views from the view cube may look straight up or down)
  pitch = std::clamp (pitch, -ViewPitch, ViewPitch);

  if (panning && mouse)
    {
      Vector3 right = Right ();
      Vector3 up = Up ();
      // (the orthographic view may be smaller than its distance says)
      float scale = orthographic
                        ? OrthoHeight () / (2.0f * std::tan (0.5f * fovy * DEG2RAD))
                        : distance;
      float k = scale * 0.0016f;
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
      if (!orthographic)
        ScaleOrbit (std::min (OrbitScale (), 1.0f));
      else
        ScaleOrbit (std::min (OrthoHeight ()
                                  / (2.0f * distance * std::tan (0.5f * fovy * DEG2RAD)),
                              1.0f));
      // Towards the pivot: offsets shrink with the distance, so the pivot
      // stays where it is on the screen
      float wanted = std::clamp (distance * std::pow (0.88f, wheel),
                                 sceneSize * 0.05f, sceneSize * 8.0f);
      ScaleOrbit (wanted / distance);
    }
}

void
CameraController::UpdateFly (float dt, Vector2 mouseDelta, bool keyboard)
{
  if (looking)
    {
      float ySign = invertY ? -1.0f : 1.0f;
      yaw += mouseDelta.x * LookSpeed * sensitivity;
      pitch -= mouseDelta.y * LookSpeed * sensitivity * ySign;
      pitch = std::clamp (pitch, -MaxPitch, MaxPitch);
    }

  Vector3 forward = Forward ();
  Vector3 right = Right ();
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
