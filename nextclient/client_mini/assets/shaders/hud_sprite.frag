#version 120
uniform sampler2D sprite;
uniform bool coverage_from_rgb;
varying vec4 tint;

void main()
{
    vec4 texel = texture2D(sprite, gl_TexCoord[0].xy);
    float coverage = coverage_from_rgb ? max(max(texel.r, texel.g), texel.b) : texel.a;
    gl_FragColor = vec4(tint.rgb, tint.a * coverage);
}
