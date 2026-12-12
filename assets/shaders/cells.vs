#version 330

// One visible cell face per instance (FaceInstance, 8 bytes)
layout(location = 10) in vec4 instanceCell;  // x, y, z, face direction
layout(location = 11) in vec4 instanceState; // state, previous state, AO, flags

uniform mat4 mvp;
uniform vec3 gridOrigin; // world position of the minimum grid corner
uniform float cellSize;  // world size of one cell
uniform float cellScale; // 1 = cells touch, < 1 = gaps between cells
uniform float transition; // 0 = previous generation, 1 = current one
uniform vec3 palette[32]; // linear base color per state
uniform float glow[32];   // emission strength per state

// Kept small: the GPU stores the outputs of every vertex, with millions of
// faces that costs more than the shading itself
out vec3 fragPos;
out vec2 fragUV;              // -1..1 across the face
flat out int fragFaceAO;      // face direction | packed corner AO << 8
flat out vec4 fragColorGlow;  // linear base color, emission strength

// Face normal, tangent and bitangent with cross(T, B) == N, so the corners
// below are counter-clockwise when seen from outside
const vec3 N[6] = vec3[6](vec3( 1, 0, 0), vec3(-1, 0, 0), vec3(0, 1, 0),
                          vec3( 0,-1, 0), vec3( 0, 0, 1), vec3(0, 0,-1));
const vec3 T[6] = vec3[6](vec3( 0, 1, 0), vec3( 0, 0, 1), vec3(0, 0, 1),
                          vec3( 1, 0, 0), vec3( 1, 0, 0), vec3(0, 1, 0));
const vec3 B[6] = vec3[6](vec3( 0, 0, 1), vec3( 0, 1, 0), vec3(1, 0, 0),
                          vec3( 0, 0, 1), vec3( 0, 1, 0), vec3(1, 0, 0));

// Indexed quad (indices 0 1 2, 0 2 3): gl_VertexID is the corner
const vec2 CORNERS[4] = vec2[4](vec2(-1,-1), vec2( 1,-1), vec2( 1, 1), vec2(-1, 1));

void main()
{
    int face = int(instanceCell.w + 0.5);
    int state = int(instanceState.x + 0.5);
    int previous = int(instanceState.y + 0.5);

    // Transition between the generations
    float t = smoothstep(0.0, 1.0, transition);
    float size = 1.0;
    vec3 color;
    float g;
    if (previous == 0)
    {
        // Newborn cell grows (fast start, soft landing)
        float s = 1.0 - transition;
        size = 1.0 - s * s;
        color = palette[state];
        g = glow[state] * (1.0 + 1.5 * s); // flash when born
    }
    else if (state == 0)
    {
        // Vanishing cell shrinks and fades
        size = 1.0 - t;
        color = palette[previous];
        g = glow[previous] * (1.0 - t);
    }
    else
    {
        color = mix(palette[previous], palette[state], t);
        g = mix(glow[previous], glow[state], t);
    }

    vec2 corner = CORNERS[gl_VertexID];
    vec3 center = gridOrigin + (instanceCell.xyz + 0.5) * cellSize;
    // Flag 1: full size face, closes the gaps behind the surface layer
    float scale = instanceState.w > 0.5 ? 1.0 : cellScale;
    float halfSize = 0.5 * cellSize * scale * size;
    vec3 position = center + (N[face] + T[face] * corner.x + B[face] * corner.y) * halfSize;

    fragPos = position;
    fragUV = corner;
    fragFaceAO = face | (int(instanceState.z + 0.5) << 8);
    fragColorGlow = vec4(color, g);
    gl_Position = mvp * vec4(position, 1.0);
}
