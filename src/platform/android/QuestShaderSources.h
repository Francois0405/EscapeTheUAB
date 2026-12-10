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
void main() {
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
    // Same scene fog as PC: first three metres clear; distance from each real eye.
    float clear = exp(-uFogDensity * max(length(vWorldPosition - uCameraPosition) - 3.0, 0.0));
    vec3 fogLinear = vec3(0.00109, 0.00170, 0.00386); // PC gamma fog (0.045, 0.055, 0.080)
    outColor = vec4(mix(fogLinear * uExposure, linearColor, clear), base.a);
})";

} // namespace entornvgi::platform::android
