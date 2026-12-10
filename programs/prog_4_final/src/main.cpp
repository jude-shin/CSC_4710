#include <iostream>
#include <glad/glad.h>
#include <chrono>
#include <memory>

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

#define CHEST_TEX_1 "/chest/Box_low_Box2_Diffuse.png"
#define CHEST_TEX_2 "/chest/Box_low_Metal1_Diffuse.png"
#define CHEST_TEX_3 "/chest/Box_low_Box1_Diffuse.png"
#define CHEST_TEX_4 "/chest/Box_low_Box_Diffuse.png"
#define CHEST_TEX_5 "/chest/Box_low_Metal2_Diffuse.png"

// === MAGIC CONTROLS ==========================================================

// FPS sensitivity for wasd controls and mouse (for moving the camera)
#define WASD_FPS_SENSE 0.2f
#define FPS_COLLISION_RADIUS 0.03f
#define MOUSE_FPS_SENSE_PITCH 0.004f	// vertical
#define MOUSE_FPS_SENSE_YAW 0.002f		// horizontal
#define INVERTED_MOUSE_CONTROLS false 
#define PITCH_CLAMP_DEG 80.0f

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

// Game Dimensions
#define MAZE_H 20
#define MAZE_W 20
#define MAZE_SCALE 1.00
#define MAZE_SEED 100
#define BAMBOO_DENSITY 3

class Application : public EventCallbacks {
	public:
		WindowManager* windowManager = nullptr;

		shared_ptr<Program> shader;	// Texture shader program
		shared_ptr<Program> skyboxShader;
		shared_ptr<Program> particleShader;

		// Objects
		Ground groundObject;
		BambooWall bambooWallObject;
		shared_ptr<Skybox> skybox;
		MyObject chestObject;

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

		vec3 chestLocation = vec3(-MAZE_H+1.0f, -1.2f, -MAZE_W+1.0f);

		// FPS Camera State
		// vec3 camFpsPos = vec3(MAZE_H-1.0f, 0.0f, MAZE_W-1.0f);
		vec3 camFpsPos = vec3(chestLocation.x+3.0f, 0.0f, chestLocation.z); // TODO: this is just for the demo, replace this line of code with what is above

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

			// Clamp pitch to +- 80
			camFpsPitch = clamp(camFpsPitch, -PITCH_CLAMP_DEG, PITCH_CLAMP_DEG);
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

						View->lookAt(
								camFpsPos,
								camFpsPos + forward,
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
