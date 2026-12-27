// ==============================================================================
// == orbFancyCompound.glsl =====================================================
// == The orb fancy compound shape: a body ellipsoid, one extra ellipsoid      ==
// == (hair, cap, wings...) and two spherical eyes. Shared by orbFancy.frag    ==
// == and orbFancyShadow.frag so the two passes can never drift.               ==
// ==                                                                          ==
// == Rays are moved into the character's local axes (x = forward, y = left,   ==
// == z = up, orb radius = 1) without normalising the direction, so t is the   ==
// == same distance as along the world ray.                                    ==
// ==                                                                          ==
// == Requires common/raySphere.glsl, orb/orbData.glsl and ubos/orbFancy.glsl. ==
// ==============================================================================
#ifndef ORB_FANCY_COMPOUND_GLSL
#define ORB_FANCY_COMPOUND_GLSL

const int FANCY_NONE      = -1;
const int FANCY_BODY      = 0;
const int FANCY_PART      = 1;
const int FANCY_LEFT_EYE  = 2;
const int FANCY_RIGHT_EYE = 3;

struct FancyHit {
    int   type;     // One of the FANCY_ constants
    float t;        // Distance along the ray
    vec3  unitPos;  // Hit point on the unit sphere the part was stretched from
};

// Columns are the character's forward, left and up axes in world space
mat3 fancyBasis(OrbData orb)
{
    vec3 forward = orb.forwardAndRadius.xyz;
    vec3 up      = orb.upPadded.xyz;
    return mat3(forward, cross(up, forward), up);
}

Ray fancyLocalRay(Ray ray, vec3 centre, mat3 basis, float radius)
{
    return Ray((ray.origin - centre) * basis / radius, ray.dir * basis / radius);
}

// Rotation about the left axis, from the part's own axes to the character's
mat3 fancyPartRotation(OrbFancyShape shape)
{
    float c = cos(shape.partCentreAndPitch.w);
    float s = sin(shape.partCentreAndPitch.w);
    return mat3(c, 0.0, -s,   0.0, 1.0, 0.0,   s, 0.0, c);
}

// Works from the closest approach to the centre, which stays accurate far from the camera
void intersectUnitSphere(vec3 origin, vec3 dir, int type, inout FancyHit best)
{
    float invLenSq = 1.0 / dot(dir, dir);
    float tMid     = -dot(origin, dir) * invLenSq;
    vec3  nearest  = origin + tMid * dir;
    float h        = 1.0 - dot(nearest, nearest);
    if (h < 0.0) return;

    float tHalf = sqrt(h * invLenSq);
    float t     = (tMid - tHalf > 0.0) ? tMid - tHalf : tMid + tHalf;
    if (t <= 0.0 || t >= best.t) return;

    best = FancyHit(type, t, nearest + (t - tMid) * dir);
}

FancyHit intersectOrbFancy(Ray ray, OrbFancyShape shape)
{
    FancyHit best = FancyHit(FANCY_NONE, 1e10, vec3(0.0));

    vec3 bodyScale = shape.bodyScaleAndEyeRadius.xyz;
    intersectUnitSphere(ray.origin / bodyScale, ray.dir / bodyScale, FANCY_BODY, best);

    mat3 partRotation = fancyPartRotation(shape);
    intersectUnitSphere((ray.origin - shape.partCentreAndPitch.xyz) * partRotation / shape.partScale.xyz,
                        ray.dir * partRotation / shape.partScale.xyz, FANCY_PART, best);

    float eyeRadius = shape.bodyScaleAndEyeRadius.w;
    vec3  eyeCentre = shape.eyeCentreAndSpecies.xyz;
    intersectUnitSphere((ray.origin - eyeCentre) / eyeRadius, ray.dir / eyeRadius, FANCY_LEFT_EYE, best);
    eyeCentre.y = -eyeCentre.y;
    intersectUnitSphere((ray.origin - eyeCentre) / eyeRadius, ray.dir / eyeRadius, FANCY_RIGHT_EYE, best);

    return best;
}

#endif // ORB_FANCY_COMPOUND_GLSL
