#version 330

// Laboratory surfaces: procedural materials lit by the cells (one point light
// per emission block) and by the lab's own lights, plus a planar reflection
// on the floor. Output is linear HDR.
//
// The cell lights are grouped (2x2x2 blocks per group). Far from a group its
// lights are replaced by one merged light, which makes the lighting about
// eight times cheaper for most of the hall.

in vec3 fragPos;
in vec3 fragNormal;
in vec4 fragColor;

uniform vec3 cameraPos;
uniform vec3 cellLightPos[64];   // sorted by group
uniform vec3 cellLightColor[64];
uniform float cellLightRadius;
uniform int cellGroupCount;
uniform int cellGroupStart[9];   // lights of group g: start[g] .. start[g + 1]
uniform vec3 cellGroupPos[8];    // merged light of each group
uniform vec3 cellGroupColor[8];
uniform vec2 cellGroupBlend;     // distance range: single lights -> merged
uniform vec3 labLightPos[8];
uniform vec3 labLightColor[8];
uniform float labLightRadius[8];
uniform int labLightCount;
uniform sampler2D reflectionTexture; // mirrored scene
uniform int useReflection;
uniform vec2 targetSize;             // size of the render target in pixels
uniform float time;

out vec4 finalColor;

const float PI = 3.14159265;
const int MAT_FLOOR = 1;
const int MAT_WALL = 2;
const int MAT_METAL = 3;
const int MAT_EMISSIVE = 4;
const int MAT_EMISSIVE_STRONG = 5;
const int MAT_CEILING = 6;
const int MAT_PEDESTAL = 7;
const int MAT_SCREEN = 8;
const int MAT_BACK_PLATE = 9;

const float HALL = 95.0;
const float CEILING = 72.0;

float Hash(vec2 p)
{
    p = fract(p * vec2(123.34, 456.21));
    p += dot(p, p + 45.32);
    return fract(p.x * p.y);
}

// Distance to the nearest line of a grid with the given cell size
vec2 GridDistance(vec2 p, vec2 size)
{
    return abs(fract(p / size + 0.5) - 0.5) * size;
}

// 1 on a line of half width w (world units), anti-aliased
float Line(float d, float w)
{
    float aa = fwidth(d) * 1.5;
    return 1.0 - smoothstep(w, w + aa, d);
}

float DistributionGGX(float nh, float a)
{
    float a2 = a * a;
    float d = nh * nh * (a2 - 1.0) + 1.0;
    return a2 / (PI * d * d + 1e-7);
}

float VisibilitySmith(float nv, float nl, float a)
{
    float k = a * 0.5;
    return 0.25 / ((nv * (1.0 - k) + k) * (nl * (1.0 - k) + k) + 1e-7);
}

vec3 FresnelSchlick(float c, vec3 f0)
{
    return f0 + (1.0 - f0) * pow(1.0 - c, 5.0);
}

void AddLight(vec3 n, vec3 v, float roughness, vec3 f0, vec3 lightPos,
              vec3 lightColor, float r2, inout vec3 diffuse, inout vec3 specular)
{
    vec3 toLight = lightPos - fragPos;
    float d2 = dot(toLight, toLight);
    vec3 l = toLight * inversesqrt(d2);
    float nl = dot(n, l);
    if (nl <= 0.0)
        return;
    vec3 irradiance = lightColor * (nl / (d2 + r2));
    diffuse += irradiance;
    vec3 h = normalize(l + v);
    float a = max(roughness * roughness, 0.003);
    specular += irradiance * DistributionGGX(max(dot(n, h), 0.0), a)
              * VisibilitySmith(max(dot(n, v), 1e-3), nl, a)
              * FresnelSchlick(max(dot(v, h), 0.0), f0);
}

