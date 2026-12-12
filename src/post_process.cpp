#include "post_process.hpp"
#include <algorithm>
#include <rlgl.h>
#include <string>

namespace
{
constexpr int BloomLevels = 6;

Shader
LoadPostShader (const std::string &directory, const char *name)
{
  // raylib's default vertex shader is enough for full screen passes
  std::string path = directory + "/" + name;
  return LoadShader (nullptr, path.c_str ());
}
}

bool
PostProcess::Load (const char *shaderDirectory)
{
  downShader = LoadPostShader (shaderDirectory, "bloom_down.fs");
  upShader = LoadPostShader (shaderDirectory, "bloom_up.fs");
  compositeShader = LoadPostShader (shaderDirectory, "composite.fs");
  fxaaShader = LoadPostShader (shaderDirectory, "fxaa.fs");
  fogShader = LoadPostShader (shaderDirectory, "fog.fs");
  fogApplyShader = LoadPostShader (shaderDirectory, "fog_apply.fs");
  if (!IsShaderValid (downShader) || !IsShaderValid (upShader)
      || !IsShaderValid (compositeShader) || !IsShaderValid (fxaaShader)
      || !IsShaderValid (fogShader) || !IsShaderValid (fogApplyShader))
    {
      return false;
    }

  locFogInvViewProj = GetShaderLocation (fogShader, "invViewProj");
  locFogCameraPos = GetShaderLocation (fogShader, "cameraPos");
  locFogDensity = GetShaderLocation (fogShader, "density");
  locFogFalloff = GetShaderLocation (fogShader, "heightFalloff");
  locFogAmbient = GetShaderLocation (fogShader, "ambientLight");
  locFogLightPos = GetShaderLocation (fogShader, "lightPos");
  locFogLightColor = GetShaderLocation (fogShader, "lightColor");
  locFogLightRadius = GetShaderLocation (fogShader, "lightRadius");
  locFogLightCount = GetShaderLocation (fogShader, "lightCount");
  locFogTime = GetShaderLocation (fogShader, "time");
  locFogApplyTexture = GetShaderLocation (fogApplyShader, "fogTexture");

  locDownTexel = GetShaderLocation (downShader, "srcTexel");
  locDownFirst = GetShaderLocation (downShader, "firstPass");
  locUpTexel = GetShaderLocation (upShader, "srcTexel");
  locUpRadius = GetShaderLocation (upShader, "radius");
  locUpWeight = GetShaderLocation (upShader, "weight");
  locCompBloom = GetShaderLocation (compositeShader, "bloomTexture");
  locCompStrength = GetShaderLocation (compositeShader, "bloomStrength");
  locCompExposure = GetShaderLocation (compositeShader, "exposure");
  locCompVignette = GetShaderLocation (compositeShader, "vignette");
  locCompTime = GetShaderLocation (compositeShader, "time");
  locFxaaTexel = GetShaderLocation (fxaaShader, "texel");
  locFxaaEnabled = GetShaderLocation (fxaaShader, "enabled");
  return true;
}

void
PostProcess::Unload ()
{
  DestroyTargets ();
  for (Shader *s : { &downShader, &upShader, &compositeShader, &fxaaShader,
                     &fogShader, &fogApplyShader })
    {
      if (s->id)
        UnloadShader (*s);
      *s = {};
    }
}

PostProcess::Target
PostProcess::CreateTarget (int width, int height, int format, bool depth)
{
  Target t;
  t.width = std::max (1, width);
  t.height = std::max (1, height);
  t.fbo = rlLoadFramebuffer ();
  rlEnableFramebuffer (t.fbo);

  t.color.id = rlLoadTexture (nullptr, t.width, t.height, format, 1);
  t.color.width = t.width;
  t.color.height = t.height;
  t.color.mipmaps = 1;
  t.color.format = format;
  rlTextureParameters (t.color.id, RL_TEXTURE_MIN_FILTER,
                       RL_TEXTURE_FILTER_LINEAR);
  rlTextureParameters (t.color.id, RL_TEXTURE_MAG_FILTER,
                       RL_TEXTURE_FILTER_LINEAR);
  rlTextureParameters (t.color.id, RL_TEXTURE_WRAP_S, RL_TEXTURE_WRAP_CLAMP);
  rlTextureParameters (t.color.id, RL_TEXTURE_WRAP_T, RL_TEXTURE_WRAP_CLAMP);
  rlFramebufferAttach (t.fbo, t.color.id, RL_ATTACHMENT_COLOR_CHANNEL0,
                       RL_ATTACHMENT_TEXTURE2D, 0);

  if (depth)
    {
      // Depth as a texture so later passes (fog, ambient occlusion) can
      // read it
      t.depth = rlLoadTextureDepth (t.width, t.height, false);
      // Read back as exact depth values, never interpolated across edges
      rlTextureParameters (t.depth, RL_TEXTURE_MIN_FILTER,
                           RL_TEXTURE_FILTER_NEAREST);
      rlTextureParameters (t.depth, RL_TEXTURE_MAG_FILTER,
                           RL_TEXTURE_FILTER_NEAREST);
      rlFramebufferAttach (t.fbo, t.depth, RL_ATTACHMENT_DEPTH,
                           RL_ATTACHMENT_TEXTURE2D, 0);
    }

  if (!rlFramebufferComplete (t.fbo))
    {
      TraceLog (LOG_ERROR, "POST: framebuffer %ix%i is not complete",
                t.width, t.height);
    }
  rlDisableFramebuffer ();
  return t;
}

