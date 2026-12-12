#version 330

// Combine the HDR scene with bloom, apply exposure and vignette, tone map
// with AgX and dither to avoid banding in the dark gradients.

in vec2 fragTexCoord;
uniform sampler2D texture0;     // HDR scene
uniform sampler2D bloomTexture; // blurred scene (half resolution)
uniform float bloomStrength;
uniform float exposure;
uniform float vignette;
uniform float time;

out vec4 finalColor;

// AgX tone mapping, polynomial fit by Benjamin Wrensch (MIT licence),
// based on Troy Sobotka's AgX
vec3 AgxContrast(vec3 x)
{
    vec3 x2 = x * x;
    vec3 x4 = x2 * x2;
    return 15.5 * x4 * x2 - 40.14 * x4 * x + 31.96 * x4
         - 6.868 * x2 * x + 0.4298 * x2 + 0.1191 * x - 0.00232;
}

vec3 Agx(vec3 color)
{
    const mat3 inset = mat3(0.842479062253094, 0.0423282422610123, 0.0423756549057051,
                            0.0784335999999992, 0.878468636469772, 0.0784336,
                            0.0792237451477643, 0.0791661274605434, 0.879142973793104);
    const float minEv = -12.47393;
    const float maxEv = 4.026069;
    color = inset * color;
    color = clamp(log2(max(color, vec3(1e-10))), minEv, maxEv);
    color = (color - minEv) / (maxEv - minEv);
    return AgxContrast(color);
}

// "Punchy" look: a bit more contrast and saturation, suits the neon cells
vec3 AgxLook(vec3 color)
{
    float luma = dot(color, vec3(0.2126, 0.7152, 0.0722));
    color = pow(max(color, vec3(0.0)), vec3(1.30));
    return luma + 1.30 * (color - luma);
}

vec3 AgxToDisplay(vec3 color)
{
    const mat3 outset = mat3(1.19687900512017, -0.0528968517574562, -0.0529716355144438,
                             -0.0980208811401368, 1.15190312990417, -0.0980434501171241,
                             -0.0990297440797205, -0.0989611768448433, 1.15107367264116);
    return clamp(outset * color, 0.0, 1.0);
}

float Hash(vec2 p)
{
    return fract(sin(dot(p, vec2(12.9898, 78.233))) * 43758.5453);
}

void main()
{
    vec2 uv = fragTexCoord;
    vec3 hdr = texture(texture0, uv).rgb;
    vec3 bloom = texture(bloomTexture, uv).rgb;
    vec3 color = (hdr + bloom * bloomStrength) * exposure;

    vec2 p = uv - 0.5;
    color *= 1.0 - vignette * smoothstep(0.25, 0.95, length(p) * 1.35);

    color = AgxToDisplay(AgxLook(Agx(color)));

    // Triangular dither, one 8 bit step
    float n = Hash(gl_FragCoord.xy + fract(time) * 61.0)
            + Hash(gl_FragCoord.xy * 1.37 + fract(time) * 17.0) - 1.0;
    color += n / 255.0;

    finalColor = vec4(color, 1.0);
}
