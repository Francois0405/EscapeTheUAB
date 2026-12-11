//******** PRACTICA VISUALITZACI� GR�FICA INTERACTIVA (EE-UAB)
//******** Entorn b�sic VS2026 amb interf�cie MFC/GLFW i Status Bar
//******** Enric Marti (Setembre 2026)
// phong_shdrML.frag: Fragment Program en GLSL en versi� OpenGL 3.3 o 4.60 per a implementar:
//     a) Iluminaci� de Gouraud
//     b) Fonts de llum puntuals o direccionals
//     c) Fonts de llum restringides
//     d) Atenuaci� de fonts de llum
//     e) Modus d'assignaci� de textura MODULATE o DECAL
//     f) Calcul component a de transpar�ncia segons color sigui provinent de material o de VAO
//     g) Algorisme incremental iluminaci� Phong encapsulat en phongModel()

#version 330 core

#define MaxLights 17
uniform bool uMaterialEmission;
#define MaxOccluders 12
#define MaxIndirectOccluders 24
#define MaxFlashlightOccluders 24
#define MaxPortalWallOccluders 32
#define MaxAnimatedOccluders 24
uniform int uOccluderCount;
uniform int uIndirectOccluderCount;
struct PhongOccluderData
{
	mat4 worldToLocal;
	vec4 halfSize;
};
layout(std140) uniform PhongOccludersBlock
{
	PhongOccluderData directOccluders[MaxOccluders];
	PhongOccluderData indirectOccluders[MaxIndirectOccluders];
	PhongOccluderData flashlightOccluders[MaxFlashlightOccluders];
	PhongOccluderData portalWallOccluders[MaxPortalWallOccluders];
	PhongOccluderData animatedOccluders[MaxAnimatedOccluders];
};
uniform float uLampEmissionScale;
// Benchmark kill switches (see src/rendering/LightingFeatureMask.h). 0 = original behaviour; an unset uniform reads 0.
uniform int uLightingFeatureMask;
#ifdef ENTORN_BAKED_LIGHTING
// Desktop only (the loader injects the define). Geometry-only data baked on a worker thread (see LightVisibilityBake.h):
//  - uLightVis0..3: visibility of lamp channel c (4 per texture) from each voxel, fine grid.
//  - uLightBounce0..3: bounce probe availability per lamp channel at unit luminance, half-resolution grid. It is
//    multiplied by the lamp's CURRENT luminance, so dimming, colour, blackouts and flicker never need a new bake.
//  - uLightVisChannel[slot]: bake channel of the lamp in each shader slot, or -1 when that lamp is new, moved or
//    edited since the bake: it then uses the exact per-fragment ray casts.
uniform bool uBakedLighting;
uniform sampler3D uLightVis0;
uniform sampler3D uLightVis1;
uniform sampler3D uLightVis2;
uniform sampler3D uLightVis3;
uniform sampler3D uLightBounce0;
uniform sampler3D uLightBounce1;
uniform sampler3D uLightBounce2;
uniform sampler3D uLightBounce3;
uniform int uLightVisChannel[MaxLights];
uniform vec3 uLightVisOrigin;
uniform vec3 uLightVisInvSize;
uniform float uLightVisVoxel;
#endif
// Optional desktop depth atlas. Defaults to false on Quest and standalone tests.
uniform bool uFlashlightShadowEnabled;
uniform mat4 uFlashlightShadowVP;
uniform sampler2D uFlashlightShadowMap;

// ---- L14- Estructures Font de LLum i Material (coeficients reflectivitat).
struct Light
{	bool sw_light;		// Booleana que indica si llum encesa (TRUE) o apagada (FALSE).
	vec4 position;		// Posici� de la font de llum, en Coord. M�n o C�mera (Punt de Vista).
	vec4 ambient;		// Intensitat (r,g,b,a) de llum ambient de la font.
	vec4 diffuse;		// Intensitat (r,g,b,a) de llum difusa de la font.
	vec4 specular;		// Intensitat (r,g,b,a) de la llum especular de la font
	vec3 attenuation;	// Atenuaci� de la font per dist�ncia: .x (quadr�tica), .y (lineal), .z (constant).
	bool restricted;	// Booleana si font de llum restringida (TRUE) o no (FALSE).
	vec3 spotDirection;	// Vector de direcci� de la font restringida (Coord. M�n).
	float spotCosCutoff;
	float spotInnerCosCutoff;
	bool areaSource;
	vec3 areaAxisU;
	vec3 areaAxisV;
	vec2 areaHalfSize;
	float spotExponent;	// Exponent per al c�lcul intenstitat font restringida segons model Warn.
};

struct Material
{	vec4 emission;		// Coeficient d'emissi� (r,g,b,a) del material.
	vec4 ambient;		// Coeficient de reflectivitat ambient (r,g,b,a) del material.
        vec4 diffuse;		// Coeficient de reflectivitat difusa (r,g,b,a) del material.
	vec4 specular;		// Coeficient de reflectivitat especular (r,g,b,a) del material.
	float shininess;	// Exponent per al coeficient de reflectivitat especular del material (1,500).
};

// ---- L40- Variables in
in vec3 vertexPV;		// V�rtex en coordenades c�mera (Punt de Vista).
in vec3 vertexNormalPV;		// Normal en coordenades c�mera (Punt de Vista).
in vec2 vertexTexCoord;		// Coordenades textura.
in vec4 vertexColor;		// Color (r,g,b,a) del v�rtex.
in vec3 vertexWorldPosition;	// Posicion interpolada en coordenadas de mundo.

// ---- L46- Variables uniform
uniform mat4 normalMatrix;	// �the transpose of the inverse of the gl_ModelViewMatrix.� 
uniform mat4 projectionMatrix;	// Projection Matrix
uniform mat4 viewMatrix; 	// View Matrix
uniform mat4 modelMatrix;	// Model Matrix