void
PostProcess::DestroyTarget (Target &t)
{
  if (t.fbo)
    rlUnloadFramebuffer (t.fbo);
  if (t.color.id)
    rlUnloadTexture (t.color.id);
  if (t.depth)
    rlUnloadTexture (t.depth);
  t = {};
}

void
PostProcess::DestroyTargets ()
{
  DestroyTarget (scene);
  DestroyTarget (reflection);
  DestroyTarget (fog);
  DestroyTarget (fogged);
  DestroyTarget (ldr);
  for (Target &t : bloomChain)
    DestroyTarget (t);
  bloomChain.clear ();
}

void
PostProcess::Resize (int width, int height)
{
  if (width == scene.width && height == scene.height && scene.fbo)
    {
      return;
    }
  DestroyTargets ();
  const int hdr = PIXELFORMAT_UNCOMPRESSED_R16G16B16A16;
  scene = CreateTarget (width, height, hdr, true);
  reflection = CreateTarget (width / 2, height / 2, hdr, true);
  // Fog is very smooth, a quarter of the resolution is plenty
  fog = CreateTarget (width / 4, height / 4, hdr, false);
  fogged = CreateTarget (width, height, hdr, false);
  ldr = CreateTarget (width, height, PIXELFORMAT_UNCOMPRESSED_R8G8B8A8,
                      false);
  int w = width;
  int h = height;
  for (int i = 0; i < BloomLevels; i++)
    {
      w = std::max (1, w / 2);
      h = std::max (1, h / 2);
      bloomChain.push_back (CreateTarget (w, h, hdr, false));
      if (w == 1 && h == 1)
        break;
    }
}

RenderTexture2D
PostProcess::AsRenderTexture (const Target &target)
{
  RenderTexture2D rt{};
  rt.id = target.fbo;
  rt.texture = target.color;
  rt.depth.id = target.depth;
  rt.depth.width = target.width;
  rt.depth.height = target.height;
  return rt;
}

void
PostProcess::BeginScene (Color clearColor)
{
  BeginTextureMode (AsRenderTexture (scene));
  ClearBackground (clearColor);
}

void
PostProcess::EndScene ()
{
  EndTextureMode ();
}

void
PostProcess::BeginReflection (Color clearColor)
{
  BeginTextureMode (AsRenderTexture (reflection));
  ClearBackground (clearColor);
}

void
PostProcess::EndReflection ()
{
  EndTextureMode ();
}

void
PostProcess::Pass (const Texture2D &src, const Target &dst, Shader shader,
                   int extraLocation, Texture2D extra)
{
  BeginTextureMode (AsRenderTexture (dst));
  BeginShaderMode (shader);
  // Must come after BeginShaderMode: raylib forgets extra textures whenever
  // it flushes its batch (which Begin*Mode does)
  if (extraLocation >= 0 && extra.id)
    {
      SetShaderValueTexture (shader, extraLocation, extra);
    }
  // Render textures are stored upside down, hence the negative height
  DrawTexturePro (src,
                  { 0, 0, static_cast<float> (src.width),
                    -static_cast<float> (src.height) },
                  { 0, 0, static_cast<float> (dst.width),
                    static_cast<float> (dst.height) },
                  { 0, 0 }, 0.0f, WHITE);
  EndShaderMode ();
  EndTextureMode ();
}

