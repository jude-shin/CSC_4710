#include <iostream>
#include <glad/glad.h>
#include <chrono>
#include <memory>
#include <map>
#include <string>
#include <cmath>
#include <algorithm>

#include "GLSL.h"
#include "Program.h"
#include "Shape.h"
#include "MatrixStack.h"
#include "WindowManager.h"
#include "Maze.h"
#include "Ground.h"
#include "BambooWall.h"
#include "Skybox.h"
#include "Spline.h"
#include "particleSys.h"

// Add variation to the trees

// Add particles to the chest object
// animate the success of colliding with the chest
// Add the bezier curve as a celebration

// TODO: remove this macro?
#define TINYOBJLOADER_IMPLEMENTATION
#include <tiny_obj_loader/tiny_obj_loader.h>

// value_ptr for glm
#include <glm/gtc/type_ptr.hpp>
#include <glm/gtc/matrix_transform.hpp>

using namespace std;
using namespace glm;

// === MAGIC FILES =============================================================
// .jpg texture files
#define GROUND_TEX "/dirt.jpg"
#define SKYBOX_TEX "/skybox/skybox.jpg"

#define CHEST_OBJ "/chest/Box.obj"
#define DUMMY_OBJ "/dummy.obj"

#define CHEST_TEX_1 "/chest/Box_low_Box2_Diffuse.png"
#define CHEST_TEX_2 "/chest/Box_low_Metal1_Diffuse.png"
#define CHEST_TEX_3 "/chest/Box_low_Box1_Diffuse.png"
#define CHEST_TEX_4 "/chest/Box_low_Box_Diffuse.png"
#define CHEST_TEX_5 "/chest/Box_low_Metal2_Diffuse.png"

// === MAGIC CONTROLS ==========================================================

// FPS sensitivity for wasd controls and mouse (for moving the camera)
#define WASD_FPS_SENSE 0.05f
#define FPS_COLLISION_RADIUS 0.03f
#define MOUSE_FPS_SENSE_PITCH 0.0032f	// vertical
#define MOUSE_FPS_SENSE_YAW 0.0016f		// horizontal
#define INVERTED_MOUSE_CONTROLS false 
// Asymmetric pitch limits (raw mouse units). Looking up is restricted so the
// view shows little sky; looking down is allowed further to show more ground.
#define PITCH_CLAMP_UP_DEG 25.0f
#define PITCH_CLAMP_DOWN_DEG 110.0f

// BIRD sensitivity for wasd controls (for moving the dummy)
// #define WASD_BIRD_SENSE 1.0 // TODO
#define BIRD_HEIGHT 28.0f

// How close (in XZ maze units) the player must get to the chest to trigger
// the celebration fly-around.
#define CHEST_REACH_RADIUS 1.0f

// Celebration choreography, in order:
//   1. The chest floats up by CHEST_RISE_HEIGHT over CHEST_RISE_DURATION secs.
//   2. Once it reaches the top, particles erupt from the chest's center.
//   3. The camera traces a figure-8 in front of the chest, looking back at it.
#define CHEST_RISE_HEIGHT 2.5f      // world units the chest floats upward
#define CHEST_RISE_DURATION 2.5f    // seconds to reach that height

// Figure-8 (Gerono lemniscate) camera flight.
#define FIG8_FRONT_DISTANCE 5.0f    // how far in front of the chest it is centered
#define FIG8_WIDTH 5.0f             // half-length of the long (side-to-side) axis
#define FIG8_DEPTH 2.5f             // half-depth of the crossing (toward/away)
#define FIG8_HEIGHT 2.5f            // camera height while tracing the 8
#define FIG8_SEG_DURATION 3.0f      // seconds per quarter of the 8

// Particles spawn this much above the chest's center.
#define PARTICLE_SPAWN_RAISE 1.0f

// Third-person player model (dummy.obj). It is modeled Z-up at ~177 units
// tall, so it needs an axis fix and a big scale-down. Feet rest on the ground
// plane (y = -1.25). DUMMY_YAW_OFFSET aligns the model's facing with the
// camera's look direction; flip its sign if the dummy faces backward.
#define DUMMY_SCALE 0.005f
#define DUMMY_FEET_Y -1.25f
#define DUMMY_YAW_OFFSET 1.5708f /* radians(90) */
// Third-person orbit camera ("boom"). The character lives at camFpsPos and the
// camera sits TP_BOOM_DIST behind it, aimed at TP_ANCHOR_Y above its feet.
// Pitch orbits the camera around the character so it stays framed; the boom
// retracts (down to TP_MIN_BOOM) when a wall is behind. Smaller TP_BOOM_DIST
// gives a closer, more over-the-shoulder view.
#define TP_BOOM_DIST 1.3f  // short boom: fits the tight maze, barely retracts
#define TP_ANCHOR_Y -0.3f
#define TP_MIN_BOOM 0.7f   // never zoom closer than this, even against a wall
#define BOOM_EASE 6.0f     // how fast the boom eases back out after retracting

// Static top-down (map) view height. Scales with the maze so the whole map
// fits; stays within the 100-unit far plane for the default 20x20 maze.
#define TOPDOWN_HEIGHT (MAZE_W * 3.0f)

// Minimum per-frame change in raw mouse yaw that counts as "turning", so the
// walk cycle also plays while the player turns in place with the mouse.
#define TURN_THRESHOLD 0.3f

// Walk cycle. Swings are in radians; flip a sign if a joint bends the wrong
// way. ARM_DROOP lowers the T-pose arms to the sides before they swing.
#define WALK_SPEED 7.0f        // how fast the walk cycle advances
#define WALK_BLEND_RATE 5.0f   // how quickly the animation eases in/out
#define LEG_SWING 0.6f         // hip forward/back swing amplitude
#define KNEE_BEND 0.7f         // knee bend amplitude
#define ARM_SWING 0.45f        // shoulder forward/back swing amplitude
#define ELBOW_BEND 0.7f        // elbow bend amplitude
#define ARM_DROOP 1.5708f      // radians(90): lower the arms from the T-pose

// Strafe (A/D): a realistic side shuffle. Each leg alternately steps out to
// its side with a knee lift and ankle flex; arms stay mostly down and balance.
#define STRAFE_SPEED 9.0f         // side-step cadence
#define STRAFE_BLEND_RATE 6.0f    // ease in/out rate
#define STRAFE_ARM_DROOP 1.15f    // upper arms mostly down while strafing
#define STRAFE_STEP_SPREAD 0.45f  // how far a leg steps out to the side (hip X)
#define STRAFE_KNEE 0.5f          // knee lift as a leg side-steps
#define STRAFE_ARM_SWING 0.0f     // no shoulder sway; the arms are held at chest
#define STRAFE_ELBOW 1.5f         // elbows curled up so hands sit by the chest
#define STRAFE_FLAP 0.4f          // elbows "flap" up/down (shoulder abduction)

