#version 330

in vec3 vertexPosition;
in vec2 vertexTexCoord; // position inside the plane, in cells

uniform mat4 mvp;

out vec2 fragCell;

void main()
{
    fragCell = vertexTexCoord;
    gl_Position = mvp * vec4(vertexPosition, 1.0);
}