uniform sampler2D texture0;	// Imatge textura
uniform bool textur;		// Booleana d�activaci� (TRUE) de textures o no (FALSE).
uniform bool flag_invert_y;	// Booleana que activa la inversi� coordenada textura t (o Y) a 1.0-cty segons llibreria SOIL (TRUE) o no (FALSE).
uniform sampler2D uNormalMap;
uniform bool uHasNormalMap;
uniform float uNormalMapStrength;
uniform bool modulate;		// Booleana d'activaci� de barreja color textura- color intensitat llum (TRUE) o nom�s color textura (FALSE)
uniform bool fixedLight;	// Booleana que defineix la font de llum fixe en Coordenades M�n (TRUE) o no (FALSE).
uniform bool sw_material;	// Booleana que indica si el color del v�rtex ve del Material emission, ambient, diffuse, specular (TRUE) o del vector de color del v�rtex in_Color (FALSE)
uniform bvec4 sw_intensity;	// Filtre per a cada tipus de reflexi�: Emissiva (sw_intensity[0]), Ambient (sw_intensity[1]), Difusa (sw_intensity[2]) o Especular (sw_intensity[2]).
uniform vec4 LightModelAmbient;	// Intensitat de llum ambient (r,g,b,a)-
uniform Light LightSource[MaxLights];	// Vector de fonts de llum.
uniform Material material;	// Vector de coeficients reflectivitat de materials.
uniform float uDirtStrength;
uniform float uIndirectIntensity;
uniform float uIndirectAmbientBase;
uniform float uSceneDirectScale;
uniform vec3 uIndirectFloorColor;
uniform vec3 uIndirectSkyColor;
uniform int uLightingDebugMode; // 0=final, 1=ambient, 2=directa, 3=indirecta, 4=normales, 5=albedo
uniform float uDirtScale;
uniform float uDirtSeed;
uniform float uTextureEmission;
uniform bool uMobileSurface;
uniform float uFogDensity;	// Niebla por distancia (estilo retro). 0 = desactivada.

// ---- L63- Variables out
out vec4 FragColor; 		// Color fragment (r,g,b,a)

// One shared test for apertures and animated doors (direct, bounce and phone).
// The endpoint bias is in metres, not local GLB units; a receiver on the near
// face is illuminated, but a receiver beyond the full slab is shadowed.
bool portalBoxBlocks(PhongOccluderData box, vec3 origin, vec3 target, float margin)
{
    vec3 a = (box.worldToLocal * vec4(origin, 1.0)).xyz;
    vec3 b = (box.worldToLocal * vec4(target, 1.0)).xyz;
    vec3 h = box.halfSize.xyz;
    if (any(greaterThan(min(a,b), h)) || any(lessThan(max(a,b), -h))) return false;
    vec3 ray = b - a;
    float enter = 0.0, leave = 1.0;
    for (int axis = 0; axis < 3; ++axis)
    {
        if (abs(ray[axis]) < 1.0e-7)
        {
            if (abs(a[axis]) > h[axis]) return false;
        }
        else
        {
            float t0 = (-h[axis] - a[axis]) / ray[axis];
            float t1 = ( h[axis] - a[axis]) / ray[axis];
            enter = max(enter, min(t0,t1));
            leave = min(leave, max(t0,t1));
            if (leave < enter) return false;
        }
    }
    return leave > max(enter, margin) && leave < 1.0 - margin;
}

bool portalBlocks(vec3 origin, vec3 target)
{
    float distance = length(target-origin);
    if (distance < 1.0e-4) return false;
    float margin = 0.005 / distance;
    if ((uLightingFeatureMask & 128) != 0) return false;
    for (int i = 0; i < MaxAnimatedOccluders; ++i)
    {
        if (animatedOccluders[i].halfSize.w < 0.5) break;
        if (portalBoxBlocks(animatedOccluders[i], origin, target, margin)) return true;
    }
    for (int i = 0; i < MaxPortalWallOccluders; ++i)
    {
        if (portalWallOccluders[i].halfSize.w < 0.5) break;
        if (portalBoxBlocks(portalWallOccluders[i], origin, target, margin)) return true;
    }
    return false;
}

#ifdef ENTORN_BAKED_LIGHTING
// Animated doors only: the static architecture is already folded into the baked grid.
bool animatedBlocks(vec3 origin, vec3 target)
{
    float distance = length(target-origin);
    if (distance < 1.0e-4) return false;
    float margin = 0.005 / distance;
    for (int i = 0; i < MaxAnimatedOccluders; ++i)
    {
        if (animatedOccluders[i].halfSize.w < 0.5) break;
        if (portalBoxBlocks(animatedOccluders[i], origin, target, margin)) return true;
    }
    return false;
}
#endif

bool segmentoBloqueadoPorArquitectura(vec3 origenMundo, vec3 destinoMundo)
{
	vec3 segmento = destinoMundo - origenMundo;
	float longitudSegmento = length(segmento);
	if (longitudSegmento < 1.0e-4) return false;
	float margenT = 0.01 / longitudSegmento;
 for (int indice = 0; indice < MaxOccluders; ++indice)
	{
		if (indice >= uOccluderCount || (uLightingFeatureMask & 4) != 0) break;
		vec3 origen = (directOccluders[indice].worldToLocal * vec4(origenMundo, 1.0)).xyz;
		vec3 destino = (directOccluders[indice].worldToLocal * vec4(destinoMundo, 1.0)).xyz;
		vec3 direccion = destino - origen;
		bool origenDentro = all(lessThanEqual(abs(origen), directOccluders[indice].halfSize.xyz + vec3(1.0e-5)));
		bool destinoDentro = all(lessThanEqual(abs(destino), directOccluders[indice].halfSize.xyz + vec3(1.0e-5)));
		// Si el emisor ha atravesado una pared/caja, esta sigue bloqueando la luz
		// que sale hacia el otro lado. El punto receptor dentro de la misma caja
		// queda exento para no auto-ocluir la superficie que toca el emisor.
		if (origenDentro && !destinoDentro) return true;
		float entrada = 0.0;
		float salida = 1.0;
		bool interseca = true;
		for (int eje = 0; eje < 3; ++eje)
		{
			if (abs(direccion[eje]) < 1.0e-7)
			{
				if (origen[eje] < -directOccluders[indice].halfSize[eje] || origen[eje] > directOccluders[indice].halfSize[eje])
					interseca = false;
			}
			else
			{
				float t0 = (-directOccluders[indice].halfSize[eje] - origen[eje]) / direccion[eje];
				float t1 = ( directOccluders[indice].halfSize[eje] - origen[eje]) / direccion[eje];
				entrada = max(entrada, min(t0, t1));
				salida = min(salida, max(t0, t1));
			}
		}
		// No auto-sombrear el emisor ni la cara receptora que coincide con la caja.
		if (interseca && entrada <= salida && salida > margenT && salida < 1.0 - margenT)
			return true;
	}
	return portalBlocks(origenMundo, destinoMundo);
}

