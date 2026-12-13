#version 120
varying vec4 tint;

void main()
{
    gl_Position = ftransform();
    gl_TexCoord[0] = gl_MultiTexCoord0;
    tint = gl_Color;
}
