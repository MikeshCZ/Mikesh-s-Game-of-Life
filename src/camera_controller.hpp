#pragma once
#include <raylib.h>
#include <vector>

enum class ViewMode
{
  Orbit,    // rotate around a pivot point
  Fly,      // free flight (spectator)
  Cinematic // automatic flight along a path through the laboratory
};

// Camera input handling for the orbit and free flight modes.
//
// Orbit: right mouse drag rotates, middle mouse drag (or Shift + right drag)
//        pans, mouse wheel zooms, a middle click picks a new pivot (see
//        TakePivotClick), a middle double click goes back to the middle of
//        the scene. Optionally with an orthographic projection.
// Fly:   hold the right mouse button to look around, WASD to move, E/Q up
//        and down, Shift faster, Ctrl slower (a fixed speed otherwise).
// Cinematic: follows a looping spline; moving or looking around takes over
//        in free flight.
class CameraController
{
public:
  // Set the scene the camera works with: point of interest and its size.
  // Also resets the view to the default orbit.
  void Setup (Vector3 center, float sceneSize);
  // Back to the default orbit view
  void ResetView ();
  // Keep the camera inside this box (e.g. the walls of the hall)
  void SetBounds (Vector3 min, Vector3 max);
  // Keep the orbiting eye inside this sphere as well (the sphere inscribed
  // in the hall, so zooming out never ends up behind the pillars in the
  // corners)
  void SetOrbitSphere (Vector3 center, float radius);

  // Read input and move the camera. With mouseAllowed == false the mouse is
  // ignored (e.g. when it hovers over the GUI), keyboardAllowed likewise.
  // wheelAllowed == false leaves the mouse wheel to someone else.
  void Update (float dt, bool mouseAllowed, bool keyboardAllowed,
               bool wheelAllowed = true);

  ViewMode Mode () const { return mode; }
  void SetMode (ViewMode newMode);
  // Orbit -> free flight -> cinematic -> orbit
  void ToggleMode ();

  void ToggleAutoRotate ()
  {
    if (!planar)
      autoRotate = !autoRotate;
  }

  // The 2D game: the camera looks straight down at the layer (center) in an
  // orthographic view; it doesn't turn or pan, the wheel zooms in towards
  // the mouse. Switching resets the view.
  void SetPlanar (bool enabled, Vector3 center = { 0, 0, 0 });
  bool Planar () const { return planar; }
  // The 2D game: zoom by a factor (> 1 = in), the point of the layer under
  // screenPoint stays in place (the mouse wheel does this)
  void ZoomPlanar (float factor, Vector2 screenPoint);
  bool AutoRotate () const { return autoRotate; }

  // True while the right mouse button controls the view
  bool IsLooking () const { return looking; }

  // Orthographic projection (used in the orbit mode only)
  void SetOrthographic (bool enabled);
  bool Orthographic () const { return orthographic; }
  // Is the current camera orthographic?
  bool UsesOrthographic () const
  {
    return (orthographic || planar) && mode == ViewMode::Orbit;
  }

  // Middle mouse click (without dragging) since the last call: the screen
  // position. The caller finds the point under it and calls SetPivot.
  bool TakePivotClick (Vector2 &screenPosition);
  // Orbit around this point from now on. The camera stays where it is and
  // turns smoothly until the point is in the middle of the screen (the
  // orthographic view slides instead).
  void SetPivot (Vector3 point);
  // Smoothly back to the default pivot (the middle of the scene) at the
  // default distance, keeping the view direction (middle double click)
  void FocusCenter ();
  Vector3 Pivot () const { return pivot; }
  // How visible the pivot marker should be (0..1): shown when the pivot
  // changes, fading out over 5 seconds
  float PivotMarker () const;
  // Turn smoothly so the camera looks from this direction (from the pivot
  // towards the eye), e.g. (0, 0, 1) = from the front, with the pivot in the
  // middle of the screen. Views straight from above or below keep the
  // current heading, rounded to 90 degrees.
  void ViewFrom (Vector3 direction);
  // Rotate the orbit by these angles (radians), e.g. dragging the view cube
  void Rotate (float deltaYaw, float deltaPitch);

  float Yaw () const { return yaw; }
  float Pitch () const { return pitch; }

  // Multiply the orbit distance (zoom in < 1 < zoom out)
  void Zoom (float factor) { distance *= factor; }
  // View direction in radians
  void SetAngles (float newYaw, float newPitch)
  {
    yaw = newYaw;
    pitch = newPitch;
  }

  void SetMouseSensitivity (float s) { sensitivity = s; }
  void SetInvertY (bool invert) { invertY = invert; }
  // The room: an orthographic view is never zoomed out so far that it shows
  // anything outside of it
  void SetHall (Vector3 min, Vector3 max)
  {
    hasHall = true;
    hallMin = min;
    hallMax = max;
  }
  // Width / height of the view (for the size limit of the orthographic view)
  void SetAspect (float widthOverHeight) { aspect = widthOverHeight; }
  // Vertical field of view in degrees (the cinematic flight uses a bit less)
  void SetFov (float degrees) { fovy = degrees; }