// Separate local shadow test for slot 3. A narrow bias protects the receiver's
// own collider; grazing rays fade instead of drawing a hard circular boundary.
// Coarse collision geometry is an approximation, not a triangle shadow map.
float flashlightVisibility(vec3 originWorld, vec3 targetWorld)
{
    float distance = length(targetWorld - originWorld);
    if (distance < 1.0e-4) return 1.0;
    float visibility = 1.0;
    for (int i = 0; i < MaxFlashlightOccluders; ++i)
    {
        if (flashlightOccluders[i].halfSize.w < 0.5) break;
        vec3 a = (flashlightOccluders[i].worldToLocal * vec4(originWorld, 1.0)).xyz;
        vec3 b = (flashlightOccluders[i].worldToLocal * vec4(targetWorld, 1.0)).xyz;
        vec3 halfSize = flashlightOccluders[i].halfSize.xyz;
        if (all(lessThanEqual(abs(a), halfSize)) ||
            all(lessThanEqual(abs(b), halfSize + vec3(0.015)))) continue;
        // A small proportional inset avoids self-shadow from coarse boxes;
        // preserve thin puzzle pieces and doors instead of erasing them.
        vec3 inset = min(halfSize * 0.15, vec3(0.012));
        halfSize -= inset;
        vec3 ray = b - a;
        float enter = 0.0, leave = 1.0;
        bool hit = true;
        for (int axis = 0; axis < 3; ++axis)
        {
            if (abs(ray[axis]) < 1.0e-7)
            {
                if (abs(a[axis]) > halfSize[axis]) hit = false;
            }
            else
            {
                float t0 = (-halfSize[axis] - a[axis]) / ray[axis];
                float t1 = ( halfSize[axis] - a[axis]) / ray[axis];
                enter = max(enter, min(t0, t1));
                leave = min(leave, max(t0, t1));
            }
        }
        if (!hit || leave <= enter || leave >= 1.0) continue;
        float penetration = (leave - enter) * distance;
        float behind = (1.0 - leave) * distance;
        float softWidth = min(0.05, max(0.006, min(min(halfSize.x, halfSize.y), halfSize.z) * 0.6));
        float shadow = smoothstep(0.0, softWidth, penetration) * smoothstep(0.015, 0.06, behind);
        visibility = min(visibility, 1.0 - shadow);
        if (visibility < 0.001) return 0.0;
    }
    return visibility;
}

// Convert the stored perspective depth to metres along the light view axis.
// Values match FlashlightShadow::Near/Far. texelFetch bypasses Quest's
// gamma wrapper for colour textures; no hardware comparison sampler is needed.
float flashlightDepthVisibility(vec3 position, float normalFacing)
{
    vec4 clip = uFlashlightShadowVP * vec4(position,1.0);
    if (clip.w <= 0.04) return 1.0;
    vec3 ndc = clip.xyz / clip.w;
    if (any(greaterThan(abs(ndc.xy),vec2(1.0))) || ndc.z >= 1.0 || ndc.z <= -1.0)
        return 1.0;
    const float nearPlane = 0.04, farPlane = 14.0;
    ivec2 size = textureSize(uFlashlightShadowMap,0);
    ivec2 pixel = ivec2((ndc.xy * 0.5 + 0.5) * vec2(size));
    float bias = max(0.003, clip.w * 0.0015) + 0.012 * (1.0 - clamp(normalFacing,0.0,1.0));
    float lit = 0.0;
    // 3x3 PCF softens the transition without drawing a screen-space disc.
    for (int y = -1; y <= 1; ++y)
        for (int x = -1; x <= 1; ++x)
        {
            ivec2 tap = clamp(pixel + ivec2(x,y), ivec2(0), size - ivec2(1));
            float depth = texelFetch(uFlashlightShadowMap, tap, 0).r;
            float stored = nearPlane * farPlane / (farPlane - depth * (farPlane - nearPlane));
            lit += step(clip.w - bias, stored);
        }
    return lit / 9.0;
}

bool segmentoBloqueadoParaRebote(vec3 origenMundo, vec3 destinoMundo)
{
	vec3 segmento = destinoMundo - origenMundo;
	float longitudSegmento = length(segmento);
	if (longitudSegmento < 1.0e-4) return false;
	float margenT = 0.01 / longitudSegmento;
	for (int indice = 0; indice < MaxIndirectOccluders; ++indice)
	{
		if (indice >= uIndirectOccluderCount) break;
		vec3 origen = (indirectOccluders[indice].worldToLocal * vec4(origenMundo, 1.0)).xyz;
		vec3 destino = (indirectOccluders[indice].worldToLocal * vec4(destinoMundo, 1.0)).xyz;
		vec3 direccion = destino - origen;
		bool origenDentro = all(lessThanEqual(abs(origen), indirectOccluders[indice].halfSize.xyz + vec3(1.0e-5)));
		bool destinoDentro = all(lessThanEqual(abs(destino), indirectOccluders[indice].halfSize.xyz + vec3(1.0e-5)));
		if (origenDentro && !destinoDentro) return true;
		float entrada = 0.0;
		float salida = 1.0;
		bool interseca = true;
		for (int eje = 0; eje < 3; ++eje)
		{
			if (abs(direccion[eje]) < 1.0e-7)
			{
				if (origen[eje] < -indirectOccluders[indice].halfSize[eje] ||
					origen[eje] > indirectOccluders[indice].halfSize[eje]) interseca = false;
			}
			else
			{
				float t0 = (-indirectOccluders[indice].halfSize[eje] - origen[eje]) / direccion[eje];
				float t1 = ( indirectOccluders[indice].halfSize[eje] - origen[eje]) / direccion[eje];
				entrada = max(entrada, min(t0, t1));
				salida = min(salida, max(t0, t1));
			}
		}
		if (interseca && entrada <= salida && salida > margenT && salida < 1.0 - margenT)
			return true;
	}
	return portalBlocks(origenMundo, destinoMundo);
}

