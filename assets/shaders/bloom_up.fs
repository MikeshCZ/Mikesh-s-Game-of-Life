#version 330

// Bloom up sampling: 3x3 tent filter, added on top of the next larger level

in vec2 fragTexCoord;
uniform sampler2D texture0;
uniform vec2 srcTexel; // size of one source texel in uv
uniform float radius;  // filter radius in source texels
uniform float weight;  // < 1 keeps the widest levels from hazing the image

out vec4 finalColor;

vec3 Fetch(vec2 offset)
{
    return texture(texture0, fragTexCoord + offset * srcTexel * radius).rgb;
}

void main()
{
    vec3 result = Fetch(vec2(0.0)) * 4.0
                + (Fetch(vec2( 0.0,  1.0)) + Fetch(vec2(-1.0,  0.0))
                 + Fetch(vec2( 1.0,  0.0)) + Fetch(vec2( 0.0, -1.0))) * 2.0
                + (Fetch(vec2(-1.0,  1.0)) + Fetch(vec2( 1.0,  1.0))
                 + Fetch(vec2(-1.0, -1.0)) + Fetch(vec2( 1.0, -1.0)));
    finalColor = vec4(result / 16.0 * weight, 1.0);
}