  Camera3D GetCamera () const;
  // Eye of the perspective view (the orthographic camera sits further back)
  Vector3 Position () const;
  Vector3 Forward () const;
  // Screen up and right directions of the camera (valid straight up/down)
  Vector3 Up () const;
  Vector3 Right () const;

private:
  // How far from `from` along the unit vector `back` the eye may go to stay
  // inside the bounds (at most `wanted`)
  float FreeDistance (Vector3 from, Vector3 back, float wanted) const;
  // Eye relative to the pivot, before keeping it inside the bounds
  Vector3 OrbitOffset () const;
  // Factor (<= 1) that keeps the orbiting eye inside the bounds
  float OrbitScale () const;
  // Multiply the distance and the offsets (zoom towards the pivot)
  void ScaleOrbit (float factor);
  // Height of the orthographic view, matching the perspective framing of
  // the pivot at the orbit distance, but never showing anything outside
  // the hall
  float OrthoHeight () const;
  Vector3 OrthoEye () const;
  // How far behind the pivot the orthographic camera sits
  float OrthoEyeDistance () const;
  // The 2D game: view height showing the whole layer, keeping the view
  // within the whole view
  float PlanarBaseHeight () const;
  void ClampPlanarView ();
  // Smooth move of the orbit to a new pose
  // (also moves the pivot to the middle of the screen)
  void StartAnimation (float newYaw, float newPitch, Vector3 newPivot,
                       float newDistance);
  void UpdateAnimation (float dt);
  // Nearest point inside the orbit sphere
  Vector3 ClampToSphere (Vector3 point) const;
  void UpdateOrbit (float dt, Vector2 mouseDelta, float wheel, bool mouse);
  void UpdateCinematic (float dt, bool mouse, bool keyboard);
  // Point of the cinematic path at the given distance along it
  void CinematicPose (float distance, Vector3 &eye, Vector3 &target) const;
  void BuildCinematicPath ();
  // Leave a camera pose that is not orbit / fly (yaw, pitch and position)
  void AdoptPose (Vector3 eye, Vector3 target);
  void UpdateFly (float dt, Vector2 mouseDelta, bool keyboard);

  ViewMode mode = ViewMode::Orbit;
  Vector3 sceneCenter{ 0, 0, 0 };
  float sceneSize = 40.0f;

  // Shared view direction (radians)
  float yaw = 0.0f;
  float pitch = 0.0f;

  // Orbit
  Vector3 pivot{ 0, 0, 0 };
  float distance = 70.0f; // along the view direction
  // Eye offset from the line through the pivot along the view direction
  // (camera right / up): the pivot is off the middle of the screen
  float offsetRight = 0.0f;
  float offsetUp = 0.0f;
  float markerTime = 0.0f;
  bool autoRotate = false;

  // Fly
  Vector3 position{ 0, 0, 0 };
  Vector3 velocity{ 0, 0, 0 };
  float flySpeed = 10.0f; // world units per second (from the scene size)

  // Cinematic path
  std::vector<Vector3> pathEyes;
  std::vector<Vector3> pathTargets;
  std::vector<float> pathLengths; // cumulative, one more than points
  float pathDistance = 0.0f;      // current position along the path
  float pathSpeed = 3.0f;         // world units per second
  float blend = 1.0f;             // 0 -> 1 blend in from the previous view
  Vector3 blendEye{ 0, 0, 0 };
  Vector3 blendTarget{ 0, 0, 0 };
  Vector3 cinematicEye{ 0, 0, 0 };
  Vector3 cinematicTarget{ 0, 0, 0 };

  bool hasBounds = false;
  Vector3 boundsMin{ 0, 0, 0 };
  Vector3 boundsMax{ 0, 0, 0 };
  bool hasSphere = false;
  Vector3 sphereCenter{ 0, 0, 0 };
  float sphereRadius = 0.0f;

  float fovy = 60.0f;
  float sensitivity = 1.0f;
  bool invertY = false;
  bool looking = false;
  Vector2 lookStart{}; // mouse position when looking started (cursor locked)
  bool panning = false;
  bool skipMouseDelta = false;

  bool orthographic = false;
  bool planar = false;
  Vector3 planarCenter{ 0, 0, 0 };
  float planarZoom = 1.0f; // 1 = the whole layer
  float aspect = 16.0f / 9.0f;
  bool hasHall = false;
  Vector3 hallMin{ 0, 0, 0 };
  Vector3 hallMax{ 0, 0, 0 };

  // Middle click detection
  bool middleDown = false;
  Vector2 middleStart{ 0, 0 };
  float middleTravel = 0.0f;
  Vector3 middlePivot{ 0, 0, 0 }; // pivot when the button went down
  double lastClickTime = -1.0;    // of the last middle click (double click)
  Vector2 lastClickPosition{ 0, 0 };
  bool pivotClick = false;
  Vector2 pivotClickPosition{ 0, 0 };

  // Animation of the orbit (view cube, new pivot)
  bool animating = false;
  float animationTime = 0.0f;
  float startYaw = 0.0f, endYaw = 0.0f;
  float startPitch = 0.0f, endPitch = 0.0f;
  float startOffsetRight = 0.0f, startOffsetUp = 0.0f;
  Vector3 startPivot{ 0, 0, 0 }, endPivot{ 0, 0, 0 };
  float startDistance = 0.0f, endDistance = 0.0f;
  bool turning = false;      // the eye stays at turnEye (SetPivot)
  Vector3 turnEye{ 0, 0, 0 };
};