vec3 phongModel(inout int numMat, inout float aValue)
{
// ---- L68- Calcul variables previes
    //mat4 NormalMatrix = transpose(inverse(viewMatrix * modelMatrix));
    vec3 N = normalize(vertexNormalPV);
    if (uHasNormalMap && (uLightingFeatureMask & 32) == 0)
    {
        vec3 dp1 = dFdx(vertexPV);
        vec3 dp2 = dFdy(vertexPV);
        vec2 duv1 = dFdx(vertexTexCoord);
        vec2 duv2 = dFdy(vertexTexCoord);
        float determinant = duv1.x * duv2.y - duv1.y * duv2.x;
        if (abs(determinant) > 1.0e-8)
        {
            vec3 tangent = (dp1 * duv2.y - dp2 * duv1.y) / determinant;
            vec3 bitangent = (-dp1 * duv2.x + dp2 * duv1.x) / determinant;
            tangent = normalize(tangent - N * dot(N, tangent));
            bitangent = normalize(bitangent - N * dot(N, bitangent) - tangent * dot(tangent, bitangent));
            if (dot(cross(tangent, bitangent), N) < 0.0) bitangent = -bitangent;
            vec3 mapped = texture(uNormalMap, vertexTexCoord).rgb * 2.0 - 1.0;
            mapped.xy *= clamp(uNormalMapStrength, 0.0, 1.0);
            N = normalize(mat3(tangent, bitangent, N) * normalize(mapped));
        }
    }
    vec3 V = normalize(-vertexPV);
  
// ---- L73- Multiples llums
    float diffuseLight = 0.0;			// C�lcul del factor de reflexi� difusa depenent angles N,L.
    vec3 Idiffuse = vec3 (0.0,0.0,0.0);	        // Intensitat difusa d�una font de llum.
    vec3 R = vec3 (0.0,0.0,0.0);		// Vector R per a calcular la reflexio especular.
    float specularLight = 0.0;			// C�lcul del factor de reflexi� especular depenent angles R,V.
    vec3 Ispecular = vec3 (0.0,0.0,0.0);	// Intensitat especular d�una font de llum.
    vec3 ILlums = vec3 (0.0,0.0,0.0);	        // Intensitat acumulada per a totes les fonts de llum (r,g,b).
    float indirectLampAvailability = 0.0;
    vec4 lightPosition = vec4(0.0,0.0,0.0,1.0);	// Posici� de la font de llum en coordenades Punt de Vista.
    vec3 L = vec3 (0.0,0.0,0.0); 	        // Vector L per a c�lcul intensitat difusa i especular.
    float fatt=1.0;				// Factor d'atenuaci� llum per dist�ncia (fatt).
						// fatt = 1/Light.attenuation.x*d2 + Light.attenuation.y * d + Light.attenuation.z
    vec3 spotDirectionPV = vec3 (0.0,0.0,0.0);	// Vector spotDirection en coordenades c�mera i normalitzat.
    float spotDot; 				// Angle d'obertura en radians entre el v�rtex i el vector de la font restringida (spotDirection).

// ---- L87- Compute emissive term
    vec3 Iemissive = vec3 (0.0,0.0,0.0);	// Intensitat emissiva del fragment (pixel).
    if (sw_intensity[0])  {  if (sw_material) { Iemissive = material.emission.rgb * (uMaterialEmission ? uLampEmissionScale : 1.0);
                                                // C�lcul component a de transpar�ncia per llum emissiva.
				                numMat = numMat + 1;
					        aValue = material.emission.a;
                                              }
				else Iemissive = vertexColor.rgb;
			    Iemissive = clamp(Iemissive, 0.0, 1.0);
		          }
    
// ---- L98- Compute ambient term
    vec3 Iambient = vec3 (0.0,0.0,0.0);		// Intensitat ambient reflexada del fragment (pixel).
    if (sw_intensity[1]) { if (sw_material) { Iambient = material.ambient.rgb * LightModelAmbient.rgb;
                                              // C�lcul component a de transpar�ncia per llum emissiva.
				              numMat = numMat + 1;
					      aValue = material.ambient.a;
                                            }
				   else Iambient = vertexColor.rgb * LightModelAmbient.rgb;
			    Iambient = clamp(Iambient, 0.0, 1.0);
		         }

// ---- Luz directa con oclusión de cajas OBB y muestras rectangulares.
    // La normal de entrada ya está en espacio de cámara. La orientación ambiental
    // siempre se evalúa en mundo, aunque las posiciones de las luces usen otro espacio.
    // Inverse of a rigid (optionally uniformly scaled) view matrix without a per-fragment mat4 inverse().
    mat3 view3 = mat3(viewMatrix);
    mat3 inverseView3 = transpose(view3) / dot(view3[0], view3[0]);
    vec3 inverseViewOrigin = -(inverseView3 * viewMatrix[3].xyz);
    vec3 normalWorld = normalize(inverseView3 * N);
    float hemisphereUp = clamp(normalWorld.z * 0.5 + 0.5, 0.0, 1.0);
    // Relleno indirecto por orientación: suelo 1.0, paredes 0.35, techo 0.10.
    // Las dos curvas smoothstep se encuentran con la misma pendiente en vertical,
    // evitando un corte visible en normales inclinadas. La luz directa queda intacta.
    float hemisphere = normalWorld.z >= 0.0
        ? mix(0.35, 1.0, smoothstep(0.0, 1.0, normalWorld.z))
        : mix(0.10, 0.35, smoothstep(-1.0, 0.0, normalWorld.z));
    vec3 baseDiffuse = sw_material ? material.diffuse.rgb : vertexColor.rgb;
    const vec2 areaPattern[4] = vec2[4](vec2(-0.5,-0.5), vec2(0.5,-0.5), vec2(-0.5,0.5), vec2(0.5,0.5));
    // Baked static visibility (desktop). Sampled one voxel off the surface along the geometric normal so that a
    // wall face reads the room it faces, not the voxels inside the wall.
    bool bakedActive = false;
    vec4 bakedVis[4] = vec4[4](vec4(0.0), vec4(0.0), vec4(0.0), vec4(0.0));
    vec4 bakedBounce[4] = vec4[4](vec4(0.0), vec4(0.0), vec4(0.0), vec4(0.0));
#ifdef ENTORN_BAKED_LIGHTING
    if (uBakedLighting && (uLightingFeatureMask & 256) == 0)
    {
        vec3 geometricNormalWorld = normalize(inverseView3 * normalize(vertexNormalPV));
        vec3 gridUvw = (vertexWorldPosition + geometricNormalWorld * uLightVisVoxel - uLightVisOrigin) * uLightVisInvSize;
        if (all(greaterThanEqual(gridUvw, vec3(0.0))) && all(lessThanEqual(gridUvw, vec3(1.0))))
        {
            bakedActive = true;
            bakedVis[0] = texture(uLightVis0, gridUvw);
            bakedVis[1] = texture(uLightVis1, gridUvw);
            bakedVis[2] = texture(uLightVis2, gridUvw);
            bakedVis[3] = texture(uLightVis3, gridUvw);
            // Second tap close to the surface; every visibility channel keeps the darker of both taps so a shadow
            // edge is never pushed outwards by the one-voxel offset.
            vec3 nearUvw = (vertexWorldPosition + geometricNormalWorld * (0.25 * uLightVisVoxel) - uLightVisOrigin) * uLightVisInvSize;
            nearUvw = clamp(nearUvw, vec3(0.0), vec3(1.0));
            bakedVis[0] = min(bakedVis[0], texture(uLightVis0, nearUvw));
            bakedVis[1] = min(bakedVis[1], texture(uLightVis1, nearUvw));
            bakedVis[2] = min(bakedVis[2], texture(uLightVis2, nearUvw));
            bakedVis[3] = min(bakedVis[3], texture(uLightVis3, nearUvw));
            bakedBounce[0] = texture(uLightBounce0, gridUvw);
            bakedBounce[1] = texture(uLightBounce1, gridUvw);
            bakedBounce[2] = texture(uLightBounce2, gridUvw);
            bakedBounce[3] = texture(uLightBounce3, gridUvw);
        }
    }
#endif
    for (int i = 0; i < MaxLights; ++i)
    {
        if (!LightSource[i].sw_light) continue;
        if (i >= 4 && (uLightingFeatureMask & 1) != 0) continue;
        // Baked lamps (scene lamps in slots 4..16): a lamp whose slot maps to a bake channel reads its visibility
        // and bounce from the grid; any other lamp (new, moved, edited) takes the exact per-fragment path.
        int sampleCount = LightSource[i].areaSource ? 4 : 1;
        float sampleWeight = 1.0 / float(sampleCount);
        float bakedLampVis = 1.0;
        float bakedDoorVis = -1.0;
        bool bakedLamp = false;
        int bakedChannel = -1;
#ifdef ENTORN_BAKED_LIGHTING
        if (bakedActive && i >= 4 && LightSource[i].position.w == 1.0) bakedChannel = uLightVisChannel[i];
#endif
        if (bakedChannel >= 0)
        {
            bakedLamp = true;
            if (indirectLampAvailability < 0.5 && uIndirectIntensity > 0.0 && (uLightingFeatureMask & 2) == 0)
            {
                float lamp_lum = dot(max(LightSource[i].diffuse.rgb, vec3(0.0)), vec3(0.2126, 0.7152, 0.0722));
                indirectLampAvailability += clamp(lamp_lum, 0.0, 1.0) * bakedBounce[bakedChannel >> 2][bakedChannel & 3];
            }
            bakedLampVis = bakedVis[bakedChannel >> 2][bakedChannel & 3];
            if (bakedLampVis <= 0.0)
            {
                // Fully occluded in the grid: no light, but the transparency average (aValue / numMat) must stay identical
                // to the exact path, which adds the material alpha once per sample and per enabled term even when the
                // shadow test zeroes the light. Skipping it would shift the alpha of translucent materials.
                if (sw_material)
                {
                    if (sw_intensity[2]) { numMat += sampleCount; aValue += float(sampleCount) * material.diffuse.a; }
                    if (sw_intensity[3] && (uLightingFeatureMask & 64) == 0) { numMat += sampleCount; aValue += float(sampleCount) * material.specular.a; }
                }
                continue;
            }
        }
        vec4 basePositionPV = fixedLight ? viewMatrix * LightSource[i].position : LightSource[i].position;
        vec3 basePositionWorld = fixedLight ? LightSource[i].position.xyz :
            inverseView3 * LightSource[i].position.xyz + inverseViewOrigin;
        vec3 axisUPV = LightSource[i].areaSource ? view3 * LightSource[i].areaAxisU : vec3(0.0);
        vec3 axisVPV = LightSource[i].areaSource ? view3 * LightSource[i].areaAxisV : vec3(0.0);
        spotDirectionPV = LightSource[i].restricted ? normalize(view3 * LightSource[i].spotDirection) : vec3(0.0);

        // Aproximacion de rebote por una sonda bajo cada luminaria. Su visibilidad
        // no depende del cono ni del rayo directo; la arquitectura y el radio limitan
        // la luz a la habitacion cercana.
        // Exact early-outs: the final term is clamp(availability * 2, 0, 1), so once availability reaches 0.5 further
        // probes cannot change it; a zero indirect intensity or a zero contribution makes the occlusion test moot.
        // With the baked grid the probe availability comes from the grid instead.
        if (i >= 4 && LightSource[i].position.w == 1.0 && !bakedLamp && indirectLampAvailability < 0.5 &&
            uIndirectIntensity > 0.0 && (uLightingFeatureMask & 2) == 0)
        {
            const float probeDrop = 0.75;
            const float probeRadius = 6.0;
            vec3 probePositionWorld = basePositionWorld - vec3(0.0, 0.0, probeDrop);
            vec3 probeToFragment = vertexWorldPosition - probePositionWorld;
            float probeDistance = length(probeToFragment);
            if (probeDistance < probeRadius)
            {
                float distanceSquared = probeDistance * probeDistance;
                float attenuation = 1.0 / (1.0 + LightSource[i].attenuation.y * probeDistance +
                    LightSource[i].attenuation.x * distanceSquared);
                float roomFade = 1.0 - smoothstep(probeRadius * 0.68, probeRadius, probeDistance);
                float lampLuminance = dot(max(LightSource[i].diffuse.rgb, vec3(0.0)), vec3(0.2126, 0.7152, 0.0722));
                float probeContribution = attenuation * roomFade * clamp(lampLuminance, 0.0, 1.0);
                if (probeContribution > 0.0 && !segmentoBloqueadoParaRebote(probePositionWorld, vertexWorldPosition))
                    indirectLampAvailability += probeContribution;
            }
        }

        for (int sampleIndex = 0; sampleIndex < 4; ++sampleIndex)
        {
            if (sampleIndex >= sampleCount) break;
            vec2 pattern = (LightSource[i].areaSource && (uLightingFeatureMask & 8) == 0) ? areaPattern[sampleIndex] : vec2(0.0);
            vec3 offsetWorld = LightSource[i].areaSource ?
                LightSource[i].areaAxisU * pattern.x * LightSource[i].areaHalfSize.x +
                LightSource[i].areaAxisV * pattern.y * LightSource[i].areaHalfSize.y : vec3(0.0);
            vec4 samplePositionPV = basePositionPV + vec4(
                axisUPV * pattern.x * LightSource[i].areaHalfSize.x +
                axisVPV * pattern.y * LightSource[i].areaHalfSize.y, 0.0);
            vec3 samplePositionWorld = basePositionWorld + offsetWorld;
            float sampleFatt = 1.0;
            if (LightSource[i].position.w == 1.0)
            {
                vec3 lightToFragment = vertexPV - samplePositionPV.xyz;
                // Un fragmento puede coincidir con el LED o quedar dentro del
                // modelo al tocar una superficie. Evitar normalize(0) mantiene
                // deterministas la dirección difusa y la atenuación.
                float distanceToLight = max(length(lightToFragment), 0.02);
                sampleFatt = 1.0 / (LightSource[i].attenuation.x * distanceToLight * distanceToLight +
                    LightSource[i].attenuation.y * distanceToLight + LightSource[i].attenuation.z);
                L = -lightToFragment / distanceToLight;
                // Do not burn a small disc when a surface almost touches the LED.
                if (i == 3)
                {
                    if (uFlashlightShadowEnabled)
                        sampleFatt *= smoothstep(0.08, 0.32, distanceToLight)
                            * (1.0 - smoothstep(10.0, 13.5, distanceToLight));
                    else sampleFatt *= smoothstep(0.06, 0.22, distanceToLight);
                }
            }
            else L = normalize(-samplePositionPV.xyz);

            if (LightSource[i].restricted)
            {
                spotDot = dot(-L, spotDirectionPV);
                if (spotDot > LightSource[i].spotCosCutoff)
                {
                    // For a handheld beam the inner cosine is 1.0, so the same
                    // smooth profile falls continuously from the axis to the outer edge
                    // instead of leaving a uniform bright core.
                    float spotProfile = smoothstep(LightSource[i].spotCosCutoff,
                        LightSource[i].spotInnerCosCutoff, spotDot);
                    sampleFatt *= pow(max(spotProfile, 0.0), max(LightSource[i].spotExponent, 0.001));
                }
                else sampleFatt = 0.0;
            }
            // Exact early-out: when neither the diffuse nor the specular term can be non-zero, the shadow test only
            // multiplies a zero. Back-facing fragments (about half of those inside a room) skip it entirely.
            bool sampleCanContribute = true;
            if (sampleFatt > 0.0 && LightSource[i].position.w == 1.0 && i != 3)
            {
                sampleCanContribute = (sw_intensity[2] && dot(L, N) > 0.0) ||
                    (sw_intensity[3] && (uLightingFeatureMask & 64) == 0 &&
                     (material.shininess <= 0.0 || dot(normalize(-reflect(L, N)), V) > 0.0));
            }
            if (sampleFatt > 0.0 && LightSource[i].position.w == 1.0 && !(i == 3 && (uLightingFeatureMask & 16) != 0))
            {
                if (i == 3)
                {
                    if (portalBlocks(samplePositionWorld, vertexWorldPosition))
                        sampleFatt = 0.0;
                    else if (uFlashlightShadowEnabled)
                        sampleFatt *= flashlightDepthVisibility(vertexWorldPosition, dot(N,L));
                    else sampleFatt *= flashlightVisibility(samplePositionWorld, vertexWorldPosition);
                }
                else if (sampleCanContribute)
                {
#ifdef ENTORN_BAKED_LIGHTING
                    // Fully visible in the grid: trust it. A fractional value means the voxel footprint straddles a
                    // shadow edge, where trilinear blending would blur or shift the shadow: use the exact ray cast.
                    if (bakedLamp && bakedLampVis >= 0.999)
                    {
                        // Doors move: one runtime test per lamp (from the lamp centre), only when it still lights this voxel.
                        if (bakedDoorVis < 0.0) bakedDoorVis = animatedBlocks(basePositionWorld, vertexWorldPosition) ? 0.0 : 1.0;
                        sampleFatt *= bakedDoorVis;
                    }
                    else
#endif
                    if (segmentoBloqueadoPorArquitectura(samplePositionWorld, vertexWorldPosition)) sampleFatt = 0.0;
                }
            }

            Idiffuse = vec3(0.0);
            if (sw_intensity[2])
            {
                diffuseLight = max(dot(L, N), 0.0);
                if (sw_material)
                {
                    Idiffuse = material.diffuse.rgb * LightSource[i].diffuse.rgb * diffuseLight * sampleFatt;
                    numMat += 1;
                    aValue += material.diffuse.a;
                }
                else Idiffuse = vertexColor.rgb * LightSource[i].diffuse.rgb * diffuseLight * sampleFatt;
                Idiffuse = clamp(Idiffuse, 0.0, 1.0);
            }

            Ispecular = vec3(0.0);
            if (sw_intensity[3] && (uLightingFeatureMask & 64) == 0)
            {
                R = normalize(-reflect(L, N));
                specularLight = pow(max(dot(R, V), 0.0), material.shininess);
                if (sw_material)
                {
                    Ispecular = material.specular.rgb * LightSource[i].specular.rgb * specularLight * sampleFatt;
                    numMat += 1;
                    aValue += material.specular.a;
                }
                else Ispecular = vertexColor.rgb * LightSource[i].specular.rgb * specularLight * sampleFatt;
                Ispecular = clamp(Ispecular, 0.0, 1.0);
            }
            ILlums += (Idiffuse + Ispecular) * sampleWeight * (i >= 4 ? clamp(uSceneDirectScale, 0.0, 1.5) : 1.0);
        }
    }
    vec3 emisionMTL = (uMaterialEmission && !(sw_material && sw_intensity[0]))
        ? material.emission.rgb * uLampEmissionScale : vec3(0.0);
    vec3 ambientHemisphereColor = mix(uIndirectFloorColor, uIndirectSkyColor, hemisphereUp);
    vec3 ambientBase = baseDiffuse * ambientHemisphereColor * clamp(uIndirectAmbientBase, 0.0, 0.15);
#ifdef ENTORN_BAKED_LIGHTING
    // Baked bounce: the grid stores clamp(2*sum, 0, 1); the formula below multiplies by 2 and clamps again.
#endif
    vec3 indirect = baseDiffuse * uIndirectFloorColor * clamp(uIndirectIntensity, 0.0, 0.5) *
        clamp(indirectLampAvailability * 2.0, 0.0, 1.0) * hemisphere;
    if (uLightingDebugMode == 1) return Iambient * hemisphere + ambientBase * hemisphere;
    if (uLightingDebugMode == 2) return ILlums;
    if (uLightingDebugMode == 3) return indirect;
    if (uLightingDebugMode == 4) return normalWorld * 0.5 + 0.5;
   return Iemissive + emisionMTL + Iambient * hemisphere + ILlums + indirect + ambientBase * hemisphere;
}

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

