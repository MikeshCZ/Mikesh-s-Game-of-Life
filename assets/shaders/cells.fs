#version 330

in vec3 fragPos;
in vec2 fragUV;
flat in int fragFaceAO;     // face direction | packed corner AO << 8
flat in vec4 fragColorGlow; // linear base color (already blended between
                            // states), emission strength

uniform vec3 cameraPos;
uniform vec3 lightDir;   // direction the key light travels
uniform vec3 fogColor;   // linear
uniform float fogDensity;
uniform float cellSize;
uniform float xray;      // 0 = solid, > 0 = additive hologram with this strength
uniform float time;
uniform int sectionAxis;    // -1 = no section
uniform vec2 sectionPlanes; // world coordinates of the low / high cut plane

out vec4 finalColor;

// Must match cells.vs
const vec3 N[6] = vec3[6](vec3( 1, 0, 0), vec3(-1, 0, 0), vec3(0, 1, 0),
                          vec3( 0,-1, 0), vec3( 0, 0, 1), vec3(0, 0,-1));
const vec3 T[6] = vec3[6](vec3( 0, 1, 0), vec3( 0, 0, 1), vec3(0, 0, 1),
                          vec3( 1, 0, 0), vec3( 1, 0, 0), vec3(0, 1, 0));
const vec3 B[6] = vec3[6](vec3( 0, 0, 1), vec3( 0, 1, 0), vec3(1, 0, 0),
                          vec3( 0, 0, 1), vec3( 0, 1, 0), vec3(1, 0, 0));

void main()
{
    vec3 base = fragColorGlow.rgb;
    float g = fragColorGlow.a;
    int face = fragFaceAO & 7;
    int aoBits = fragFaceAO >> 8;
    vec4 cornerAO = vec4(float(aoBits & 3), float((aoBits >> 2) & 3),
                         float((aoBits >> 4) & 3), float((aoBits >> 6) & 3)) / 3.0;
    vec3 n = gl_FrontFacing ? N[face] : -N[face];
    vec3 v = normalize(cameraPos - fragPos);
    float dist = length(cameraPos - fragPos);

    // Panel pattern: glowing band along the border, thin dark seam between
    // cells. Fades to its average when a cell covers only a few pixels.
    vec2 a = abs(fragUV);
    float edge = max(a.x, a.y);
    float w = fwidth(edge);
    float detail = 1.0 - smoothstep(0.10, 0.40, w);
    float band = smoothstep(0.78 - w, 0.78 + w, edge)
               * (1.0 - smoothstep(0.92 - w, 0.92 + w, edge));
    float seam = smoothstep(0.955 - w, 0.955 + w, edge);
    band = mix(0.20, band, detail);
    seam = mix(0.06, seam, detail);

    // Bevelled border: tilt the normal towards the nearest edge
    float bevel = smoothstep(0.90, 1.0, edge) * detail;
    vec3 edgeDir = a.x > a.y ? T[face] * sign(fragUV.x)
                             : B[face] * sign(fragUV.y);
    vec3 bn = normalize(n + edgeDir * bevel * 0.9);

    if (xray > 0.0)
    {
        // Hologram: mostly the glowing frame, faces barely visible
        vec3 holo = base * (g * (0.04 + 1.6 * band) + 0.015);
        holo *= xray * exp(-dist * fogDensity);
        finalColor = vec4(holo, 1.0);
        return;
    }

    // Voxel ambient occlusion, interpolated between the corners
    // (order: (-,-) (+,-) (+,+) (-,+))
    vec2 st = fragUV * 0.5 + 0.5;
    float ao = mix(mix(cornerAO.x, cornerAO.y, st.x), mix(cornerAO.w, cornerAO.z, st.x), st.y);
    float occlusion = mix(0.22, 1.0, ao * ao * (3.0 - 2.0 * ao));

    // Lighting: key light, hemisphere ambient, specular
    vec3 l = -lightDir;
    float key = max(dot(bn, l), 0.0);
    float hemi = 0.5 + 0.5 * bn.y;
    vec3 diffuse = base * (0.03 + 0.28 * key + 0.10 * hemi) * occlusion;
    vec3 h = normalize(l + v);
    float spec = pow(max(dot(bn, h), 0.0), 64.0) * 0.5;

    // Placeholder environment reflection (dark hall with ceiling lights)
    vec3 r = reflect(-v, bn);
    float ceiling = smoothstep(0.55, 0.95, r.y);
    float fresnel = 0.04 + 0.96 * pow(1.0 - max(dot(bn, v), 0.0), 5.0);
    vec3 reflection = vec3(0.45, 0.65, 1.0) * ceiling * 0.35 * fresnel * occlusion;

    // Emission: bright frame band, dim face, soft core
    float core = 1.0 - smoothstep(0.0, 0.8, edge);
    vec3 emission = base * g * ((0.16 + 0.18 * core * detail) * occlusion
                              + 3.0 * band * mix(0.45, 1.0, occlusion));

    vec3 color = diffuse + vec3(spec) + reflection + emission;
    color *= 1.0 - 0.85 * seam;

    // Faces lying on a section plane light up like a scanner cut
    if (sectionAxis >= 0)
    {
        float c = fragPos[sectionAxis];
        float na = n[sectionAxis];
        float eps = cellSize * 0.02;
        bool onCut = (na > 0.5 && abs(c - sectionPlanes.y) < eps)
                  || (na < -0.5 && abs(c - sectionPlanes.x) < eps);
        if (onCut)
        {
            color += base * (0.5 + 1.6 * band) + vec3(0.01, 0.03, 0.04);
        }
    }

    // Exponential distance fog
    color = mix(fogColor, color, exp(-dist * fogDensity));
    finalColor = vec4(color, 1.0);
}
