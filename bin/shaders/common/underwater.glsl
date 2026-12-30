#ifndef UNDERWATER_GLSL
#define UNDERWATER_GLSL

// What the sea does to light on its way down, and on from there to an eye below the surface.
// Needs ubos/camera.glsl, ubos/environment.glsl and common/clouds.glsl

uniform vec4 u_underwater; // x = 1 if the eye is below the surface, y = height of the water there, z = seconds, w = strength of the headlamp

const vec3 WATER_FADE = vec3(0.30, 0.090, 0.078); // Share of light lost per metre. Red goes first
const vec3 WATER_GLOW = vec3(0.07, 0.62, 0.70);   // Colour of what the water scatters

bool eyeIsUnderwater()
{
    return u_underwater.x > 0.5;
}

// Waves gather sunlight into a net of bright lines. Averages about 1
float caustics(vec2 place)
{
    float net = 1.0;
    for (int i = 0; i < 2; ++i) {
        float t = u_underwater.z * (0.7 + 0.25 * float(i));
        vec2  p = place * (0.95 + 0.6 * float(i)) + 7.3 * float(i);
        p += 0.65 * vec2(sin(1.1 * p.y + t), sin(1.3 * p.x - 0.8 * t));
        p += 0.45 * vec2(sin(1.9 * p.y - 1.2 * t), sin(1.7 * p.x + t));
        vec2 lines = 1.0 - abs(sin(p));
        net *= 0.45 + 1.6 * pow(max(lines.x, lines.y), 5.0);
    }
    return net * 0.85;
}

// Sunlight that gets to a place in the water, compared to the surface
vec3 sunInWater(vec3 place, vec3 sunDir)
{
    float depth   = max(u_underwater.y - place.y, 0.0);
    vec3  bent    = -refract(-sunDir, vec3(0.0, 1.0, 0.0), 0.75);
    float focused = mix(1.0, caustics(place.xz + bent.xz / max(bent.y, 0.3) * depth), smoothstep(0.0, 0.8, depth) * exp(-0.12 * depth));
    return exp(-WATER_FADE * depth / max(bent.y, 0.3)) * focused;
}

vec3 skyInWater(vec3 place)
{
    return exp(-WATER_FADE * 1.2 * max(u_underwater.y - place.y, 0.0));
}

// What water between the eye and something adds to its colour. Sun and sky are their light at the surface
vec3 waterAhead(vec3 ray, float distanceAhead, vec3 sun, vec3 sky, vec3 sunDir)
{
    // The deeper the view goes, the less light there is to scatter
    float eyeDepth = max(u_underwater.y - u_cameraPos.y, 0.0);
    float depth    = max(eyeDepth - ray.y * min(distanceAhead, 7.0) * 0.6, 0.0);
    float towards  = max(dot(ray, sunDir), 0.0);
    vec3  light    = (sky + vec3(0.006, 0.008, 0.012) + sun * (0.35 + 0.5 * towards * towards * towards)) * exp(-WATER_FADE * 0.8 * depth);

    // Shafts of light: the same net, seen from the side
    float shafts = 0.0;
    const int STEPS = 8;
    float reach  = min(distanceAhead, 16.0);
    float start  = fract(52.9829189 * fract(dot(gl_FragCoord.xy, vec2(0.06711056, 0.00583715)))); // Hides the steps
    vec3  bent   = -refract(-sunDir, vec3(0.0, 1.0, 0.0), 0.75);
    vec2  slant  = bent.xz / max(bent.y, 0.3);
    for (int i = 0; i < STEPS; ++i) {
        float along = reach * (float(i) + start) / float(STEPS);
        vec3  place = u_cameraPos + ray * along;
        float under = u_underwater.y - place.y;
        if (under < 0.0) break;
        shafts += (caustics((place.xz + slant * under) * 0.7) - 1.0) * exp(-0.16 * along - 0.15 * under);
    }
    shafts *= reach / float(STEPS) * 0.05;

    vec3 haze = light * (1.0 - exp(-WATER_FADE * distanceAhead));

    // The headlamp's beam
    float ahead = max(dot(ray, u_cameraForward), 0.0);
    float lamp  = u_underwater.w * 0.07 * (pow(ahead, 48.0) + 0.08 * pow(ahead, 6.0)) * (1.0 - exp(-0.35 * distanceAhead));
    return WATER_GLOW * (lamp + max(haze + sun * shafts * (0.4 + 1.2 * towards * towards), 0.0));
}

vec3 throughWater(float distanceAhead)
{
    return exp(-WATER_FADE * distanceAhead);
}

#endif // UNDERWATER_GLSL
