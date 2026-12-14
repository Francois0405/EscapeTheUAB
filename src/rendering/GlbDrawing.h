// DibujoGLB.h
// -----------------------------------------------------------------------------
// Dibujo con OpenGL de un ModeloGLB (ver ModeloGLB.h para los datos).
//
// Se usa el MISMO shader que el resto de la escena (gouraud_shdrML), que espera:
//   atributo 0 = posición, atributo 2 = normal, uniform modelMatrix y material.*
// -----------------------------------------------------------------------------
#ifndef DIBUJO_GLB_H
#define DIBUJO_GLB_H

#include <glm/glm.hpp>
#include <functional>
#include "src/rendering/GlbModel.h"
#include "src/animation/GlbAnimatedObjects.h"

namespace glb
{
	// Copia las mallas a la tarjeta gráfica. Necesita un contexto OpenGL activo.
	void UploadModelToGpu(GlbModel& modelo);

	// Libera lo que reservó SubirModeloAGPU. Llamar antes de cerrar la ventana.
	void ReleaseModelFromGpu(GlbModel& modelo);

	// Dibuja el modelo con una pose dada.
	//   programa    : shader ya activo (glUseProgram) con la cámara ya enviada.
	//   matrizBase  : dónde se coloca el modelo en el mundo del juego (ya en Z arriba).
	void DrawGlbModel(const GlbModel& modelo, const GlbPose& pose, unsigned int programa, const glm::mat4& matrizBase,
		const glm::mat4& viewProjection, bool aplicarCulling = true, bool depthOnly = false);

	// Lo mismo para toda la lista de objetos animados: sube cada modelo una sola vez,
	// y dibuja cada instancia con su propia pose y su propia colocación.
	void UploadAnimatedSceneToGpu(AnimatedScene& escena);
	void ReleaseAnimatedSceneFromGpu(AnimatedScene& escena);
	void DrawAnimatedObjects(const AnimatedScene& escena, unsigned int programa,
		const glm::mat4& viewProjection, bool aplicarCulling = true, bool depthOnly = false,
		const std::function<void(const AnimatedObject&)>& antes = {});
}

#endif
