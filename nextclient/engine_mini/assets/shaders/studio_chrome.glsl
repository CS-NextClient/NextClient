in vec2 vChromeLight;

// The world chrome of the first-person weapon: the texture dimmed by the map light, then
// lifted toward white by the highlight. A zero dimming and highlight return the texture as is.
vec3 Studio_ChromeLight(vec3 rgb)
{
    vec3 base = rgb * (1.0 - vChromeLight.x);

    return base + vChromeLight.y * (1.0 - base);
}