// Extra walk joints, for a deeper hierarchy: ankle/foot and wrist.
#define FOOT_FLEX 0.35f           // ankle flex through the stride
#define WRIST_FLEX 0.25f          // wrist flex trailing the forearm

// Up/down bob while moving (two bobs per stride).
#define CAM_BOB_AMP 0.05f         // camera head-bob height
#define BODY_BOB_AMP 0.06f        // how much the character itself bobs

// Body turn lag: the model rotates into a mouse turn, then eases back to
// facing forward once the mouse stops. Flip BODY_TURN_FOLLOW's sign if it
// leans the wrong way.
#define BODY_TURN_FOLLOW 2.5f    // how strongly a turn rotates the body
#define BODY_TURN_RETURN 4.0f    // how fast the body eases back to center (per sec)
#define BODY_TURN_MAX 0.7f       // radians, max body twist away from forward

// Game Dimensions
#define MAZE_H 20
#define MAZE_W 20
#define MAZE_SCALE 0.95
#define MAZE_SEED 100
#define BAMBOO_DENSITY 3

class Application : public EventCallbacks {
	public:
		WindowManager* windowManager = nullptr;

		shared_ptr<Program> shader;	// Texture shader program
		shared_ptr<Program> skyboxShader;
		shared_ptr<Program> particleShader;
		shared_ptr<Program> simpleShader; // material-only, for the untextured dummy

		// Objects
		Ground groundObject;
		BambooWall bambooWallObject;
		shared_ptr<Skybox> skybox;
		MyObject chestObject;

		// Third-person player model. dummy.obj ships with no .mtl and no UVs, so
		// it is loaded as plain geometry and drawn with the material shader. The
		// model is 29 separately-named body parts, keyed here so they can be
		// assembled into a joint hierarchy for the walk animation.
		std::map<std::string, shared_ptr<Shape>> dummyParts;

		// Walk animation state.
		float walkPhase = 0.0f;    // advances while moving; drives the sin() swings
		float walkBlend = 0.0f;    // 0 idle .. 1 walking, eased so it doesn't snap
		float strafePhase = 0.0f;  // advances while strafing; drives the shuffle
		float strafeBlend = 0.0f;  // 0 .. 1 strafe shuffle amount, eased
		float prevYawRaw = 0.0f;   // last frame's raw yaw, to detect turning
		float bodyYawOffset = 0.0f; // extra body rotation during/after a turn
		float camBoom = TP_BOOM_DIST; // smoothed third-person boom length

		// Celebration particle burst at the chest.
		shared_ptr<particleSys> chestParticles;

		// =========================================================================

		// Keymap Binary Array
		bool keys[1024] = { false };

		// =========================================================================
		// Camera Data
		enum CameraMode {
			FPS, 
			BIRD,
			TOPDOWN, // static whole-map view; movement disabled
		};
		CameraMode cameraMode = FPS;

		// Bezier animation. The celebration figure-8 is four cubic segments.
		Spline splinepath[4];
		int splineSeg = 0; // which segment of the figure-8 is currently playing
		vec3 birdEye = vec3(-6.0f, 0.0f, 5.0f);
		vec3 birdLookAt = vec3(0.0f, 0.0f, 0.0f);

		// Celebration state. Set once the player reaches the chest, so the whole
		// sequence triggers a single time. celebrationTime drives the phases.
		bool celebrating = false;
		float celebrationTime = 0.0f;   // seconds since the celebration began
		bool particlesStarted = false;  // true once the chest finished rising

		// X/Z follow MAZE_SCALE so the chest stays in the maze's corner cell.
		vec3 chestLocation = vec3((-MAZE_H+1.0f)*MAZE_SCALE, -1.2f, (-MAZE_W+1.0f)*MAZE_SCALE);

		// FPS Camera State
		// vec3 camFpsPos = vec3(MAZE_H-1.0f, 0.0f, MAZE_W-1.0f);
		vec3 camFpsPos = vec3(chestLocation.x+2.0f*MAZE_SCALE, 0.0f, chestLocation.z); // TODO: this is just for the demo, replace this line of code with what is above

		float camFpsYaw = 0.0f; // horizontal
		float camFpsPitch = 0.0f; // vertical

		double prevMouseX= 0.0f;
		double prevMouseY = 0.0f;
		bool initMousePos = true; // If we have no "prev" mouse positions

		// =========================================================================

		// Maze Data
		Maze maze = Maze(MAZE_W, MAZE_H);

		void processKeyboardState() {
			if (cameraMode == FPS) {
				float yaw = camFpsYaw * MOUSE_FPS_SENSE_YAW;

				vec3 forward(-sin(yaw), 0.0f, -cos(yaw));
				float pitch = camFpsPitch * MOUSE_FPS_SENSE_PITCH;
				// vec3 forward(
				// 		-sin(yaw) * cos(pitch),
				// 		sin(pitch),
				// 		-cos(yaw) * cos(pitch)
				// 		); // For old floating fps mode 

				vec3 right(cos(yaw), 0.0f, -sin(yaw));
				vec3 delta(0.0f, 0.0f, 0.0f);

				// === WASD FPS Controls ===============================================
				if (keys[GLFW_KEY_W]) {
					delta += vec3(forward.x * WASD_FPS_SENSE, 0.0f, forward.z * WASD_FPS_SENSE);
					// delta += forward * WASD_FPS_SENSE; // For old floating fps mode
				}
				if (keys[GLFW_KEY_S]) {
					delta -= vec3(forward.x * WASD_FPS_SENSE, 0.0f, forward.z * WASD_FPS_SENSE);
					// delta -= forward * WASD_FPS_SENSE; // For old floating fps mode
				}
				if (keys[GLFW_KEY_D]) {
					delta += vec3(right.x * WASD_FPS_SENSE, 0.0f, right.z * WASD_FPS_SENSE);
				}
				if (keys[GLFW_KEY_A]) {
					delta -= vec3(right.x * WASD_FPS_SENSE, 0.0f, right.z * WASD_FPS_SENSE);
				}

				// Collide the character against the walls. The character now lives
				// at camFpsPos (the camera orbits behind it), so this is the
				// player body, and it no longer swings through walls when turning.
				vec3 nextPosition = camFpsPos + delta;
				if (!maze.collides(nextPosition, FPS_COLLISION_RADIUS, MAZE_SCALE)) {
					camFpsPos = nextPosition;
				}
				else {
					// Blocked head-on. The maze walls are axis-aligned, so try the
					// X and Z parts of the move on their own. Keeping whichever one
					// is still clear lets the player slide along the wall instead
					// of stopping dead.
					vec3 slideX = camFpsPos + vec3(delta.x, delta.y, 0.0f);
					vec3 slideZ = camFpsPos + vec3(0.0f, delta.y, delta.z);

					if (!maze.collides(slideX, FPS_COLLISION_RADIUS, MAZE_SCALE)) {
						camFpsPos = slideX;
					}
					else if (!maze.collides(slideZ, FPS_COLLISION_RADIUS, MAZE_SCALE)) {
						camFpsPos = slideZ;
					}
					// Both axes blocked (a corner): stay put.
				}

				// Reaching the chest starts the celebration: hand control to the
				// bezier fly-around that orbits the chest. Only fires once.
				if (!celebrating) {
					vec2 toChest(
							camFpsPos.x - chestLocation.x,
							camFpsPos.z - chestLocation.z);
					if (length(toChest) <= CHEST_REACH_RADIUS) {
						celebrating = true;
						celebrationTime = 0.0f;
						particlesStarted = false;
						initCamera();          // build the figure-8, reset to its start
						cameraMode = BIRD;
					}
				}
			}
			else if (cameraMode == BIRD) {
				// TODO: Just move the person
			}
		}

