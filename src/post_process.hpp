#pragma once
#include <raylib.h>
#include <vector>

struct PostSettings
{
  bool bloom = true;
  float bloomStrength = 0.12f; // how much of the blurred image is added
  float bloomRadius = 1.0f;    // upsample filter radius in texels
  float bloomFalloff = 0.65f;  // weight of each wider bloom level
  float exposure = 1.0f;
  float vignette = 0.30f;
  bool fxaa = true;
};

// Volumetric fog input for one frame
struct FogFrame
{
  static constexpr int MaxLights = 12;
  bool enabled = true;
  float density = 0.0005f;     // extinction at floor level
  float heightFalloff = 0.025f;
  Vector3 ambient{ 0.0004f, 0.0005f, 0.0008f };
  // Of the scene camera; the rays start on its near plane
  Matrix invViewProjection{};
  int lightCount = 0;
  Vector3 lightPositions[MaxLights]{};
  Vector3 lightColors[MaxLights]{};
  float lightRadii[MaxLights]{};
};

// HDR rendering pipeline:
//   scene (RGBA16F + depth) -> volumetric fog -> bloom (down / up sample
//   chain) -> composite (exposure, AgX tone mapping, vignette, dither)
//   -> FXAA
// Also owns the half resolution target for the planar floor reflection.
class PostProcess
{
public:
  bool Load (const char *shaderDirectory);
  void Unload ();

  // Render size in pixels (already multiplied by the render scale).
  // Recreates the targets when the size changed.
  void Resize (int width, int height);
  int Width () const { return scene.width; }
  int Height () const { return scene.height; }

  // Everything drawn between these goes into the HDR scene target
  void BeginScene (Color clearColor);
  void EndScene ();

  // Mirrored scene for the floor reflection (half resolution)
  void BeginReflection (Color clearColor);
  void EndReflection ();
  Texture2D ReflectionTexture () const { return reflection.color; }
  int ReflectionWidth () const { return reflection.width; }
  int ReflectionHeight () const { return reflection.height; }

  // Run the post processing and draw the result over the whole screen.
  // Call between BeginDrawing and EndDrawing.
  void Present (const PostSettings &settings, const FogFrame &fog);

  unsigned int DepthTexture () const { return scene.depth; }
  Texture2D SceneTexture () const { return scene.color; }

private:
  struct Target
  {
    unsigned int fbo = 0;
    Texture2D color{};
    unsigned int depth = 0; // only the scene target has depth
    int width = 0;
    int height = 0;
  };

  static Target CreateTarget (int width, int height, int format, bool depth);
  static void DestroyTarget (Target &target);
  static RenderTexture2D AsRenderTexture (const Target &target);
  // Draw src stretched over dst with the given shader. An optional second
  // texture is bound to the sampler at extraLocation.
  static void Pass (const Texture2D &src, const Target &dst, Shader shader,
                    int extraLocation = -1, Texture2D extra = {});

  void DestroyTargets ();

  Target scene;
  Target reflection;              // mirrored scene, half resolution
  Target fog;                     // fog in-scatter + transmittance, 1/4 res
  Target fogged;                  // scene with fog applied
  std::vector<Target> bloomChain; // half, quarter, ... resolution
  Target ldr;                     // tone mapped image for FXAA

  Shader downShader{};
  Shader upShader{};
  Shader compositeShader{};
  Shader fxaaShader{};
  Shader fogShader{};
  Shader fogApplyShader{};

  int locDownTexel = -1;
  int locDownFirst = -1;
  int locUpTexel = -1;
  int locUpRadius = -1;
  int locUpWeight = -1;
  int locCompBloom = -1;
  int locCompStrength = -1;
  int locCompExposure = -1;
  int locCompVignette = -1;
  int locCompTime = -1;
  int locFogInvViewProj = -1;
  int locFogDensity = -1;
  int locFogFalloff = -1;
  int locFogAmbient = -1;
  int locFogLightPos = -1;
  int locFogLightColor = -1;
  int locFogLightRadius = -1;
  int locFogLightCount = -1;
  int locFogTime = -1;
  int locFogApplyTexture = -1;
  int locFxaaTexel = -1;
  int locFxaaEnabled = -1;
};