// Cordura baja: pixelacion en bloques de la textura y corrupcion de color por bloques. 0 = sin efecto.
uniform float uInsanity;
uniform float uInsanityTime;

float insHash2(vec2 p) { return fract(sin(dot(p, vec2(127.1, 311.7))) * 43758.5453); }

vec2 insanityUv()
{
    float s = smoothstep(0.15, 1.0, uInsanity);
    if (s <= 0.0) return vertexTexCoord;
    float B = mix(1.0, 10.0, s * s);
    if (B < 1.5) return vertexTexCoord;
    vec2 centro = (floor(gl_FragCoord.xy / B) + 0.5) * B;
    vec2 d = centro - gl_FragCoord.xy;
    return vertexTexCoord + dFdx(vertexTexCoord) * d.x + dFdy(vertexTexCoord) * d.y;
}

void insanityColor(inout vec3 c)
{
    float s = smoothstep(0.15, 1.0, uInsanity);
    if (s <= 0.0) return;
    float niveles = mix(32.0, 5.0, s * s);
    c = floor(c * niveles + 0.5) / niveles;
    float B = mix(24.0, 8.0, s);
    vec2 celda = floor(gl_FragCoord.xy / B);
    float tk = floor(uInsanityTime * 9.0);
    float h = insHash2(celda + tk * vec2(17.0, 31.0));
    if (h > 1.0 - 0.10 * s * s)
        c = mix(c, c.gbr * vec3(1.3, 0.5, 0.9) + vec3(0.12, 0.0, 0.0), 0.85);
}