		void keyCallback(GLFWwindow *window, int key, int scancode, int action, int mods) {
			if (key == GLFW_KEY_ESCAPE && action == GLFW_PRESS) {
				glfwSetWindowShouldClose(window, GL_TRUE);
			}

			// === WASD FPS Controls =================================================
			if (key == GLFW_KEY_W || 
					key == GLFW_KEY_A || 
					key == GLFW_KEY_S || 
					key == GLFW_KEY_D) {
				// No matter what, if the key is pressed, then set the flag to be true
				if (action == GLFW_PRESS) {
					keys[key] = true;
				}
				else if (action == GLFW_RELEASE) {
					keys[key] = false;
				}
			}

			// === Switching FPS to Birds Eye View ===================================
			// Try to get one key to toggle
			if (key == GLFW_KEY_F && GLFW_PRESS) {
				cameraMode = FPS;
			}

			if (key == GLFW_KEY_G && GLFW_PRESS) {
				cameraMode = BIRD;
			}

			// Space toggles the static top-down map view on/off.
			if (key == GLFW_KEY_SPACE && action == GLFW_PRESS) {
				cameraMode = (cameraMode == TOPDOWN) ? FPS : TOPDOWN;
			}
		}

		void mouseButtonCallback(GLFWwindow *window, int button, int action, int mods) {
			double posX, posY;

			if (action == GLFW_PRESS) {
				// TODO: set a lamp to the closest lamp node position if you have any lamps left?

				cout << "Pos X " << posX <<  " Pos Y " << posY << endl;
			}
		}

		void cursorPosCallback(GLFWwindow *window, double pos_x, double pos_y) {
			if (INVERTED_MOUSE_CONTROLS) {
				pos_x = -pos_x;
				pos_y = -pos_y;
			}

			if (initMousePos) {
				prevMouseX = pos_x;
				prevMouseY = pos_y;
				initMousePos = false;
			}
			// Get the change in mouse position from the previous poll 
			float deltax = prevMouseX - pos_x;
			float deltay = prevMouseY - pos_y;
			prevMouseX = pos_x;
			prevMouseY = pos_y;

			// Use Deltas to calculate the yaw and pitch of the camera
			camFpsPitch += deltay;
			camFpsYaw += deltax;

			// Clamp pitch: a little up (less sky), more down (more ground).
			camFpsPitch = clamp(camFpsPitch, -PITCH_CLAMP_DOWN_DEG, PITCH_CLAMP_UP_DEG);
		}

		void resizeCallback(GLFWwindow *window, int width, int height) {
			glViewport(0, 0, width, height);
		}

		void initObjects(const std::string& resourceDirectory) {
			GLSL::checkVersion();

			groundObject = Ground(resourceDirectory+GROUND_TEX);
			bambooWallObject = BambooWall(resourceDirectory, BAMBOO_DENSITY);
			skybox = make_shared<Skybox>();
			skybox->init(skyboxShader, resourceDirectory + SKYBOX_TEX);
			chestObject = MyObject(
					resourceDirectory+CHEST_OBJ, 
					{
					resourceDirectory+CHEST_TEX_1,
					resourceDirectory+CHEST_TEX_2,
					resourceDirectory+CHEST_TEX_3,
					resourceDirectory+CHEST_TEX_4,
					resourceDirectory+CHEST_TEX_5,
					}, 
					{ 4, 2, 0, 3, 1 });

			// Burst emitter sits at the chest's XZ. Particles clamp to y >= 0, so
			// a small positive height starts them just above the floor.
			chestParticles = make_shared<particleSys>(
					vec3(chestLocation.x, 0.1f, chestLocation.z));
			chestParticles->gpuSetup();

			loadDummy(resourceDirectory);
		}

		// Load dummy.obj as plain, untextured geometry. It references a missing
		// .mtl, so tinyobj will warn but still return the meshes; we ignore
		// materials and shade it with a flat color via the material shader.
		void loadDummy(const std::string &resourceDirectory) {
			std::string errStr;
			vector<tinyobj::shape_t> TOshapes;
			vector<tinyobj::material_t> objMaterials;

			bool rc = tinyobj::LoadObj(
					TOshapes,
					objMaterials,
					errStr,
					(resourceDirectory + DUMMY_OBJ).c_str());

			if (!rc) {
				cerr << "Failed to load " << DUMMY_OBJ << ": " << errStr << endl;
				return;
			}

			for (size_t i = 0; i < TOshapes.size(); ++i) {
				auto shape = make_shared<Shape>();
				shape->createShape(TOshapes[i]);
				shape->measure();
				if (TOshapes[i].mesh.normals.empty()) {
					shape->interpNormals();
				}
				shape->init();

				// Part names look like "dummy_Lfoot_dummy_hips3_...". The token
				// between the first two underscores (e.g. "Lfoot") is the body
				// part we key on.
				std::string name = TOshapes[i].name;
				std::string part = name;
				size_t first = name.find('_');
				if (first != std::string::npos) {
					size_t second = name.find('_', first + 1);
					part = name.substr(first + 1,
							second == std::string::npos
								? std::string::npos
								: second - first - 1);
				}
				if (part.empty()) {
					part = "part" + std::to_string(i);
				}

				dummyParts[part] = shape;
			}

			cout << "Loaded dummy with " << dummyParts.size() << " parts:";
			for (const auto &kv : dummyParts) {
				cout << " " << kv.first;
			}
			cout << endl;
		}

