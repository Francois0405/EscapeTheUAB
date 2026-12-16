#version 330 core
// Posprocesado retro. Trabaja sobre los valores ya codificados para pantalla (el juego no usa
// GL_FRAMEBUFFER_SRGB), asi que no se aplica ninguna correccion gamma adicional.
// Todo el ruido depende del pixel INTERNO y del canal, nunca del tiempo: no parpadea.
// La formula de cuantizacion, las matrices Bayer y el desfase por canal coinciden con
// src/rendering/RetroSettings.h (ChannelShift, DitherOffset, Quantize).
in vec2 vUv;
out vec4 fragColor;

uniform sampler2D uScene;
uniform ivec2 uInternalSize;
uniform int uLevels;
uniform int uDitherMode;   // 0 ninguno, 1 monocromatico, 2 cromatico
uniform int uPattern;      // 0 Bayer 4x4, 1 Bayer 8x8, 2 hash espacial
uniform float uDitherStrength;
uniform float uSaturation;
uniform float uContrast;
uniform float uExposureEV;
uniform float uGrain;
uniform float uVignette;
uniform float uGrading;
uniform bool uLampBloom;
uniform float uSanityLevel;     // intensidad acumulada: agrupa como maximo dos texeles internos
uniform float uSanityExposure;  // 0..1, envolvente temporal local al núcleo
uniform float uSanityEvent;     // pulso breve por acontecimiento de puzle

const int bayer4[16] = int[16](0, 8, 2, 10, 12, 4, 14, 6, 3, 11, 1, 9, 15, 7, 13, 5);
const int bayer2[4] = int[4](0, 2, 3, 1);

int bayer4Value(ivec2 p) { return bayer4[(p.y & 3) * 4 + (p.x & 3)]; }

float hash(ivec2 p, int channel)
{
	uint h = uint(p.x) * 374761393u + uint(p.y) * 668265263u + uint(channel) * 2246822519u;
	h = (h ^ (h >> 13)) * 1274126177u;
	h ^= h >> 16;
	return float(h & 65535u) / 65536.0;
}

// En modo cromatico cada canal usa un desfase distinto del patron: de ahi el punteado de color.
float ditherOffset(ivec2 p, int channel)
{
	const ivec2 shift[3] = ivec2[3](ivec2(0, 0), ivec2(1, 2), ivec2(2, 1));
	if (uDitherMode == 0) return 0.0;
	int c = uDitherMode == 2 ? channel : 0;
	if (uPattern == 2) return hash(p, c) - 0.5;
	ivec2 q = p + shift[c];
	if (uPattern == 0) return (float(bayer4Value(q)) + 0.5) / 16.0 - 0.5;
	int v = 4 * bayer4Value(q) + bayer2[((q.y >> 2) & 1) * 2 + ((q.x >> 2) & 1)];
	return (float(v) + 0.5) / 64.0 - 0.5;
}

void main()
{
	ivec2 p = clamp(ivec2(floor(vUv * vec2(uInternalSize))), ivec2(0), uInternalSize - 1);
	float sanityPixelSize = 1.0 + 0.9 * clamp(uSanityLevel, 0.0, 1.0);
	ivec2 sanityPixel = ivec2(floor(floor((vec2(p) + 0.5) / sanityPixelSize) * sanityPixelSize));
	sanityPixel = clamp(sanityPixel, ivec2(0), uInternalSize - 1);
	vec3 c = texelFetch(uScene, sanityPixel, 0).rgb;
	if (uLampBloom)
	{
		// Halo de umbral alto con ocho lecturas sobre la imagen interna. No lava medios tonos.
		const ivec2 taps[8] = ivec2[8](ivec2(-2,0), ivec2(2,0), ivec2(0,-2), ivec2(0,2),
			ivec2(-1,-1), ivec2(1,-1), ivec2(-1,1), ivec2(1,1));
		vec3 halo = vec3(0.0);
		for (int i = 0; i < 8; ++i)
		{
			ivec2 q = clamp(sanityPixel + taps[i], ivec2(0), uInternalSize - 1);
			vec3 sampleColor = texelFetch(uScene, q, 0).rgb;
			float brightness = dot(sampleColor, vec3(0.2126, 0.7152, 0.0722));
			halo += max(sampleColor - vec3(0.72), vec3(0.0)) * smoothstep(0.72, 0.96, brightness);
		}
		c += halo * 0.11;
	}
	c = mix(vec3(dot(c, vec3(0.2126, 0.7152, 0.0722))), c, uSaturation);
	c = (c - 0.5) * uContrast + 0.5;
	c *= exp2(uExposureEV);
	float luma = dot(c, vec3(0.2126, 0.7152, 0.0722));

	// Sombras ligeramente frias y luces calidas; el negro puro no se levanta.
	float warm = smoothstep(0.15, 0.85, luma);
	c *= mix(vec3(1.0 - uGrading, 1.0, 1.0 + uGrading), vec3(1.0 + uGrading, 1.0, 1.0 - uGrading), warm);

	float edge = smoothstep(0.35, 0.75, distance(vUv, vec2(0.5)));
	c *= 1.0 - uVignette * edge;
	// Bounded peripheral loss and desaturation affect the scene texture only; ImGui
	// menus, subtitles and objective text are composited afterward.
	float exposure = clamp(uSanityExposure, 0.0, 1.0);
	float eventPulse = clamp(uSanityEvent, 0.0, 0.65);
	float mental = max(0.035 * exposure, 0.45 * eventPulse);
	float severity = smoothstep(0.08, 0.38, mental);
	float mentalEdge = smoothstep(0.18, 0.64, distance(vUv, vec2(0.5)));
	float mentalShade = min(0.025, 0.018 * severity + 0.007 * exposure);
	c *= 1.0 - mentalShade * mentalEdge;
	float mentalDesaturation = min(0.025, 0.018 * severity + 0.007 * exposure);
	c = mix(c, vec3(dot(c, vec3(0.2126, 0.7152, 0.0722))), mentalDesaturation);

	// Granulado estatico, concentrado en sombras y medios y sin aclarar los negros.
	float shadow = (1.0 - clamp(luma, 0.0, 1.0)) * smoothstep(0.0, 0.08, luma);
	vec3 noise = vec3(hash(p, 3), hash(p, 4), hash(p, 5)) - 0.5;
	c += noise * (2.0 * uGrain * shadow);

	c = clamp(c, 0.0, 1.0);
	vec3 offset = vec3(ditherOffset(p, 0), ditherOffset(p, 1), ditherOffset(p, 2)) * uDitherStrength;
	float levels = float(uLevels);
	c = clamp(floor(c * levels + 0.5 + offset), 0.0, levels) / levels;
	fragColor = vec4(c, 1.0);
}
