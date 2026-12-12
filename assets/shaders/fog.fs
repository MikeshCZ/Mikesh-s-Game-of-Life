#version 330

// Volumetric fog: march from the camera to the scene depth and collect the
// light scattered towards the camera (cell lights and lab lights). Height
// fog, denser near the floor. Output: rgb = in-scattered light,
// a = transmittance.

in vec2 fragTexCoord;
uniform sampler2D texture0; // scene depth
uniform mat4 invViewProj;
uniform float density;       // extinction at floor level (per world unit)
uniform float heightFalloff; // how fast the fog thins out with height
uniform vec3 ambientLight;
uniform vec3 lightPos[12];
uniform vec3 lightColor[12];
uniform float lightRadius[12];
uniform int lightCount;
uniform float time;

out vec4 finalColor;

const int STEPS = 16;
const float MAX_DISTANCE = 320.0;

float Hash(vec2 p)
{
    return fract(sin(dot(p, vec2(12.9898, 78.233))) * 43758.5453);
}

// Henyey-Greenstein phase function (integrates to 1 over the sphere)
float Phase(float cosTheta)
{
    const float g = 0.35;
    const float invFourPi = 0.0795775;
    float g2 = g * g;
    float x = 1.0 + g2 - 2.0 * g * cosTheta;
    return invFourPi * (1.0 - g2) / (x * sqrt(x));
}

void main()
{
    float depth = texture(texture0, fragTexCoord).r;
    vec2 ndc = fragTexCoord * 2.0 - 1.0;
    vec4 world = invViewProj * vec4(ndc, depth * 2.0 - 1.0, 1.0);
    world.xyz /= world.w;
    // The ray starts on the near plane: right at the camera in perspective,
    // a different point for every pixel in an orthographic view
    vec4 start = invViewProj * vec4(ndc, -1.0, 1.0);
    vec3 origin = start.xyz / start.w;

    vec3 ray = world.xyz - origin;
    float rayLength = max(length(ray), 1e-4);
    vec3 dir = ray / rayLength;
    float dist = min(rayLength, MAX_DISTANCE);
    float stepLength = dist / float(STEPS);
    float jitter = Hash(gl_FragCoord.xy + fract(time * 7.0) * vec2(17.0, 31.0));

    vec3 inscatter = vec3(0.0);
    float transmittance = 1.0;
    for (int i = 0; i < STEPS; i++)
    {
        vec3 p = origin + dir * ((float(i) + jitter) * stepLength);
        float sigma = density * exp(-max(p.y, 0.0) * heightFalloff);

        vec3 light = ambientLight;
        for (int j = 0; j < lightCount; j++)
        {
            vec3 toLight = lightPos[j] - p;
            float d2 = dot(toLight, toLight);
            float r2 = lightRadius[j] * lightRadius[j];
            light += lightColor[j] * Phase(dot(dir, toLight * inversesqrt(d2))) / (d2 + r2);
        }

        float opticalDepth = sigma * stepLength;
        float stepTransmittance = exp(-opticalDepth);
        inscatter += transmittance * light * (1.0 - stepTransmittance);
        transmittance *= stepTransmittance;
    }
    finalColor = vec4(inscatter, transmittance);
}