		// --- Dummy walk-animation helpers ------------------------------------

		// Draw one body part with the current Model matrix. No-op if the part
		// name is missing, so the rig degrades gracefully.
		void drawPart(const std::string &name, shared_ptr<MatrixStack> Model) {
			auto it = dummyParts.find(name);
			if (it == dummyParts.end()) {
				return;
			}
			glUniformMatrix4fv(simpleShader->getUniform("M"), 1, GL_FALSE,
					value_ptr(Model->topMatrix()));
			it->second->draw(simpleShader);
		}

		vec3 partCenter(const std::string &name) const {
			auto it = dummyParts.find(name);
			if (it == dummyParts.end()) {
				return vec3(0.0f);
			}
			return 0.5f * (it->second->min + it->second->max);
		}

		// Joint pivots in the model's own (Z-up) space. Z is up, so a leg part's
		// "top" (max.z) is where it meets the joint above it (hip or knee).
		vec3 jointTop(const std::string &name) const {
			auto it = dummyParts.find(name);
			if (it == dummyParts.end()) {
				return vec3(0.0f);
			}
			vec3 c = partCenter(name);
			return vec3(c.x, c.y, it->second->max.z);
		}

		// For a T-pose arm (which runs along Y), the end nearest the body
		// centerline is the shoulder, the far end is the elbow.
		vec3 armInner(const std::string &name) const {
			auto it = dummyParts.find(name);
			if (it == dummyParts.end()) {
				return vec3(0.0f);
			}
			vec3 c = partCenter(name);
			float innerY = (c.y > 0.0f) ? it->second->min.y : it->second->max.y;
			return vec3(c.x, innerY, c.z);
		}
		vec3 armOuter(const std::string &name) const {
			auto it = dummyParts.find(name);
			if (it == dummyParts.end()) {
				return vec3(0.0f);
			}
			vec3 c = partCenter(name);
			float outerY = (c.y > 0.0f) ? it->second->max.y : it->second->min.y;
			return vec3(c.x, outerY, c.z);
		}

		// Rotate the current subtree about a model-space pivot.
		static void jointRotate(shared_ptr<MatrixStack> Model, const vec3 &pivot,
				float angle, const vec3 &axis) {
			Model->translate(pivot);
			Model->rotate(angle, axis);
			Model->translate(-pivot);
		}

		// March from origin along dir and return how far we can go before hitting
		// a wall, capped at maxDist. Used to retract the camera boom so it does
		// not clip through walls behind the character.
		float clearDistance(const vec3 &origin, const vec3 &dir, float maxDist) {
			const int STEPS = 10;
			for (int i = 1; i <= STEPS; i++) {
				float d = maxDist * static_cast<float>(i) / STEPS;
				if (maze.collides(origin + dir * d, FPS_COLLISION_RADIUS, MAZE_SCALE)) {
					return maxDist * static_cast<float>(i - 1) / STEPS;
				}
			}
			return maxDist;
		}

		// Advance the locomotion state once per frame. Kept separate from
		// rendering so the camera (head-bob) and the model read the same
		// up-to-date phase/blend values.
		void updateLocomotion(float frametime) {
			float yawDelta = camFpsYaw - prevYawRaw;
			prevYawRaw = camFpsYaw;
			bool turning = fabs(yawDelta) > TURN_THRESHOLD;

			// Strafing (A/D) shuffles; moving forward/back or turning walks.
			bool strafing  = keys[GLFW_KEY_A] || keys[GLFW_KEY_D];
			bool stepping  = keys[GLFW_KEY_W] || keys[GLFW_KEY_S] || turning;
			bool walking   = (cameraMode == FPS) && stepping && !strafing;
			bool shuffling = (cameraMode == FPS) && strafing;

			walkPhase   += frametime * WALK_SPEED;
			strafePhase += frametime * STRAFE_SPEED;
			walkBlend   += (walking   ? 1.0f : -1.0f) * frametime * WALK_BLEND_RATE;
			strafeBlend += (shuffling ? 1.0f : -1.0f) * frametime * STRAFE_BLEND_RATE;
			walkBlend   = clamp(walkBlend,   0.0f, 1.0f);
			strafeBlend = clamp(strafeBlend, 0.0f, 1.0f);

			// Body turn-lag: rotate into a turn, then ease back to facing forward.
			bodyYawOffset += (yawDelta * MOUSE_FPS_SENSE_YAW) * BODY_TURN_FOLLOW;
			bodyYawOffset -= bodyYawOffset * clamp(BODY_TURN_RETURN * frametime, 0.0f, 1.0f);
			bodyYawOffset = clamp(bodyYawOffset, -BODY_TURN_MAX, BODY_TURN_MAX);
		}

		// Vertical bob shared by camera and body, two bobs per stride.
		float locomotionBob(float amp) const {
			return amp * (sin(2.0f * walkPhase) * walkBlend
					+ sin(2.0f * strafePhase) * strafeBlend);
		}

