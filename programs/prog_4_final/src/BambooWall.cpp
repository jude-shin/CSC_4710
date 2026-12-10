#include "BambooWall.h"
#include "GLSL.h"
#include <GLFW/glfw3.h>
#include <assert.h>
#include <algorithm>
#include <string>
#include <glm/fwd.hpp>
#include "Program.h"

// One bamboo cluster spans roughly 2 maze units.
#define WALL_SPAN 2.0f
#define CLUSTER_ANGLE 20.0f

#define WIND_MAX_ANGLE 6.0f
#define WIND_SPEED 1.25f

#define RESOURCE_SUB_DIR "/bamboo"
#define BAMBOO_OBJ "/bamboo.obj"

using namespace std;
using namespace glm;

BambooWall::BambooWall() {}

BambooWall::BambooWall(const std::string & resourcesDir, int density) {

	// Init the single bamboo object
	bambooObject = MyObject(BAMBOO_OBJ, resourcesDir+RESOURCE_SUB_DIR);
	this->density = density;
}

void BambooWall::render(
		shared_ptr<Program> shader,
		shared_ptr<MatrixStack> model,
		vec3 trans,
		float scale,
		bool flip) {

	int clusterSize = std::max(1, density);
	float spacing = WALL_SPAN / static_cast<float>(clusterSize);
	float time = static_cast<float>(glfwGetTime());

	// General wind shared by every cluster in the scene. The base oscillation
	// carries no per-cluster phase, so at any instant all trees lean the same
	// way. A slow gust envelope makes the whole field swell and ease off
	// together, the way a real breeze picks up and dies down.
	float globalSway = sin(time * WIND_SPEED);
	float gust = 0.80f + 0.20f * sin(time * WIND_SPEED * 0.33f);

	for (int i = 0; i < clusterSize; i++) {
		float offset = -WALL_SPAN / 2.0f
			+ spacing / 2.0f
			+ i * spacing;

		// Deterministic per-cluster seed in [0, 1)
		float randVal = clusterRandom(trans, i);

		// Per-cluster randomness layered on top of the shared wind. It is kept
		// small on purpose: the collective lean stays coherent while no two
		// stalks move exactly alike.

		// Slight timing offset. This is a nudged copy of the global wave that is
		// only partially blended in, so globalSway still sets the direction.
		float phaseJitter = (randVal - 0.5f) * 0.7f;
		float individualSway = sin(time * WIND_SPEED + phaseJitter);
		float sway = mix(globalSway, individualSway, 0.30f);

		// Faster, low-amplitude flutter unique to each stalk.
		float flutterFreq = WIND_SPEED * (1.8f + randVal * 1.1f);
		float flutter = 0.18f * sin(time * flutterFreq + randVal * 6.2831f);

		// Each stalk is a little stiffer or looser than its neighbors.
		float amplitudeScale = 0.80f + randVal * 0.35f;

		// Shared gust and global sway dominate; jitter and flutter only vary it.
		float windAngle = WIND_MAX_ANGLE * gust * amplitudeScale * (sway + flutter);

		model->pushMatrix();

		model->translate(trans);

		if (flip) {
			model->rotate(radians(90.0f), vec3(0.0f, 1.0f, 0.0f));
		}

		model->translate(vec3(offset, 0.0f, 0.0f));

		vec3 windAxis = flip ? vec3(-1.0f, 0.0f, 0.0f) : vec3(0.0f, 0.0f, 1.0f);
		model->rotate(radians(windAngle), windAxis);

		// Each cluster retains its unique fixed orientation.
		float randomAngle = -CLUSTER_ANGLE + randVal * (CLUSTER_ANGLE * 2.0f);
		model->rotate(radians(randomAngle), vec3(0.0f, 1.0f, 0.0f));

		model->scale(vec3(scale));

		bambooObject.render(shader, model);

		model->popMatrix();
	}
}

// Returns the same pseudo-random value in [0, 1) for the same wall/cluster.
float BambooWall::clusterRandom(vec3 wallPosition, int clusterIndex) {
	float value = sin(
		wallPosition.x * 12.9898f +
		wallPosition.z * 78.233f +
		static_cast<float>(clusterIndex) * 37.719f
	) * 43758.5453f;

	return value - floor(value);
}
