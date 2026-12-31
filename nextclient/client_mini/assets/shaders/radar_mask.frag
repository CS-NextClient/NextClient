#version 120
uniform sampler2D uTex;
uniform sampler2D uLayerMask;
uniform vec2 uLayerSpan;
uniform bool uLayerTextured;
uniform vec2 uCenter;
uniform float uRadius;
uniform float uFeather;
uniform float uGamma;
uniform float uSquare;
uniform float uPremultiplied;
uniform float uAlphaAa;
uniform float uMode; // 0 = map mask, 1 = ring
uniform float uRingInner;
uniform vec4 uRingColor;
uniform vec3 uFadeColor; // flashbang wash applied to every radar pixel
uniform float uFadeAmt;

varying vec2 vScreen;

vec4 SampleMap(vec2 uv)
{
    vec4 center = texture2D(uTex, uv);
    if (uAlphaAa < 0.5)
    {
        return center;
    }

    vec2 dx = dFdx(uv);
    vec2 dy = dFdy(uv);
    vec4 s0 = texture2D(uTex, uv - 0.125 * dx - 0.375 * dy);
    vec4 s1 = texture2D(uTex, uv + 0.375 * dx - 0.125 * dy);
    vec4 s2 = texture2D(uTex, uv - 0.375 * dx + 0.125 * dy);
    vec4 s3 = texture2D(uTex, uv + 0.125 * dx + 0.375 * dy);
    float alpha = 0.25 * (s0.a + s1.a + s2.a + s3.a);

    // Newly covered pixels need a color from the opaque side of the contour.
    vec4 source = center;
    if (source.a == 0.0)
    {
        source = s0;
        if (s1.a > source.a) { source = s1; }
        if (s2.a > source.a) { source = s2; }
        if (s3.a > source.a) { source = s3; }
    }

    return source.a > 0.0 ? vec4(source.rgb * (alpha / source.a), alpha) : vec4(0.0);
}

float FloorEdge(vec2 uv)
{
    vec2 pixel = 1.0 / uLayerSpan;
    vec4 neighbors = vec4(
        texture2D(uLayerMask, uv + vec2(pixel.x, 0.0)).r,
        texture2D(uLayerMask, uv - vec2(pixel.x, 0.0)).r,
        texture2D(uLayerMask, uv + vec2(0.0, pixel.y)).r,
        texture2D(uLayerMask, uv - vec2(0.0, pixel.y)).r
    );

    // A clamped sample outside the map repeats the last texel of the floor.
    neighbors *= step(pixel.xxyy, vec4(1.0 - uv.x, uv.x, 1.0 - uv.y, uv.y));
    vec4 missing = 1.0 - neighbors;
    float peak = max(max(missing.x, missing.y), max(missing.z, missing.w));
    return clamp(dot(missing, vec4(0.55)) + 0.35 * peak, 0.0, 1.0);
}

vec3 LayerColor(vec2 uv, vec4 sampleColor)
{
    vec3 surface = sampleColor.rgb / max(sampleColor.a, 0.001);
    float brightness = dot(surface, vec3(0.25, 0.65, 0.10));
    vec3 other = mix(vec3(brightness), surface, 0.60) * 0.63 + vec3(0.006, 0.008, 0.012);

    float lift = (1.0 - brightness) * mix(uLayerTextured ? 0.06 : 0.04, 0.28, brightness);
    vec3 current = clamp(mix(vec3(brightness), surface, 1.35) + lift, 0.0, 1.0);

    vec3 outline = uLayerTextured ? vec3(0.74, 0.84, 0.91) : vec3(0.78, 0.88, 0.80);
    current = mix(current, outline, 0.46 * FloorEdge(uv));

    // The mask uses mipmaps and can extend beyond the antialiased color silhouette.
    float coverage = min(texture2D(uLayerMask, uv).r, sampleColor.a);
    return current * coverage + other * (sampleColor.a - coverage);
}

void main()
{
    vec2 dd = abs(vScreen - uCenter);
    float d = (uSquare > 0.5) ? max(dd.x, dd.y) : length(dd);
    if (uMode > 0.5)
    {
        float a = smoothstep(uRingInner - uFeather, uRingInner + uFeather, d)
                * (1.0 - smoothstep(uRadius - uFeather, uRadius + uFeather, d));

        gl_FragColor = vec4(mix(uRingColor.rgb, uFadeColor, uFadeAmt), uRingColor.a * a);
        return;
    }

    vec4 c = SampleMap(gl_TexCoord[0].xy);
    if (uPremultiplied > 0.5 && uLayerSpan.x > 0.0)
    {
        c.rgb = LayerColor(gl_TexCoord[0].xy, c);
    }

    c *= gl_Color;
    float coverage = 1.0 - smoothstep(uRadius - uFeather, uRadius, d);
    c.a *= coverage;

    if (uPremultiplied > 0.5)
    {
        c.rgb *= coverage;
    }

    if (uGamma > 0.0)
    {
        c.rgb = pow(c.rgb, vec3(uGamma));
    }

    c.rgb = mix(c.rgb, uFadeColor * (uPremultiplied > 0.5 ? c.a : 1.0), uFadeAmt);

    gl_FragColor = c;
}