		// Assemble and animate the dummy as a joint hierarchy: core body, then
		// each arm (shoulder -> elbow -> wrist) and leg (hip -> knee -> ankle).
		void renderDummy(float frametime,
				shared_ptr<MatrixStack> Projection,
				shared_ptr<MatrixStack> View,
				shared_ptr<MatrixStack> Model) {

			if (dummyParts.empty()) {
				return;
			}

			const vec3 X(1.0f, 0.0f, 0.0f);
			const vec3 Y(0.0f, 1.0f, 0.0f);
			const vec3 Z(0.0f, 0.0f, 1.0f);
			const float PI = 3.14159265f;

			float wb = walkBlend;
			float sb = strafeBlend;
			float p = walkPhase;
			float q = strafePhase;

			// Which world-side each leg is on (to step/splay outward).
			float sideLegL = (partCenter("Lupperleg").y > 0.0f) ? 1.0f : -1.0f;
			float sideLegR = (partCenter("Rupperleg").y > 0.0f) ? 1.0f : -1.0f;

			// ---- WALK: each limb is a 3-joint chain swinging forward/back ----
			// Legs: hip swing, knee bend, ankle flex (L/R in opposite phase).
			float hipWalkL  =  LEG_SWING * sin(p) * wb;
			float hipWalkR  = -LEG_SWING * sin(p) * wb;
			float kneeWalkL = KNEE_BEND * (0.5f - 0.5f * cos(p))      * wb;
			float kneeWalkR = KNEE_BEND * (0.5f - 0.5f * cos(p + PI)) * wb;
			float footWalkL = FOOT_FLEX * sin(p + 1.0f)      * wb; // trails the knee
			float footWalkR = FOOT_FLEX * sin(p + PI + 1.0f) * wb;
			// Arms: shoulder swing (counter to legs), elbow bend, wrist flex.
			float shoWalkL  = -ARM_SWING * sin(p) * wb;
			float shoWalkR  =  ARM_SWING * sin(p) * wb;
			float elbWalkL  = ELBOW_BEND * (0.5f - 0.5f * cos(p + PI)) * wb;
			float elbWalkR  = ELBOW_BEND * (0.5f - 0.5f * cos(p))      * wb;
			float wriWalkL  = WRIST_FLEX * sin(p + PI) * wb;
			float wriWalkR  = WRIST_FLEX * sin(p)      * wb;

			// ---- STRAFE: realistic side shuffle. Legs alternately step out to
			// the side (hip abduction about X) with a knee lift and ankle flex;
			// arms stay down with a small balancing sway and a held elbow bend. --
			float step  = sin(q);
			float stepL = (step > 0.0f) ?  step : 0.0f; // left foot out on +phase
			float stepR = (step < 0.0f) ? -step : 0.0f; // right foot out on -phase
			float hipAbductL  = sideLegL * STRAFE_STEP_SPREAD * stepL * sb; // X
			float hipAbductR  = sideLegR * STRAFE_STEP_SPREAD * stepR * sb;
			float kneeStrafeL = STRAFE_KNEE * stepL * sb;
			float kneeStrafeR = STRAFE_KNEE * stepR * sb;
			float footStrafeL = FOOT_FLEX * stepL * sb;
			float footStrafeR = FOOT_FLEX * stepR * sb;
			float shoStrafeL  =  STRAFE_ARM_SWING * step * sb;
			float shoStrafeR  = -STRAFE_ARM_SWING * step * sb;

			// ---- Combine walk + strafe at each joint ----
			// Elbows/wrists bend about Z. The two arms mirror across Y, so a
			// forward bend needs opposite signs per side (this is what fixes the
			// left elbow bending the wrong way).
			float elbowSignL = (partCenter("Lbicep").y > 0.0f) ? -1.0f : 1.0f;
			float elbowSignR = (partCenter("Rbicep").y > 0.0f) ? -1.0f : 1.0f;

			float hipSwingL = hipWalkL;              // Y: forward/back (walk)
			float hipSwingR = hipWalkR;
			float kneeL = kneeWalkL + kneeStrafeL;   // Y
			float kneeR = kneeWalkR + kneeStrafeR;
			float footL = footWalkL + footStrafeL;   // Y (ankle)
			float footR = footWalkR + footStrafeR;
			float shoL  = shoWalkL + shoStrafeL;     // Y (shoulder)
			float shoR  = shoWalkR + shoStrafeR;
			// Walk bend plus a strong strafe curl that lifts the hands to the chest.
			float elbL  = (elbWalkL + STRAFE_ELBOW * sb) * elbowSignL; // Z (elbow)
			float elbR  = (elbWalkR + STRAFE_ELBOW * sb) * elbowSignR;
			float wriL  = wriWalkL * elbowSignL;     // Z (wrist)
			float wriR  = wriWalkR * elbowSignR;

			// Arm droop: fully down for walk/idle. While strafing the arms come
			// up a bit and the elbows "flap" up and down in sync (the droop,
			// i.e. shoulder abduction, oscillates).
			float flap = STRAFE_FLAP * sin(q) * sb;
			float droopMag = mix(ARM_DROOP, STRAFE_ARM_DROOP, sb) - flap;
			float droopL = (partCenter("Lbicep").y > 0.0f) ? -droopMag : droopMag;
			float droopR = (partCenter("Rbicep").y > 0.0f) ? -droopMag : droopMag;

			// Up/down bob of the whole body while moving.
			float bodyBob = locomotionBob(BODY_BOB_AMP);

			// The character stands at camFpsPos; the camera orbits behind it.
			float yaw = camFpsYaw * MOUSE_FPS_SENSE_YAW;
			vec3 pos = camFpsPos;

			simpleShader->bind();
			glUniformMatrix4fv(simpleShader->getUniform("P"), 1, GL_FALSE, value_ptr(Projection->topMatrix()));
			glUniformMatrix4fv(simpleShader->getUniform("V"), 1, GL_FALSE, value_ptr(View->topMatrix()));
			glUniform3f(simpleShader->getUniform("lightPos0"), camFpsPos.x, camFpsPos.y, camFpsPos.z);
			glUniform3f(simpleShader->getUniform("lightColor0"), 1.0f, 1.0f, 1.0f);
			glUniform3f(simpleShader->getUniform("MatAmb"),  0.06f, 0.07f, 0.10f);
			glUniform3f(simpleShader->getUniform("MatDif"),  0.20f, 0.35f, 0.70f);
			glUniform3f(simpleShader->getUniform("MatSpec"), 0.25f, 0.25f, 0.25f);
			glUniform1f(simpleShader->getUniform("MatShine"), 16.0f);

			Model->pushMatrix();
			Model->loadIdentity();
			Model->translate(vec3(pos.x, DUMMY_FEET_Y + bodyBob, pos.z));
			// Face the camera's look direction, plus the transient turn-lag twist.
			Model->rotate(yaw + DUMMY_YAW_OFFSET + bodyYawOffset, Y);
			Model->rotate(radians(-90.0f), X); // Z-up model -> world Y-up
			Model->scale(vec3(DUMMY_SCALE));

			// --- Core (root): pelvis, torso, head, shoulders all stay put ---
			drawPart("hips", Model);
			drawPart("belly", Model);
			drawPart("Lpelvis", Model);
			drawPart("Rpelvis", Model);
			drawPart("torso", Model);
			drawPart("neck", Model);
			drawPart("head", Model);
			drawPart("Lshoulder", Model);
			drawPart("Rshoulder", Model);

			// --- Left arm: shoulder -> elbow -> wrist (three nested joints) ---
			Model->pushMatrix();
				Model->translate(armInner("Lbicep"));
				Model->rotate(shoL, Y);     // shoulder forward/back swing
				Model->rotate(droopL, X);   // fold down from the T-pose
				Model->translate(-armInner("Lbicep"));
				drawPart("Lbicep", Model);
				Model->pushMatrix();
					// Bend about Z: the arm lies along Y here, so Z is
					// perpendicular to it (Y would just twist the forearm).
					jointRotate(Model, armOuter("Lbicep"), elbL, Z); // elbow
					drawPart("Lelbow", Model);
					drawPart("Lforearm", Model);
					Model->pushMatrix();
						jointRotate(Model, armInner("Lhand"), wriL, Z); // wrist
						drawPart("Lwrist", Model);
						drawPart("Lhand", Model);
					Model->popMatrix();
				Model->popMatrix();
			Model->popMatrix();

			// --- Right arm ---
			Model->pushMatrix();
				Model->translate(armInner("Rbicep"));
				Model->rotate(shoR, Y);
				Model->rotate(droopR, X);
				Model->translate(-armInner("Rbicep"));
				drawPart("Rbicep", Model);
				Model->pushMatrix();
					jointRotate(Model, armOuter("Rbicep"), elbR, Z); // elbow
					drawPart("Relbow", Model);
					drawPart("Rforearm", Model);
					Model->pushMatrix();
						jointRotate(Model, armInner("Rhand"), wriR, Z); // wrist
						drawPart("Rwrist", Model);
						drawPart("Rhand", Model);
					Model->popMatrix();
				Model->popMatrix();
			Model->popMatrix();

			// --- Left leg: hip -> knee -> ankle (three nested joints) ---
			Model->pushMatrix();
				Model->translate(jointTop("Lupperleg"));
				Model->rotate(hipAbductL, X); // side-step abduction (strafe)
				Model->rotate(hipSwingL, Y);  // forward/back swing (walk)
				Model->translate(-jointTop("Lupperleg"));
				drawPart("Lupperleg", Model);
				Model->pushMatrix();
					jointRotate(Model, jointTop("Llowerleg"), kneeL, Y); // knee
					drawPart("Lknee", Model);
					drawPart("Llowerleg", Model);
					Model->pushMatrix();
						jointRotate(Model, jointTop("Lfoot"), footL, Y); // ankle
						drawPart("Lankle", Model);
						drawPart("Lfoot", Model);
					Model->popMatrix();
				Model->popMatrix();
			Model->popMatrix();

			// --- Right leg ---
			Model->pushMatrix();
				Model->translate(jointTop("Rupperleg"));
				Model->rotate(hipAbductR, X);
				Model->rotate(hipSwingR, Y);
				Model->translate(-jointTop("Rupperleg"));
				drawPart("Rupperleg", Model);
				Model->pushMatrix();
					jointRotate(Model, jointTop("Rlowerleg"), kneeR, Y); // knee
					drawPart("Rknee", Model);
					drawPart("Rlowerleg", Model);
					Model->pushMatrix();
						jointRotate(Model, jointTop("Rfoot"), footR, Y); // ankle
						drawPart("Rankle", Model);
						drawPart("Rfoot", Model);
					Model->popMatrix();
				Model->popMatrix();
			Model->popMatrix();

			Model->popMatrix();
			simpleShader->unbind();
		}