void main()
{
    int material = int(fragColor.a * 255.0 + 0.5);
    vec3 base = pow(fragColor.rgb, vec3(2.2));
    vec3 n = normalize(fragNormal);
    vec3 v = normalize(cameraPos - fragPos);

    vec3 albedo = base;
    float roughness = 0.5;
    vec3 f0 = vec3(0.04);
    vec3 emission = vec3(0.0);
    float ao = 1.0;
    float reflectivity = 0.0; // planar reflection strength (floor only)

    // Contact darkening near the floor for everything standing on it
    if (material != MAT_FLOOR && material != MAT_CEILING)
        ao *= mix(0.45, 1.0, smoothstep(0.0, 3.5, fragPos.y));

    if (material == MAT_FLOOR)
    {
        // Polished tiles with bevelled edges
        vec2 p = fragPos.xz;
        vec2 tile = p / 5.0;
        float rnd = Hash(floor(tile));
        vec2 d = GridDistance(p, vec2(5.0));
        float dmin = min(d.x, d.y);
        float seam = Line(dmin, 0.03);
        float bevel = 1.0 - smoothstep(0.03, 0.22, dmin);
        vec2 f = fract(tile) - 0.5;
        vec2 tilt = d.x < d.y ? vec2(sign(f.x), 0.0) : vec2(0.0, sign(f.y));
        n = normalize(vec3(tilt.x * bevel * 0.45, 1.0, tilt.y * bevel * 0.45));

        albedo = base * (0.75 + 0.5 * rnd);
        albedo *= 1.0 - 0.7 * seam;
        roughness = mix(0.07, 0.24, rnd);
        roughness = mix(roughness, 0.8, seam);
        f0 = vec3(0.10);
        reflectivity = 1.0 - seam;

        // Glowing guide ring around the pedestal and dashed lines to the walls
        float r = length(p);
        emission += vec3(0.05, 0.45, 0.80) * 2.2 * Line(abs(r - 34.0), 0.07);
        vec2 ap = abs(p);
        float axis = min(ap.x, ap.y);
        float along = max(ap.x, ap.y);
        float dash = step(0.5, fract(along / 3.0)) * step(36.0, along) * step(along, 80.0);
        emission += vec3(0.05, 0.45, 0.80) * 1.2 * Line(axis, 0.05) * dash;

        // Ambient occlusion near the walls, the pedestal and the tanks
        float wall = HALL - max(ap.x, ap.y);
        ao *= mix(0.45, 1.0, smoothstep(0.0, 7.0, wall));
        float ped = max(ap.x, ap.y) - 28.0;
        ao *= mix(0.40, 1.0, smoothstep(0.0, 4.0, max(ped, 0.0)));
        float tank = length(ap - vec2(80.0)) - 6.0;
        ao *= mix(0.45, 1.0, smoothstep(0.0, 4.0, max(tank, 0.0)));
    }
    else if (material == MAT_WALL)
    {
        // Panels with seams and a few blinking indicator lights
        float u = abs(n.x) > abs(n.z) ? fragPos.z : fragPos.x;
        vec2 q = vec2(u, fragPos.y);
        vec2 size = vec2(4.75, 6.0);
        vec2 id = floor(q / size) + vec2(n.x * 17.0, n.z * 31.0);
        float rnd = Hash(id);
        vec2 d = GridDistance(q, size);
        float seam = Line(min(d.x, d.y), 0.04);
        albedo = base * (0.7 + 0.5 * rnd) * (1.0 - 0.6 * seam);
        roughness = mix(0.45, 0.7, rnd);
        f0 = vec3(0.05);

        vec2 f = fract(q / size);
        if (rnd > 0.84 && fragPos.y > 6.0 && fragPos.y < 44.0)
        {
            vec2 c = abs(f - vec2(0.82, 0.80));
            float lamp = step(c.x, 0.035) * step(c.y, 0.025);
            float blink = 0.35 + 0.65 * step(0.4, fract(time * 0.25 + rnd * 7.0));
            vec3 lampColor = rnd > 0.93 ? vec3(1.0, 0.45, 0.1) : vec3(0.1, 0.8, 1.0);
            emission += lampColor * lamp * blink * 3.0;
        }
        ao *= mix(0.55, 1.0, smoothstep(0.0, 6.0, CEILING - fragPos.y));
    }
    else if (material == MAT_CEILING)
    {
        vec2 d = GridDistance(fragPos.xz, vec2(7.5));
        albedo = base * (1.0 - 0.5 * Line(min(d.x, d.y), 0.05));
        roughness = 0.8;
    }
    else if (material == MAT_METAL)
    {
        albedo = base * 0.6;
        roughness = 0.32;
        f0 = vec3(0.30, 0.32, 0.36);
    }
    else if (material == MAT_PEDESTAL)
    {
        // Concentric grooves
        float d = max(abs(fragPos.x), abs(fragPos.z));
        float groove = Line(abs(fract(d / 1.6 + 0.5) - 0.5) * 1.6, 0.04);
        albedo = base * (1.0 - 0.6 * groove);
        roughness = mix(0.28, 0.6, groove);
        f0 = vec3(0.12);
    }
    else if (material == MAT_EMISSIVE)
    {
        albedo = base * 0.2;
        emission = base * 3.0;
    }
    else if (material == MAT_EMISSIVE_STRONG)
    {
        albedo = base * 0.2;
        emission = base * 10.0;
    }
    else if (material == MAT_BACK_PLATE)
    {
        // Matte, so the cells light it softly instead of as sparkles
        roughness = 0.9;
        f0 = vec3(0.02);
    }
    else if (material == MAT_SCREEN)
    {
        // Rows of "data" with a slow scroll and scanlines
        vec2 q = vec2(abs(n.x) > abs(n.z) ? fragPos.z : fragPos.x, fragPos.y);
        float row = floor(q.y * 2.5 - time * 0.6);
        float bar = step(Hash(vec2(row, floor(q.x * 0.8))), 0.65);
        float scan = 0.75 + 0.25 * sin(q.y * 60.0);
        albedo = base * 0.05;
        emission = base * (0.4 + 1.6 * bar) * scan;
        roughness = 0.1;
    }

    // --- Lighting
    vec3 diffuse = vec3(0.0);
    vec3 specular = vec3(0.0);
    float cellR2 = cellLightRadius * cellLightRadius;
    for (int g = 0; g < cellGroupCount; g++)
    {
        float merged = smoothstep(cellGroupBlend.x, cellGroupBlend.y,
                                  distance(fragPos, cellGroupPos[g]));
        vec3 groupDiffuse = vec3(0.0);
        vec3 groupSpecular = vec3(0.0);
        if (merged < 1.0)
        {
            for (int i = cellGroupStart[g]; i < cellGroupStart[g + 1]; i++)
            {
                AddLight(n, v, roughness, f0, cellLightPos[i], cellLightColor[i],
                         cellR2, groupDiffuse, groupSpecular);
            }
        }
        vec3 mergedDiffuse = vec3(0.0);
        vec3 mergedSpecular = vec3(0.0);
        if (merged > 0.0)
        {
            AddLight(n, v, roughness, f0, cellGroupPos[g], cellGroupColor[g],
                     cellR2, mergedDiffuse, mergedSpecular);
        }
        diffuse += mix(groupDiffuse, mergedDiffuse, merged);
        specular += mix(groupSpecular, mergedSpecular, merged);
    }
    for (int i = 0; i < labLightCount; i++)
    {
        AddLight(n, v, roughness, f0, labLightPos[i], labLightColor[i],
                 labLightRadius[i] * labLightRadius[i], diffuse, specular);
    }
    vec3 ambient = mix(vec3(0.0025, 0.0030, 0.0040), vec3(0.0070, 0.0085, 0.0120),
                       n.y * 0.5 + 0.5);

    // --- Planar reflection of the scene in the floor
    vec3 reflection = vec3(0.0);
    if (useReflection == 1 && reflectivity > 0.0)
    {
        vec2 uv = gl_FragCoord.xy / targetSize + n.xz * 0.05;
        float blur = roughness * 0.02;
        vec3 sum = texture(reflectionTexture, uv).rgb;
        sum += texture(reflectionTexture, uv + vec2( 0.7,  0.3) * blur).rgb;
        sum += texture(reflectionTexture, uv + vec2(-0.6,  0.6) * blur).rgb;
        sum += texture(reflectionTexture, uv + vec2(-0.4, -0.8) * blur).rgb;
        sum += texture(reflectionTexture, uv + vec2( 0.5, -0.6) * blur).rgb;
        sum += texture(reflectionTexture, uv + vec2( 1.0, -0.1) * blur).rgb;
        vec3 fresnel = FresnelSchlick(max(dot(n, v), 0.0), f0);
        reflection = sum / 6.0 * fresnel * reflectivity * (1.0 - roughness);
        // The reflection already shows the lights, keep only a soft sheen
        specular *= 0.25;
    }

    vec3 color = albedo * (diffuse + ambient) * ao
               + specular * mix(1.0, ao, 0.6)
               + emission
               + reflection;
    finalColor = vec4(color, 1.0);
}