// HIRITY_CORRUPTION_V8: world-space floor-only veins. No lights or new textures.
uniform float uServerCorruptionTime;
void serverVein(inout vec2 mask, vec2 p, vec2 a, vec2 b,
                float beginAt, float endAt, float width, float t)
{
    if (t <= beginAt) return;
    vec2 margin = vec2(width*3.1);
    if (any(lessThan(p,min(a,b)-margin)) || any(greaterThan(p,max(a,b)+margin))) return;
    vec2 ab = b - a;
    // Trim the segment along its route; it cannot appear beyond the growth front.
    float grown = clamp((t-beginAt)/(endAt-beginAt), 0.0, 1.0);
    float along = clamp(dot(p-a, ab)/max(dot(ab,ab),0.0001),0.0,grown);
    float d = length(p - (a + along*ab));
    float fade = smoothstep(0.0, 8.0, t-beginAt);
    float halo = (1.0-smoothstep(width*0.8,width*3.1,d))*fade;
    float core = (1.0-smoothstep(width*0.22,width*0.72,d))*fade;
    mask = max(mask,vec2(halo,core));
}
vec2 serverCorruptionMask(vec3 position)
{
    float t = clamp(uServerCorruptionTime,0.0,600.0);
    // Skip the rest of the huge shared floor, including rooms behind walls.
    if (t <= 0.0 || abs(position.z+3.05)>0.08 ||
        position.x<1.6 || position.x>6.65 || position.y<-6.22 || position.y>0.6)
        return vec2(0.0);
    vec2 p = position.xy;
    // Small world-space roughness; the lines stay attached to the floor in VR.
    p += 0.021*vec2(sin(p.y*29.0+p.x*11.0),sin(p.x*24.0-p.y*13.0));
    // At the front wall, only its real doorway is a legal crossing.
    if (position.y >= -3.85 && position.y <= -3.65 && abs(position.x-5.20)>0.40)
        return vec2(0.0);
    vec2 mask = vec2(0.0);
    serverVein(mask,p,vec2(1.95, -5.95),vec2(2.12, -5.35),2.0,42.0,0.038,t);
    serverVein(mask,p,vec2(2.12, -5.35),vec2(2.78, -5.05),42.0,85.0,0.045,t);
    serverVein(mask,p,vec2(2.78, -5.05),vec2(3.65, -4.83),85.0,125.0,0.048,t);
    serverVein(mask,p,vec2(2.8, -5.95),vec2(2.78, -5.05),12.0,85.0,0.033,t);
    serverVein(mask,p,vec2(3.65, -5.95),vec2(3.5, -5.32),4.0,56.0,0.042,t);
    serverVein(mask,p,vec2(3.5, -5.32),vec2(3.65, -4.83),56.0,125.0,0.045,t);
    serverVein(mask,p,vec2(3.65, -4.83),vec2(4.33, -4.47),125.0,166.0,0.052,t);
    serverVein(mask,p,vec2(4.5, -5.95),vec2(4.15, -5.26),15.0,74.0,0.033,t);
    serverVein(mask,p,vec2(4.15, -5.26),vec2(4.33, -4.47),74.0,166.0,0.04,t);
    serverVein(mask,p,vec2(5.35, -5.95),vec2(5.15, -5.3),5.0,65.0,0.038,t);
    serverVein(mask,p,vec2(5.15, -5.3),vec2(4.86, -4.22),65.0,193.0,0.045,t);
    serverVein(mask,p,vec2(6.2, -5.95),vec2(5.84, -5.16),25.0,95.0,0.04,t);
    serverVein(mask,p,vec2(5.84, -5.16),vec2(5.15, -5.3),95.0,130.0,0.036,t);
    serverVein(mask,p,vec2(4.33, -4.47),vec2(4.86, -4.22),166.0,193.0,0.056,t);
    serverVein(mask,p,vec2(4.86, -4.22),vec2(5.2, -3.98),193.0,218.0,0.055,t);
    serverVein(mask,p,vec2(5.2, -3.98),vec2(5.2, -3.51),218.0,255.0,0.056,t);
    serverVein(mask,p,vec2(5.2, -3.51),vec2(5.4, -2.87),255.0,300.0,0.055,t);
    serverVein(mask,p,vec2(5.4, -2.87),vec2(4.91, -2.25),300.0,350.0,0.057,t);
    serverVein(mask,p,vec2(4.91, -2.25),vec2(5.33, -1.62),350.0,395.0,0.052,t);
    serverVein(mask,p,vec2(5.33, -1.62),vec2(4.75, -0.85),395.0,445.0,0.046,t);
    serverVein(mask,p,vec2(4.75, -0.85),vec2(4.98, 0.4),445.0,530.0,0.037,t);
    serverVein(mask,p,vec2(4.91, -2.25),vec2(3.91, -1.94),350.0,420.0,0.042,t);
    serverVein(mask,p,vec2(3.91, -1.94),vec2(3.37, -1.18),420.0,490.0,0.036,t);
    serverVein(mask,p,vec2(5.4, -2.87),vec2(6.12, -2.42),300.0,380.0,0.041,t);
    serverVein(mask,p,vec2(6.12, -2.42),vec2(6.43, -1.29),380.0,480.0,0.035,t);
    return mask;
}
vec3 serverCorruptionColor(vec3 color, vec2 mask, vec3 position)
{
    // Retain original floor tile detail; charcoal edges and restrained violet cores.
    float pulse = 0.78+0.22*sin(uServerCorruptionTime*1.35-position.y*2.7-position.x*1.1);
    return color*(1.0-0.77*mask.x) + vec3(0.21,0.035,0.35)*(mask.y*pulse);
}

