#version 330

// One visible cell face per instance, packed as 4 bytes:
// x, y, z, (face direction | state << 3)
layout(location = 10) in vec4 instanceData;

uniform mat4 mvp;
uniform vec3 gridOrigin; // world position of the minimum grid corner
uniform float cellSize;  // world size of one cell
uniform float cellScale; // 1 = cells touch, < 1 = gaps between cells

out vec3 fragPos;
out vec3 fragNormal;
out vec2 fragUV; // -1..1 across the face
flat out int fragState;

// Face normal, tangent and bitangent with cross(T, B) == N, so the corners
// below are counter-clockwise when seen from outside
const vec3 N[6] = vec3[6](vec3( 1, 0, 0), vec3(-1, 0, 0), vec3(0, 1, 0),
                          vec3( 0,-1, 0), vec3( 0, 0, 1), vec3(0, 0,-1));
const vec3 T[6] = vec3[6](vec3( 0, 1, 0), vec3( 0, 0, 1), vec3(0, 0, 1),
                          vec3( 1, 0, 0), vec3( 1, 0, 0), vec3(0, 1, 0));
const vec3 B[6] = vec3[6](vec3( 0, 0, 1), vec3( 0, 1, 0), vec3(1, 0, 0),
                          vec3( 0, 0, 1), vec3( 0, 1, 0), vec3(1, 0, 0));

const vec2 CORNERS[6] = vec2[6](vec2(-1,-1), vec2( 1,-1), vec2( 1, 1),
                                vec2(-1,-1), vec2( 1, 1), vec2(-1, 1));

void main()
{
    int bits = int(instanceData.w + 0.5);
    int face = bits & 7;
    int state = bits >> 3;

    vec2 corner = CORNERS[gl_VertexID];
    vec3 center = gridOrigin + (instanceData.xyz + 0.5) * cellSize;
    float halfSize = 0.5 * cellSize * cellScale;
    vec3 position = center + (N[face] + T[face] * corner.x + B[face] * corner.y) * halfSize;

    fragPos = position;
    fragNormal = N[face];
    fragUV = corner;
    fragState = state;
    gl_Position = mvp * vec4(position, 1.0);
}
