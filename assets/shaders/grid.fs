#version 330

// Lines along the cell borders of a plane: a fixed width in pixels at any
// distance, with smooth edges

in vec2 fragCell; // position inside the plane, in cells

uniform vec3 color;      // linear
uniform float opacity;   // 0..1
uniform float lineWidth; // in pixels

out vec4 finalColor;

void main()
{
    // Size of one pixel in cells and the distance to the nearest border in
    // pixels
    vec2 pixel = max(fwidth(fragCell), vec2(1e-6));
    vec2 border = abs(fract(fragCell + 0.5) - 0.5) / pixel;
    float line = clamp(lineWidth * 0.5 + 0.5 - min(border.x, border.y),
                       0.0, 1.0);
    // Far away the lines are denser than the pixels and melt into a flat
    // shimmering area: fade them out
    float cellPixels = 1.0 / max(pixel.x, pixel.y);
    line *= smoothstep(1.5, 4.0, cellPixels / max(lineWidth, 1.0));
    if (line <= 0.0)
        discard;
    finalColor = vec4(color, opacity * line);
}
