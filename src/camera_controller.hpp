#pragma once
#include <raylib.h>

enum class ViewMode
{
  Orbit, // rotate around a pivot point
  Fly    // free flight (spectator)
};

// Camera input handling for the orbit and free flight modes.
//
// Orbit: right mouse drag rotates, middle mouse drag (or Shift + right drag)
//        pans, mouse wheel zooms.
// Fly:   hold the right mouse button to look around, WASD to move, E/Q up
//        and down, Shift faster, Ctrl slower, mouse wheel changes the speed.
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

  // Read input and move the camera. With mouseAllowed == false the mouse is
  // ignored (e.g. when it hovers over the GUI), keyboardAllowed likewise.
  // wheelAllowed == false leaves the mouse wheel to someone else.
  void Update (float dt, bool mouseAllowed, bool keyboardAllowed,
               bool wheelAllowed = true);

  ViewMode Mode () const { return mode; }
  void SetMode (ViewMode newMode);
  void ToggleMode ();

  void ToggleAutoRotate () { autoRotate = !autoRotate; }
  bool AutoRotate () const { return autoRotate; }

  // True while the right mouse button controls the view
  bool IsLooking () const { return looking; }

  // Multiply the orbit distance (zoom in < 1 < zoom out)
  void Zoom (float factor) { distance *= factor; }
  // View direction in radians
  void SetAngles (float newYaw, float newPitch)
  {
    yaw = newYaw;
    pitch = newPitch;
  }

  float FlySpeed () const { return flySpeed; }
  void SetMouseSensitivity (float s) { sensitivity = s; }
  void SetInvertY (bool invert) { invertY = invert; }

  Camera3D GetCamera () const;
  Vector3 Position () const;
  Vector3 Forward () const;

private:
  // Orbit distance shortened so the eye stays inside the bounds
  float EffectiveDistance () const;
  void UpdateOrbit (float dt, Vector2 mouseDelta, float wheel, bool mouse);
  void UpdateFly (float dt, Vector2 mouseDelta, float wheel, bool mouse,
                  bool keyboard);

  ViewMode mode = ViewMode::Orbit;
  Vector3 sceneCenter{ 0, 0, 0 };
  float sceneSize = 40.0f;

  // Shared view direction (radians)
  float yaw = 0.0f;
  float pitch = 0.0f;

  // Orbit
  Vector3 pivot{ 0, 0, 0 };
  float distance = 70.0f;
  bool autoRotate = false;

  // Fly
  Vector3 position{ 0, 0, 0 };
  Vector3 velocity{ 0, 0, 0 };
  float flySpeed = 10.0f;

  bool hasBounds = false;
  Vector3 boundsMin{ 0, 0, 0 };
  Vector3 boundsMax{ 0, 0, 0 };

  float fovy = 60.0f;
  float sensitivity = 1.0f;
  bool invertY = false;
  bool looking = false;
  bool panning = false;
  bool skipMouseDelta = false;
};
