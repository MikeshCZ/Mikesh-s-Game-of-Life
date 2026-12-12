#version 330

// Bloom down sampling: 13 tap filter (Jimenez, "Next Generation Post
// Processing in Call of Duty: Advanced Warfare"). The first pass weights the
// samples by brightness (Karis average) so tiny very bright spots don't
// flicker.

in vec2 fragTexCoord;
uniform sampler2D texture0;
uniform vec2 srcTexel;  // size of one source texel in uv
uniform int firstPass;

out vec4 finalColor;

float KarisWeight(vec3 c)
{
    return 1.0 / (1.0 + dot(c, vec3(0.2126, 0.7152, 0.0722)));
}

vec3 Fetch(vec2 offset)
{
    return texture(texture0, fragTexCoord + offset * srcTexel).rgb;
}

void main()
{
    vec3 a = Fetch(vec2(-2.0,  2.0));
    vec3 b = Fetch(vec2( 0.0,  2.0));
    vec3 c = Fetch(vec2( 2.0,  2.0));
    vec3 d = Fetch(vec2(-2.0,  0.0));
    vec3 e = Fetch(vec2( 0.0,  0.0));
    vec3 f = Fetch(vec2( 2.0,  0.0));
    vec3 g = Fetch(vec2(-2.0, -2.0));
    vec3 h = Fetch(vec2( 0.0, -2.0));
    vec3 i = Fetch(vec2( 2.0, -2.0));
    vec3 j = Fetch(vec2(-1.0,  1.0));
    vec3 k = Fetch(vec2( 1.0,  1.0));
    vec3 l = Fetch(vec2(-1.0, -1.0));
    vec3 m = Fetch(vec2( 1.0, -1.0));

    vec3 result;
    if (firstPass == 1)
    {
        vec3 g0 = (a + b + d + e) * 0.25;
        vec3 g1 = (b + c + e + f) * 0.25;
        vec3 g2 = (d + e + g + h) * 0.25;
        vec3 g3 = (e + f + h + i) * 0.25;
        vec3 g4 = (j + k + l + m) * 0.25;
        float w0 = KarisWeight(g0) * 0.125;
        float w1 = KarisWeight(g1) * 0.125;
        float w2 = KarisWeight(g2) * 0.125;
        float w3 = KarisWeight(g3) * 0.125;
        float w4 = KarisWeight(g4) * 0.5;
        result = (g0 * w0 + g1 * w1 + g2 * w2 + g3 * w3 + g4 * w4)
               / (w0 + w1 + w2 + w3 + w4);
    }
    else
    {
        result = e * 0.125
               + (a + c + g + i) * 0.03125
               + (b + d + f + h) * 0.0625
               + (j + k + l + m) * 0.125;
    }
    finalColor = vec4(max(result, vec3(0.0)), 1.0);
}