		// Center of the risen chest, which the celebration camera looks at and
		// the particles erupt from.
		vec3 chestCenter() const {
			return vec3(chestLocation.x,
					chestLocation.y + CHEST_RISE_HEIGHT,
					chestLocation.z);
		}

		// Gerono lemniscate (a figure-8): long axis along sideAxis, the crossing
		// weaves along frontAxis. angle in radians.
		static vec3 fig8Point(float angle, const vec3 &center,
				const vec3 &sideAxis, const vec3 &frontAxis) {
			float p = cos(angle);
			float q = sin(angle) * cos(angle);
			return center + p * sideAxis + q * frontAxis;
		}

		static vec3 fig8Tangent(float angle,
				const vec3 &sideAxis, const vec3 &frontAxis) {
			float dp = -sin(angle);
			float dq = cos(2.0f * angle);
			return dp * sideAxis + dq * frontAxis;
		}

		void initCamera() {
			// The celebration camera traces a horizontal figure-8 sitting in
			// front of the chest, always looking back at the risen chest.
			//
			//   sideAxis  = long axis; the camera sweeps left/right across the front
			//   frontAxis = short axis; the crossing weaves slightly toward/away
			//
			// The chest is in a maze corner, so "front" is the open interior
			// (+x, +z); "side" is the perpendicular horizontal direction.
			vec3 frontDir = normalize(vec3(1.0f, 0.0f, 1.0f));
			vec3 sideDir  = normalize(vec3(1.0f, 0.0f, -1.0f));

			vec3 center = chestLocation + frontDir * FIG8_FRONT_DISTANCE;
			center.y = FIG8_HEIGHT;

			vec3 sideAxis  = sideDir  * FIG8_WIDTH;
			vec3 frontAxis = frontDir * FIG8_DEPTH;

			// Sample the lemniscate at four quarter angles and connect each
			// quarter with a cubic Bezier whose handles come from the curve's
			// tangent (Hermite -> Bezier). Adjacent segments then share tangents,
			// so the 8 is smooth and loops seamlessly.
			const float quarter = radians(90.0f);
			const float k = quarter / 3.0f; // Hermite-to-Bezier handle length

			for (int i = 0; i < 4; i++) {
				float a0 = quarter * i;
				float a1 = quarter * (i + 1);

				vec3 p0 = fig8Point(a0, center, sideAxis, frontAxis);
				vec3 p3 = fig8Point(a1, center, sideAxis, frontAxis);
				vec3 c1 = p0 + k * fig8Tangent(a0, sideAxis, frontAxis);
				vec3 c2 = p3 - k * fig8Tangent(a1, sideAxis, frontAxis);

				splinepath[i] = Spline(p0, c1, c2, p3, FIG8_SEG_DURATION);
			}

			splineSeg = 0;
			birdEye = splinepath[0].getPosition();

			// Look at the chest's floated-up position throughout the celebration.
			birdLookAt = chestCenter();
		}

