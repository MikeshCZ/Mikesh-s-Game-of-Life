#version 330

// Put the (low resolution) fog over the full resolution scene

in vec2 fragTexCoord;
uniform sampler2D texture0;   // HDR scene
uniform sampler2D fogTexture; // rgb = in-scattered light, a = transmittance

out vec4 finalColor;

void main()
{
    vec3 scene = texture(texture0, fragTexCoord).rgb;
    vec4 fog = texture(fogTexture, fragTexCoord);
    finalColor = vec4(scene * fog.a + fog.rgb, 1.0);
}
