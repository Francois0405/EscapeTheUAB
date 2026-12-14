#pragma once

// GLSL sources of the original Quest scene shader that other code needs to read as text. Kept in a header with no
// Android or GL includes so that a desktop unit test can feed the REAL text to the GLES patcher
// (src/rendering/GlesPhongPatch.h), which splices pieces of this shader into phong_shdrML.

namespace entornvgi::platform::android {

inline constexpr char kQuestFragmentShader[] = R"(
#version 300 es
precision highp float;
const int MAX_LIGHTS = 17;
in vec4 vFlashlightClip;
in vec3 vWorldPosition;
in vec3 vWorldNormal;
in vec2 vUv;
uniform vec4 uBaseColor;
uniform sampler2D uTexture;
uniform bool uHasTexture;
uniform sampler2D uNormalMap;
uniform bool uHasNormalMap;
uniform float uNormalMapStrength;
uniform bool uWorldTiling;
uniform vec2 uTileSize;
uniform mat4 uXrToGame;  // world tiling must use game coordinates (Z up), as phong_shdrML.vert does
uniform vec4 uHintFlat;      // hidden-piece outline: rgb, opacity
uniform vec4 uHintLamp[2];   // hidden-piece lamps: position (game space), strength
uniform int uLightCount;
uniform vec4 uLightPosition[MAX_LIGHTS];
uniform vec4 uLightColor[MAX_LIGHTS];
uniform vec4 uLightSpot[MAX_LIGHTS]; // direction in XR world, outer cone cosine
uniform vec4 uLightAttenuation[MAX_LIGHTS]; // quadratic, linear, constant, inner cone cosine
uniform vec3 uCameraPosition;
uniform float uFogDensity;
uniform float uDirectScale;
uniform float uAmbientBase;
uniform float uExposure;
uniform float uIndirectIntensity;
uniform vec3 uIndirectFloorColor;
uniform vec3 uIndirectSkyColor;
uniform vec3 uMaterialEmission;
uniform vec2 uQuestClueLight; // gamma floor, optional ceiling
// Hardware depth comparison; GL_LINEAR filters the neighbouring depth comparisons.
uniform highp sampler2DShadow uFlashlightShadowMap;
float headlampVisibility(vec4 clip, float normalFacing) {
    if (clip.w <= 0.04) return 1.0;
    vec3 ndc = clip.xyz / clip.w;
    if (any(greaterThan(abs(ndc.xy),vec2(1.0))) || ndc.z >= 1.0 || ndc.z <= -1.0)
        return 1.0;
    const float nearPlane = 0.04, farPlane = 9.0;
    float bias = max(0.003, clip.w * 0.0015) + 0.012 * (1.0 - clamp(normalFacing,0.0,1.0));
    float receiver = max(nearPlane, clip.w - bias);
    float reference = farPlane * (receiver - nearPlane) / ((farPlane - nearPlane) * receiver);
    return textureProj(uFlashlightShadowMap, vec4(ndc.xy * 0.5 + 0.5, reference, 1.0));
}
uniform vec4 uQuestAccentTop;    // position (game space), strength
uniform vec4 uQuestAccentAxis;    // outward normal, two-sided door flag
uniform vec2 uQuestAccentSize;    // half-width, height
float questAccent(vec3 position, vec3 normal) {
    if (uQuestAccentTop.w <= 0.0) return 0.0;
    vec3 d = position - uQuestAccentTop.xyz;
    vec3 axis = uQuestAccentAxis.xyz;
    vec3 right = cross(vec3(0,0,1), axis);
    float h = -d.z;
    float width = uQuestAccentSize.x, height = uQuestAccentSize.y;
    float spread = 1.0 - smoothstep(width * 0.78, width + 0.25, abs(dot(d,right)));
    float vertical = smoothstep(-0.25,-0.01,h) * (1.0 - 0.55 * smoothstep(0.10,height,h));
    vertical *= 1.0 - smoothstep(height,height+0.20,h);
    float depth = 1.0 - smoothstep(0.14, uQuestAccentAxis.w > 0.5 ? 1.05 : 0.55, abs(dot(d,axis)));
    float facing = dot(normal,axis);
    facing = uQuestAccentAxis.w > 0.5 ? max(0.42,abs(facing)) : max(0.0,facing);
    return uQuestAccentTop.w * spread * vertical * depth * facing;
}
out vec4 outColor;
float hash21(vec2 p)
{
    p = fract(p * vec2(123.34, 456.21));
    p += dot(p, p + 45.32);
    return fract(p.x * p.y);
}
float valueNoise(vec2 p)
{
    vec2 i = floor(p);
    vec2 f = fract(p);
    f = f * f * (3.0 - 2.0 * f);
    return mix(mix(hash21(i), hash21(i + vec2(1.0, 0.0)), f.x),
               mix(hash21(i + vec2(0.0, 1.0)), hash21(i + vec2(1.0)), f.x), f.y);
}
// Local fill without light slots (src/rendering/LocalFill.h): maze lift and specimen capsule glow.
uniform float uMazeFill;          // 0 = off
uniform vec4 uMazeFillRect;       // xMin, yMin, xMax, yMax (game metres)
uniform vec4 uSpecimenFill;       // capsule base (game space), strength (0 = off)
vec3 localFill(vec3 p, vec3 n, float viewDistance)
{
    vec3 fill = vec3(0.0);
    if (uMazeFill > 0.0) {
        vec2 d = min(p.xy - uMazeFillRect.xy, uMazeFillRect.zw - p.xy);
        float inside = smoothstep(0.0, 0.08, min(d.x, d.y));
        // Floor darker than walls and the two wall directions differ, so corners and turns read.
        float facing = n.z > 0.7 ? 1.05 : (n.z < -0.7 ? 0.35 : mix(0.62, 1.0, abs(n.x)));
        float height = n.z > 0.7 ? 1.0 : mix(0.55, 1.0, smoothstep(-3.05, -1.6, p.z));
        float falloff = mix(0.42, 1.0, 1.0 - smoothstep(2.0, 11.0, viewDistance));
        fill += vec3(0.80, 0.90, 1.0) * uMazeFill * inside * facing * height * falloff;
    }
    if (uSpecimenFill.w > 0.0) {
        vec3 q = p - uSpecimenFill.xyz;
        float radial = length(q.xy);
        if (radial < 1.9 && q.z < 2.45) {
            vec3 fromRing = normalize(vec3(0.0, 0.0, 0.1) - q + vec3(0.0, 0.0, 1.0e-4));
            vec3 fromCap = normalize(vec3(0.0, 0.0, 2.15) - q);
            float inGlass = 1.0 - smoothstep(0.72, 0.80, radial);
            float lit = 0.30 + 0.75 * max(dot(n, fromRing), 0.0) * (1.0 - smoothstep(0.2, 1.7, q.z))
                + 0.55 * max(dot(n, fromCap), 0.0);
            float spill = 0.30 * (1.0 - smoothstep(0.75, 1.9, radial)) * (1.0 - smoothstep(0.1, 0.4, q.z));
            fill += vec3(0.20, 0.95, 0.52) * uSpecimenFill.w * mix(spill, 1.7 * lit, inGlass);
        }
    }
    return fill;
}

// HIRITY_CORRUPTION_V9: precomputed surface masks (atlas) revealed by the run clock. No lights, no per-branch work.
// Atlas channels (data, not albedo): R dark coverage, G emissive core, B normalised appearance time, A pulse phase.
// Region tables are generated (src/rendering/InfectionLayout.h); INF_REGIONS must match kRegionCount.
#define INF_REGIONS 24
uniform float uInfectionTime;          // run seconds; <= 0 = this object receives no infection (default 0 is safe)
uniform float uInfectionActivity;      // 0..1 temporary Hirity reaction (never moves the progression)
uniform vec3 uInfectionGreen;
uniform vec3 uInfectionLilac;
uniform vec3 uInfectionBase;
uniform vec4 uInfectionParams;         // transitionStart, transitionEnd, spatialSpread, revealSoft
uniform float uInfectionMaskSeconds;
uniform sampler2D uInfectionMask;
uniform vec4 uInfRegA[INF_REGIONS];    // uMin, uMax, vMin, vMax (world metres on the tangent axes)
uniform vec4 uInfRegB[INF_REGIONS];    // plane, signed axis (+-1 x, +-2 y, +-3 z), tolerance, 0
uniform vec4 uInfRegC[INF_REGIONS];    // atlas x, y, w, h
bool infectionLocate(vec3 p, vec3 n, out vec2 atlasUv)
{
    atlasUv = vec2(0.0);
    for (int k = 0; k < INF_REGIONS; ++k)
    {
        vec4 b = uInfRegB[k];
        int ax = clamp(int(abs(b.y) + 0.5) - 1, 0, 2);
        if (abs(p[ax] - b.x) > b.z) continue;
        if (n[ax] * sign(b.y) < 0.55) continue;
        vec2 q = (ax == 2) ? p.xy : ((ax == 1) ? p.xz : p.yz);
        vec4 a = uInfRegA[k];
        vec2 uv = vec2((q.x - a.x) / (a.y - a.x), (q.y - a.z) / (a.w - a.z));
        if (uv.x < 0.0 || uv.y < 0.0 || uv.x > 1.0 || uv.y > 1.0) continue;
        vec4 c = uInfRegC[k];
        atlasUv = c.xy + uv * c.zw;
        return true;
    }
    return false;
}
vec3 infectionApply(vec3 color, vec3 p, vec3 n)
{
    if (uInfectionTime <= 0.0) return color;
    vec2 atlasUv;
    bool found = infectionLocate(p, n, atlasUv);
    vec4 m = texture(uInfectionMask, atlasUv);      // unconditional fetch keeps derivatives valid
    if (!found) return color;
    float T = uInfectionTime;
    float appear = m.b * uInfectionMaskSeconds;
    float vis = smoothstep(appear, appear + uInfectionParams.w, T);
    float dark = m.r * vis;
    if (dark <= 0.004) return color;
    float core = m.g * vis;
    // Moderate spatial variation: not every point turns lilac at the same moment.
    float sp = valueNoise(vec2(p.x + p.y * 0.37, p.z * 1.7 + p.y * 0.61) * 1.15);
    float k = smoothstep(uInfectionParams.x, uInfectionParams.y, T + (sp - 0.5) * uInfectionParams.z);
    vec3 glow = mix(uInfectionGreen, uInfectionLilac, k);
    float act = clamp(uInfectionActivity, 0.0, 1.0);
    float pulse = 1.0 - (0.16 + 0.24 * act) * (0.5 + 0.5 * sin(T * 1.35 + m.a * 6.2831 + sp * 4.0));
    float level = (0.62 + 0.55 * act) * pulse;
    // Growth front glows briefly; the dark layer keeps the original texture visible around and beneath.
    float front = 1.0 - smoothstep(appear, appear + uInfectionParams.w * 3.5, T);
    vec3 carbon = uInfectionBase * (1.05 + 0.7 * sp) + color * 0.14;
    color = mix(color, carbon, dark * 0.9);
    color += glow * (core * level + front * core * 0.9);
    color += glow * (0.16 * dark * dark * level);
    return color;
}

void main() {
    if (uHintFlat.a > 0.0) { outColor = vec4(pow(uHintFlat.rgb, vec3(2.2)), uHintFlat.a); return; }
    vec3 normal = normalize(vWorldNormal);
    vec2 uv = vUv;
    if (uWorldTiling) {
        vec3 p = (uXrToGame * vec4(vWorldPosition, 1.0)).xyz;
        vec3 n = abs(mat3(uXrToGame) * normal);
        vec2 tile = max(uTileSize, vec2(0.1));
        if (n.z >= n.x && n.z >= n.y) uv = p.xy / tile;
        else if (n.x >= n.y) uv = p.yz / tile;
        else uv = p.xz / tile;
    }
    if (uHasNormalMap) {
        vec3 dp1 = dFdx(vWorldPosition);
        vec3 dp2 = dFdy(vWorldPosition);
        vec2 duv1 = dFdx(uv);
        vec2 duv2 = dFdy(uv);
        float determinant = duv1.x * duv2.y - duv1.y * duv2.x;
        if (abs(determinant) > 1.0e-8) {
            vec3 tangent = (dp1 * duv2.y - dp2 * duv1.y) / determinant;
            vec3 bitangent = (-dp1 * duv2.x + dp2 * duv1.x) / determinant;
            tangent = normalize(tangent - normal * dot(normal, tangent));
            bitangent = normalize(bitangent - normal * dot(normal, bitangent) - tangent * dot(tangent, bitangent));
            if (dot(cross(tangent, bitangent), normal) < 0.0) bitangent = -bitangent;
            vec3 mapped = texture(uNormalMap, uv).rgb * 2.0 - 1.0;
            mapped.xy *= clamp(uNormalMapStrength, 0.0, 1.0);
            normal = normalize(mat3(tangent, bitangent, normal) * normalize(mapped));
        }
    }
    vec4 base = uBaseColor;
    if (uHasTexture) base *= texture(uTexture, uv);
    // Quest atmosphere: cheap, full-resolution approximation of desktop Phong.
    // XR has Y-up. Clue readability is handled separately, not by global fill.
    float hemi = clamp(normal.y * 0.5 + 0.5, 0.0, 1.0);
    vec3 indirectColor = mix(uIndirectFloorColor, uIndirectSkyColor, hemi);
    vec3 illumination = vec3(0.075 + 0.075 * hemi) + indirectColor * uAmbientBase;
    float nearbyLamp = 0.0;
    for (int i = 0; i < MAX_LIGHTS; ++i) {
        if (i >= uLightCount) break;
        if (i == 0 && uLightPosition[0].w < 0.5) continue;
        vec3 delta = uLightPosition[i].xyz - vWorldPosition;
        float d = max(length(delta), 0.02);
        // Keep lamps local. This is not a shadow-map or portal occlusion pass.
        if (d >= 11.0) continue;
        vec3 L = delta / d;
        vec4 spot = uLightSpot[i];
        vec4 coeff = uLightAttenuation[i];
        float cone = smoothstep(spot.w, coeff.w, dot(-L, spot.xyz));
        float rangeFade = 1.0 - smoothstep(7.0, 11.0, d);
        float attenuation = rangeFade / max(coeff.z + coeff.y * d + coeff.x * d * d, 0.01);
        float diffuse = max(dot(normal, L), 0.0);
        if (i == 0) {
            // Light the surface, not a screen-space disc or the whole room.
            if (cone > 0.001 && diffuse > 0.001 && d < 9.0) {
                float visibility = headlampVisibility(vFlashlightClip, diffuse);
                float falloff = smoothstep(0.08,0.28,d) * (1.0-smoothstep(6.0,9.0,d));
                illumination += visibility * min(uLightColor[i].rgb*diffuse*cone*attenuation*falloff,vec3(1.05));
            }
            continue;
        }
        illumination += clamp(uLightColor[i].rgb * diffuse * cone * attenuation, 0.0, 1.0) * uDirectScale;
        nearbyLamp = max(nearbyLamp, (1.0 - smoothstep(2.0, 7.0, d)) * clamp(attenuation, 0.0, 1.0));
    }
    illumination += indirectColor * uIndirectIntensity * nearbyLamp * (0.45 + 0.55 * hemi);
    illumination += localFill((uXrToGame * vec4(vWorldPosition, 1.0)).xyz, normalize(mat3(uXrToGame) * normal),
        length(vWorldPosition - uCameraPosition));
    // Match the gamma-space lighting of desktop while retaining sRGB textures.
    // Soft compression only for bright overlaps; leave normal lamp highlights visible.
    illumination = illumination / (vec3(1.0) + 0.28 * illumination);
    vec3 linearColor = base.rgb * pow(max(illumination, vec3(0.0)), vec3(2.2));
    // An authored image is not a light bulb: a texture-proportional floor preserves
    // dark ink, colours and contrast, unlike adding a constant white MTL emission.
    if ((!uHasTexture || uQuestClueLight.x <= 0.0) && uQuestAccentTop.w <= 0.0)
        linearColor += pow(clamp(uMaterialEmission, 0.0, 1.0), vec3(2.2));
    linearColor *= uExposure;
    if (uHasTexture && uQuestClueLight.x > 0.0)
        linearColor = max(linearColor, base.rgb * pow(vec3(uQuestClueLight.x), vec3(2.2)));
    if (uHasTexture && uQuestClueLight.y > 0.0)
        linearColor = min(linearColor, base.rgb * pow(vec3(uQuestClueLight.y), vec3(2.2)));
    if (uQuestAccentTop.w > 0.0) {
        float a = questAccent((uXrToGame * vec4(vWorldPosition,1.0)).xyz,
            normalize(mat3(uXrToGame) * normal));
        vec3 tint = uQuestAccentAxis.w > 0.5 ? vec3(1.0,0.93,0.80) : vec3(0.92,0.98,1.0);
        linearColor = max(linearColor, base.rgb * pow(tint * a, vec3(2.2)));
    }
    // V9 works in the same gamma space as the desktop shader (shared function text), in game coordinates.
    if (uInfectionTime > 0.0) {
        vec3 infP = (uXrToGame * vec4(vWorldPosition,1.0)).xyz;
        vec3 infN = normalize(mat3(uXrToGame) * normal);
        vec3 gamma = pow(max(linearColor,vec3(0.0)),vec3(1.0/2.2));
        linearColor = pow(max(infectionApply(gamma,infP,infN),vec3(0.0)),vec3(2.2));
    }
    for (int i = 0; i < 2; ++i) {
        if (uHintLamp[i].w <= 0.0) continue;
        vec3 toLamp = uHintLamp[i].xyz - (uXrToGame * vec4(vWorldPosition,1.0)).xyz;
        float distanceToLamp = length(toLamp);
        float near = 1.0 - smoothstep(0.12, 1.1, distanceToLamp);
        float facing = distanceToLamp < 0.12 ? 1.0 : clamp((dot(normalize(mat3(uXrToGame) * normal), toLamp / distanceToLamp) + 0.25) / 0.6, 0.0, 1.0);
        float help = uHintLamp[i].w * near * facing;
        linearColor += pow(vec3(1.0,0.68,0.25) * (0.42 * help * help + 0.08 * help), vec3(2.2)) + base.rgb * (0.5 * help);
    }
    // Same scene fog as PC: first three metres clear; distance from each real eye.
    float clear = exp(-uFogDensity * max(length(vWorldPosition - uCameraPosition) - 3.0, 0.0));
    vec3 fogLinear = vec3(0.00109, 0.00170, 0.00386); // PC gamma fog (0.045, 0.055, 0.080)
    outColor = vec4(mix(fogLinear * uExposure, linearColor, clear), base.a);
})";

} // namespace entornvgi::platform::android