		// TODO: rename this to initShaders or something
		void init(const std::string& resourceDirectory) {
			GLSL::checkVersion();

			// Set background color.
			glClearColor(.72f, .84f, 1.06f, 1.0f);
			// Enable z-buffer test.
			glEnable(GL_DEPTH_TEST);


			// === Init the GLSL program for the skybox ==============================
			// init()
			skyboxShader = make_shared<Program>();
			skyboxShader->setShaderNames(resourceDirectory + "/skybox/skybox_vert.glsl", resourceDirectory + "/skybox/skybox_frag.glsl");
			skyboxShader->init();
			skyboxShader->addUniform("P");
			skyboxShader->addUniform("V");
			skyboxShader->addUniform("M");
			skyboxShader->addUniform("Texture0");
			skyboxShader->addAttribute("vertPos");
			skyboxShader->addAttribute("vertTex");

			// === Initialize the GLSL program that we will use for MyObjects ========
			shader = make_shared<Program>();
			shader->setVerbose(true);
			shader->setShaderNames(resourceDirectory + "/tex_vert.glsl", resourceDirectory + "/tex_frag0.glsl");
			shader->init();
			shader->addUniform("P");
			shader->addUniform("V");
			shader->addUniform("M");
			shader->addUniform("Texture0");
			shader->addAttribute("vertPos");
			shader->addAttribute("vertNor");
			shader->addAttribute("vertTex");
			shader->addUniform("MatAmb");
			shader->addUniform("MatDif");
			shader->addUniform("MatSpec");
			shader->addUniform("MatShine");
			shader->addUniform("lightPos0");
			shader->addUniform("lightColor0");
			shader->addUniform("lightPos1");
			shader->addUniform("lightColor1");

			// === Init the GLSL program for the celebration particles ===============
			particleShader = make_shared<Program>();
			particleShader->setVerbose(true);
			particleShader->setShaderNames(
					resourceDirectory + "/particle_vert.glsl",
					resourceDirectory + "/particle_frag.glsl");
			particleShader->init();
			particleShader->addUniform("P");
			particleShader->addUniform("V");
			particleShader->addUniform("M");
			particleShader->addAttribute("vertPos");
			particleShader->addAttribute("vertCol");

			// === Init the material-only shader for the dummy =======================
			simpleShader = make_shared<Program>();
			simpleShader->setVerbose(true);
			simpleShader->setShaderNames(
					resourceDirectory + "/simple_vert.glsl",
					resourceDirectory + "/simple_frag.glsl");
			simpleShader->init();
			simpleShader->addUniform("P");
			simpleShader->addUniform("V");
			simpleShader->addUniform("M");
			simpleShader->addUniform("lightPos0");
			simpleShader->addUniform("lightColor0");
			simpleShader->addUniform("MatAmb");
			simpleShader->addUniform("MatDif");
			simpleShader->addUniform("MatSpec");
			simpleShader->addUniform("MatShine");
			simpleShader->addAttribute("vertPos");
			simpleShader->addAttribute("vertNor");
			simpleShader->addAttribute("vertTex");

			// === Generate the Maze =================================================
			maze.generateRecursiveBacktracker(MAZE_SEED);
		}

		// Helper function to pass material data to the GPU
		void setMaterial(shared_ptr<Program> curS, int i) {
			switch (i) {
				case 0: // Polished Gold
					glUniform3f(curS->getUniform("MatAmb"), 0.247, 0.225, 0.065);
					glUniform3f(curS->getUniform("MatDif"), 0.401, 0.365, 0.106);
					glUniform3f(curS->getUniform("MatSpec"), 0.797, 0.723, 0.210);
					glUniform1f(curS->getUniform("MatShine"), 83.2);
					break;
			}
		}

		void setModel(std::shared_ptr<Program> prog, std::shared_ptr<MatrixStack>M) {
			glUniformMatrix4fv(prog->getUniform("M"), 1, GL_FALSE, value_ptr(M->topMatrix()));
		}

		void render(float frametime) {
			// Get current frame buffer size.
			int width, height;
			glfwGetFramebufferSize(windowManager->getHandle(), &width, &height);
			glViewport(0, 0, width, height);

			// Clear framebuffer
			glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);

			// Update walk/strafe/turn state once per frame so the camera bob and
			// the model animation below share the same values.
			updateLocomotion(frametime);

			// Advance the celebration clock. Once the chest has finished rising,
			// move the particle emitter to the chest's center and let it erupt.
			if (celebrating) {
				celebrationTime += frametime;
				if (!particlesStarted && celebrationTime >= CHEST_RISE_DURATION) {
					particlesStarted = true;
					chestParticles->setSource(
							chestCenter() + vec3(0.0f, PARTICLE_SPAWN_RAISE, 0.0f));
				}
			}

			// Create the matrix stacks - please leave these alone for now
			auto Projection = make_shared<MatrixStack>();
			auto View = make_shared<MatrixStack>();
			auto Model = make_shared<MatrixStack>();

			// Apply perspective projection.
			float aspect = width/(float)height;
			Projection->pushMatrix();
			// Projection->perspective(32.0f, aspect, 0.01f, 100.0f);
			Projection->perspective(45.0f, aspect, 0.01f, 100.0f);

			// Update the Global Camera
			// Build the view matrix from the camera position and viewing direction.
			View->pushMatrix();
			View->loadIdentity();
			switch (cameraMode) {
				case FPS: 
					{
						float yaw = camFpsYaw * MOUSE_FPS_SENSE_YAW;
						float pitch = camFpsPitch * MOUSE_FPS_SENSE_PITCH;

						vec3 forward(
								-sin(yaw) * cos(pitch),
								sin(pitch),
								-cos(yaw) * cos(pitch)
								);

						// Third-person boom: aim at the character and sit behind it
						// along the look direction. Pitching orbits the camera so
						// the character stays centered instead of drifting out of
						// frame. The boom shortens if a wall is behind.
						vec3 anchor = camFpsPos + vec3(0.0f, TP_ANCHOR_Y, 0.0f);
						float target = clearDistance(anchor, -forward, TP_BOOM_DIST);
						target = std::max(target, TP_MIN_BOOM);

						// Retract instantly to avoid clipping a wall that just got
						// close, but ease back out so zooming is not jarring.
						if (target < camBoom) {
							camBoom = target;
						} else {
							camBoom += (target - camBoom) *
								clamp(BOOM_EASE * frametime, 0.0f, 1.0f);
						}

						vec3 eye = anchor - forward * camBoom;

						// Head-bob: lift the whole rig (eye and target together)
						// up and down while moving, so the framing stays but the
						// view bobs.
						float bob = locomotionBob(CAM_BOB_AMP);
						eye.y += bob;
						anchor.y += bob;

						// Never let the camera drop below the ground plane.
						eye.y = std::max(eye.y, -1.10f);

						View->lookAt(
								eye,
								anchor,
								vec3(0.0f, 1.0f, 0.0f)
								);
						break;
					}

				case BIRD:
					{
						bool chestStillRising =
							celebrating && celebrationTime < CHEST_RISE_DURATION;

						if (chestStillRising) {
							// Hold at the start of the 8 while the chest floats up.
							birdEye = splinepath[splineSeg].getPosition();
						}
						else {
							// Fly the figure-8, advancing to the next segment and
							// wrapping back to 0 so the flight loops for the whole
							// celebration.
							splinepath[splineSeg].update(frametime);
							birdEye = splinepath[splineSeg].getPosition();
							if (splinepath[splineSeg].isDone()) {
								splinepath[splineSeg].reset();
								splineSeg = (splineSeg + 1) % 4;
							}
						}

						View->lookAt(
								birdEye,
								birdLookAt,
								vec3(0.0f, 1.0f, 0.0f)
								);
						break;
					}

				case TOPDOWN:
					{
						// Static view straight down on the center of the maze,
						// high enough to frame the whole map. -Z points to the
						// top of the screen (can't use +Y as up when looking down).
						vec3 eye(0.0f, TOPDOWN_HEIGHT, 0.0f);
						vec3 center(0.0f, 0.0f, 0.0f);
						View->lookAt(eye, center, vec3(0.0f, 0.0f, -1.0f));
						break;
					}
			}

