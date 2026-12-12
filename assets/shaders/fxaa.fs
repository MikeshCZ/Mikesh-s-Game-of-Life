#version 330

// Fast approximate anti-aliasing (after Timothy Lottes' FXAA, simplified
// "console" variant). Runs on the tone mapped image.

in vec2 fragTexCoord;
uniform sampler2D texture0;
uniform vec2 texel;  // size of one texel in uv
uniform int enabled;

out vec4 finalColor;

const float ReduceMin = 1.0 / 128.0;
const float ReduceMul = 1.0 / 8.0;
const float SpanMax = 8.0;

float Luma(vec3 c)
{
    return dot(c, vec3(0.299, 0.587, 0.114));
}

void main()
{
    vec2 uv = fragTexCoord;
    vec3 rgbM = texture(texture0, uv).rgb;
    if (enabled == 0)
    {
        finalColor = vec4(rgbM, 1.0);
        return;
    }

    float lumaNW = Luma(texture(texture0, uv + vec2(-1.0, -1.0) * texel).rgb);
    float lumaNE = Luma(texture(texture0, uv + vec2( 1.0, -1.0) * texel).rgb);
    float lumaSW = Luma(texture(texture0, uv + vec2(-1.0,  1.0) * texel).rgb);
    float lumaSE = Luma(texture(texture0, uv + vec2( 1.0,  1.0) * texel).rgb);
    float lumaM = Luma(rgbM);
    float lumaMin = min(lumaM, min(min(lumaNW, lumaNE), min(lumaSW, lumaSE)));
    float lumaMax = max(lumaM, max(max(lumaNW, lumaNE), max(lumaSW, lumaSE)));

    // Direction along the edge
    vec2 dir = vec2(-((lumaNW + lumaNE) - (lumaSW + lumaSE)),
                     ((lumaNW + lumaSW) - (lumaNE + lumaSE)));
    float reduce = max((lumaNW + lumaNE + lumaSW + lumaSE) * 0.25 * ReduceMul, ReduceMin);
    float scale = 1.0 / (min(abs(dir.x), abs(dir.y)) + reduce);
    dir = clamp(dir * scale, vec2(-SpanMax), vec2(SpanMax)) * texel;

    vec3 rgbA = 0.5 * (texture(texture0, uv + dir * (1.0 / 3.0 - 0.5)).rgb
                     + texture(texture0, uv + dir * (2.0 / 3.0 - 0.5)).rgb);
    vec3 rgbB = rgbA * 0.5 + 0.25 * (texture(texture0, uv - dir * 0.5).rgb
                                   + texture(texture0, uv + dir * 0.5).rgb);
    float lumaB = Luma(rgbB);
    finalColor = vec4((lumaB < lumaMin || lumaB > lumaMax) ? rgbA : rgbB, 1.0);
}