void main ()
{

// --- L173- Transpar�ncia
    // Camera-space lighting reserved for the isolated Hirity defeat shot.
    if (uLightingDebugMode == 6) {
        vec3 base = sw_material ? material.diffuse.rgb : vertexColor.rgb;
        if (textur) base *= texture(texture0, vertexTexCoord).rgb;
        vec3 normalView = normalize(vertexNormalPV);
        float key = max(0.0, dot(normalView, normalize(vec3(-0.45, -0.5, 0.8))));
        float rim = pow(1.0 - clamp(abs(normalView.z), 0.0, 1.0), 2.0);
        FragColor = vec4(base * (0.32 + 0.65 * key) + vec3(0.025,0.07,0.06)*rim, 1.0);
        return;
    }
    vec2 uvG = insanityUv();
    int numMaterials = 0;		// Numero de materials actius a sw_material[].
    float aValor = 0.0;			// Valor de coordenada a de transpar�ncia acumulat dels materials. 
    vec4 fragmentColor = vec4(0.0,0.0,0.0,1.0);	// Intensitat final del fragment (pixel) segons equaci� il.luminaci�.

// ---- L178- Calcul intensitat final del pixel
   fragmentColor.rgb = phongModel(numMaterials, aValor);

// ---- L181- C�lcul component a de transpar�ncia.
   if (sw_material) { if (numMaterials != 0) fragmentColor.a = aValor / float(numMaterials); else fragmentColor.a = 1.0; // fragmentColor.a = material.diffuse.a;
                    }
	else fragmentColor.a = vertexColor.a;

   if (textur) { // Intensitat amb textura
		 vec4 colorT = texture(texture0, uvG);
			 if (uMobileSurface) {
			     float detail = pow(clamp(max(max(colorT.r, colorT.g), colorT.b), 0.0, 1.0), 0.68);
			     float panel = smoothstep(0.025, 0.46, detail);
			     colorT.rgb = mix(vec3(0.065, 0.080, 0.090), vec3(0.25, 0.285, 0.30), panel);
			 }
			 if (uDirtStrength > 0.0) {
			     vec2 p = vertexWorldPosition.xy * max(uDirtScale, 0.05) + vec2(uDirtSeed, uDirtSeed * 0.618);
			     float broad = valueNoise(p * 0.72);
			     float fine = valueNoise(p * 2.1 + 19.7);
			     float stain = smoothstep(0.49, 0.79, broad * 0.78 + fine * 0.22);
			     float dust = smoothstep(0.60, 0.90, fine);
			     float dirt = clamp(stain * 0.78 + dust * 0.22, 0.0, 1.0);
			     colorT.rgb *= 1.0 - dirt * clamp(uDirtStrength, 0.0, 0.5);
			 }
		// Textura modulada amb intensitat llum
	    	if (modulate) FragColor = colorT * fragmentColor;
       			else FragColor = colorT; // textura sense modular intensitat llum
			 FragColor.rgb += vec3(clamp(uTextureEmission, 0.0, 0.35));
    	        }
    else { // Intensitat sense textura
           FragColor = fragmentColor;   
         }
    if (uLightingDebugMode == 5)
    {
        vec3 albedo = sw_material ? material.diffuse.rgb : vertexColor.rgb;
        if (textur) albedo *= texture(texture0, uvG).rgb;
        FragColor = vec4(clamp(albedo, 0.0, 1.0), 1.0);
        return;
    }
    if (uLightingDebugMode > 0)
        FragColor = vec4(clamp(fragmentColor.rgb, 0.0, 1.0), fragmentColor.a);
    else
    {
        vec2 serverMask = serverCorruptionMask(vertexWorldPosition);
        if (serverMask.x > 0.0) FragColor.rgb = serverCorruptionColor(FragColor.rgb, serverMask, vertexWorldPosition);
    }
    if (uLightingDebugMode == 0 && uFogDensity > 0.0)
    {
        // Los 3 primeros metros quedan limpios para no tapar pistas ni objetos interactivos.
        float clear = exp(-uFogDensity * max(length(vertexPV) - 3.0, 0.0));
        FragColor.rgb = mix(vec3(0.045, 0.055, 0.080), FragColor.rgb, clear);
    }
    insanityColor(FragColor.rgb);
}