void
PostProcess::Present (const PostSettings &settings, const FogFrame &fogFrame)
{
  if (!scene.fbo)
    {
      return;
    }

  // --- Volumetric fog at half resolution, then applied to the scene
  Texture2D hdr = scene.color;
  if (fogFrame.enabled && fogFrame.density > 0.0f)
    {
      float time = static_cast<float> (GetTime ());
      int count = std::min (fogFrame.lightCount, FogFrame::MaxLights);
      SetShaderValueMatrix (fogShader, locFogInvViewProj,
                            fogFrame.invViewProjection);
      SetShaderValue (fogShader, locFogCameraPos, &fogFrame.cameraPosition,
                      SHADER_UNIFORM_VEC3);
      SetShaderValue (fogShader, locFogDensity, &fogFrame.density,
                      SHADER_UNIFORM_FLOAT);
      SetShaderValue (fogShader, locFogFalloff, &fogFrame.heightFalloff,
                      SHADER_UNIFORM_FLOAT);
      SetShaderValue (fogShader, locFogAmbient, &fogFrame.ambient,
                      SHADER_UNIFORM_VEC3);
      SetShaderValueV (fogShader, locFogLightPos, fogFrame.lightPositions,
                       SHADER_UNIFORM_VEC3, FogFrame::MaxLights);
      SetShaderValueV (fogShader, locFogLightColor, fogFrame.lightColors,
                       SHADER_UNIFORM_VEC3, FogFrame::MaxLights);
      SetShaderValueV (fogShader, locFogLightRadius, fogFrame.lightRadii,
                       SHADER_UNIFORM_FLOAT, FogFrame::MaxLights);
      SetShaderValue (fogShader, locFogLightCount, &count, SHADER_UNIFORM_INT);
      SetShaderValue (fogShader, locFogTime, &time, SHADER_UNIFORM_FLOAT);

      Texture2D depth{};
      depth.id = scene.depth;
      depth.width = scene.width;
      depth.height = scene.height;
      depth.mipmaps = 1;
      Pass (depth, fog, fogShader);
      Pass (scene.color, fogged, fogApplyShader, locFogApplyTexture,
            fog.color);
      hdr = fogged.color;
    }

  // --- Bloom: progressive down sampling ...
  const bool bloom = settings.bloom && !bloomChain.empty ();
  if (bloom)
    {
      Texture2D src = hdr;
      for (size_t i = 0; i < bloomChain.size (); i++)
        {
          float texel[2] = { 1.0f / src.width, 1.0f / src.height };
          int first = (i == 0) ? 1 : 0;
          SetShaderValue (downShader, locDownTexel, texel,
                          SHADER_UNIFORM_VEC2);
          SetShaderValue (downShader, locDownFirst, &first,
                          SHADER_UNIFORM_INT);
          Pass (src, bloomChain[i], downShader);
          src = bloomChain[i].color;
        }

      // ... and additive up sampling back to half resolution
      BeginBlendMode (BLEND_ADDITIVE);
      for (size_t i = bloomChain.size () - 1; i > 0; i--)
        {
          const Texture2D &small = bloomChain[i].color;
          float texel[2] = { 1.0f / small.width, 1.0f / small.height };
          SetShaderValue (upShader, locUpTexel, texel, SHADER_UNIFORM_VEC2);
          SetShaderValue (upShader, locUpRadius, &settings.bloomRadius,
                          SHADER_UNIFORM_FLOAT);
          SetShaderValue (upShader, locUpWeight, &settings.bloomFalloff,
                          SHADER_UNIFORM_FLOAT);
          Pass (small, bloomChain[i - 1], upShader);
        }
      EndBlendMode ();
    }

  // --- Composite + tone mapping into the LDR target
  float strength = bloom ? settings.bloomStrength : 0.0f;
  float time = static_cast<float> (GetTime ());
  SetShaderValue (compositeShader, locCompStrength, &strength,
                  SHADER_UNIFORM_FLOAT);
  SetShaderValue (compositeShader, locCompExposure, &settings.exposure,
                  SHADER_UNIFORM_FLOAT);
  SetShaderValue (compositeShader, locCompVignette, &settings.vignette,
                  SHADER_UNIFORM_FLOAT);
  SetShaderValue (compositeShader, locCompTime, &time, SHADER_UNIFORM_FLOAT);
  Pass (hdr, ldr, compositeShader, locCompBloom,
        bloom ? bloomChain[0].color : hdr);

  // --- FXAA straight to the screen
  float texel[2] = { 1.0f / ldr.width, 1.0f / ldr.height };
  int fxaa = settings.fxaa ? 1 : 0;
  SetShaderValue (fxaaShader, locFxaaTexel, texel, SHADER_UNIFORM_VEC2);
  SetShaderValue (fxaaShader, locFxaaEnabled, &fxaa, SHADER_UNIFORM_INT);
  BeginShaderMode (fxaaShader);
  DrawTexturePro (ldr.color,
                  { 0, 0, static_cast<float> (ldr.width),
                    -static_cast<float> (ldr.height) },
                  { 0, 0, static_cast<float> (GetScreenWidth ()),
                    static_cast<float> (GetScreenHeight ()) },
                  { 0, 0 }, 0.0f, WHITE);
  EndShaderMode ();
}
