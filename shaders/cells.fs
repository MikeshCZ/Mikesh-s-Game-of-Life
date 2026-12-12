#version 330

in vec3 fragPos;
in vec3 fragNormal;
in vec2 fragUV;
flat in int fragState;

uniform vec3 palette[32]; // base color per state
uniform float glow[32];   // emission strength per state
uniform vec3 cameraPos;
uniform vec3 lightDir;    // direction the light travels
uniform vec3 fogColor;
uniform float fogDensity;

out vec4 finalColor;

void main()
{
    vec3 base = palette[fragState];
    float g = glow[fragState];
    vec3 n = normalize(fragNormal);
    vec3 v = normalize(cameraPos - fragPos);

    // Panel pattern: glowing frame along the cell border with a thin dark
    // seam between cells. Fades out when a cell covers only a few pixels.
    vec2 a = abs(fragUV);
    float edge = max(a.x, a.y);
    float w = fwidth(edge);
    float frame = smoothstep(0.80 - w, 0.80 + w, edge);
    float seam = smoothstep(0.95 - w, 0.95 + w, edge);
    float detail = 1.0 - smoothstep(0.12, 0.45, w);
    frame = mix(0.36, frame, detail);
    seam = mix(0.10, seam, detail);

    // Lighting: key light, sky/ground hemisphere and a bit of specular
    vec3 l = -lightDir;
    float key = max(dot(n, l), 0.0);
    float hemi = 0.5 + 0.5 * n.y;
    vec3 lit = base * (0.10 + 0.50 * key + 0.25 * hemi);
    vec3 h = normalize(l + v);
    float spec = pow(max(dot(n, h), 0.0), 48.0) * 0.30;

    vec3 emissive = base * g * (0.30 + 1.10 * frame * (1.0 - seam));
    float fresnel = pow(1.0 - max(dot(n, v), 0.0), 3.0);

    vec3 color = lit * (1.0 - 0.5 * g) + emissive + spec + base * fresnel * 0.25 * g;
    color *= 1.0 - 0.55 * seam;

    // Exponential distance fog
    float dist = length(cameraPos - fragPos);
    color = mix(color, fogColor, 1.0 - exp(-dist * fogDensity));

    // Soft shoulder until the HDR pipeline arrives
    color = color / (1.0 + 0.35 * max(color - 0.65, 0.0));

    finalColor = vec4(color, 1.0);
}