		// == TEXTURE GLSL PROGRAM ===============================================
		shader->bind();

		glUniformMatrix4fv(shader->getUniform("P"), 1, GL_FALSE, value_ptr(Projection->topMatrix()));
		glUniformMatrix4fv(shader->getUniform("V"), 1, GL_FALSE, value_ptr(View->topMatrix()));
		glUniformMatrix4fv(shader->getUniform("M"), 1, GL_FALSE, value_ptr(Model->topMatrix()));

		// Material for textured objects
		glUniform3f(shader->getUniform("lightPos0"), camFpsPos.x, camFpsPos.y, camFpsPos.z);
		glUniform3f(shader->getUniform("lightColor0"), 1.0f, 1.0f, 1.0f);

		glUniform3f(shader->getUniform("lightPos1"), 0.0f, BIRD_HEIGHT, 0.0f);
		glUniform3f(shader->getUniform("lightColor1"), 0.5f, 0.42f, 0.31f);

		glUniform3f(shader->getUniform("MatAmb"),  0.12f, 0.12f, 0.12f);
		glUniform3f(shader->getUniform("MatDif"),  1.0f,  1.0f,  1.0f);
		glUniform3f(shader->getUniform("MatSpec"), 0.25f, 0.25f, 0.25f);
		glUniform1f(shader->getUniform("MatShine"), 32.0f);

		// -- Draw objects -------------------------------------------------------
		maze.render(shader, bambooWallObject, Model, MAZE_SCALE);
		groundObject.render(shader);

		// Slowly float the chest up once the celebration starts. smoothstep
		// eases the motion in and out so it doesn't snap at either end.
		float chestY = chestLocation.y;
		if (celebrating) {
			float s = clamp(celebrationTime / CHEST_RISE_DURATION, 0.0f, 1.0f);
			s = s * s * (3.0f - 2.0f * s); // smoothstep
			chestY += s * CHEST_RISE_HEIGHT;
		}

		Model->pushMatrix();
		Model->translate(vec3(chestLocation.x, chestY, chestLocation.z));
		Model->scale(vec3(0.003));
		Model->rotate(1.57f, vec3(0.0f, 1.0f, 0.0f));
		chestObject.render(shader, Model);
		Model->popMatrix();

		shader->unbind();

		// == THIRD-PERSON DUMMY ================================================
		renderDummy(frametime, Projection, View, Model);

		// == CELEBRATION PARTICLES =============================================
		// Only runs after the chest has finished floating up.
		if (particlesStarted) {
			// Additive, soft blending for a glowing burst. Don't write depth so
			// overlapping particles blend instead of occluding each other.
			glEnable(GL_BLEND);
			glBlendFunc(GL_SRC_ALPHA, GL_ONE);
			glEnable(GL_PROGRAM_POINT_SIZE);
			glDepthMask(GL_FALSE);

			particleShader->bind();
			// Particle positions are already in world space, so M is identity.
			glUniformMatrix4fv(particleShader->getUniform("P"), 1, GL_FALSE, value_ptr(Projection->topMatrix()));
			glUniformMatrix4fv(particleShader->getUniform("V"), 1, GL_FALSE, value_ptr(View->topMatrix()));
			glUniformMatrix4fv(particleShader->getUniform("M"), 1, GL_FALSE, value_ptr(Model->topMatrix()));

			chestParticles->setCamera(View->topMatrix());
			chestParticles->update();
			chestParticles->drawMe(particleShader);
			particleShader->unbind();

			glDepthMask(GL_TRUE);
			glDisable(GL_PROGRAM_POINT_SIZE);
			glDisable(GL_BLEND);
		}

		// == SKYBOX GLSL PROGRAM ================================================
		// -- Draw Skybox --------------------------------------------------------
		skyboxShader->bind();
		skybox->render(skyboxShader, Projection, View);
		skyboxShader->unbind();

		// Pop matrix stacks.
		Projection->popMatrix();
		View->popMatrix();
}

};

int main(int argc, char *argv[]) {
	// Where the resources are loaded from
	std::string resourceDir = "../resources";

	if (argc >= 2) {
		resourceDir = argv[1];
	}

	Application *application = new Application();

	// Your main will always include a similar set up to establish your window
	// and GL context, etc.

	WindowManager *windowManager = new WindowManager();
	windowManager->init(640, 480);
	windowManager->setEventCallbacks(application);
	application->windowManager = windowManager;

	// This is the code that will likely change program to program as you
	// may need to initialize or set up different data and state
	application->init(resourceDir);
	application->initObjects(resourceDir);
	application->initCamera();

	// Time since last frame
	auto lastTime = chrono::high_resolution_clock::now();

	// Loop until the user closes the window.
	while (!glfwWindowShouldClose(windowManager->getHandle())) {
		// Process Keyboard State
		application->processKeyboardState();

		// Save current time for next frame
		auto nextLastTime = chrono::high_resolution_clock::now();

		// Get time since last frame
		float deltaTime = chrono::duration_cast<std::chrono::microseconds>(
				chrono::high_resolution_clock::now() - lastTime).count();

		// Convert microseconds to seconds
		deltaTime *= 0.000001;

		// Reset lastTime so that we can calculate the deltaTime on the next frame
		lastTime = nextLastTime;

		// Render scene.
		application->render(deltaTime);

		// Swap front and back buffers.
		glfwSwapBuffers(windowManager->getHandle());

		// Poll for and process events.
		glfwPollEvents();
	}

	// Quit program.
	windowManager->shutdown();
	return 0;

}
