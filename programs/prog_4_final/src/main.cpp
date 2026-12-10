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

// Celebration fly-around. Lower height = less top-down (more side-on) view;
// smaller radius scale = closer to the chest (zoomed in).
#define CHEST_ORBIT_HEIGHT 7.0f
#define CHEST_ORBIT_RADIUS 0.65f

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

		// Objects
		Ground groundObject;
		BambooWall bambooWallObject;
		shared_ptr<Skybox> skybox;
		MyObject chestObject;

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

		// Bezier animation
		Spline splinepath[2];
		vec3 birdEye = vec3(-6.0f, 0.0f, 5.0f);
		vec3 birdLookAt = vec3(0.0f, 0.0f, 0.0f);

		// Set once the player reaches the chest, so the celebration fly-around
		// only triggers a single time.
		bool celebrating = false;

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
						initCamera();          // fresh bezier path, reset to t = 0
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
		}


		void initCamera() {
			// Center of the fly-around, above the chest. Control points below are
			// offsets from this, scaled by CHEST_ORBIT_RADIUS, so the whole bezier
			// loop orbits the chest no matter where the chest sits in the maze.
			// Scaling every offset uniformly keeps the two segments' tangents
			// aligned, so the zoom level does not reintroduce choppiness.
			vec3 orbit = vec3(chestLocation.x, CHEST_ORBIT_HEIGHT, chestLocation.z);
			float r = CHEST_ORBIT_RADIUS;

			splinepath[0] = Spline(
					orbit + r * vec3(-8.0f, 0.0f, -8.0f),
					orbit + r * vec3(-4.0f, 0.0f,  8.0f),
					orbit + r * vec3( 2.0f, 0.0f, -8.0f),
					orbit + r * vec3( 8.0f, 0.0f,  8.0f),
					7.0f
					);

			// Path 1 picks up where path 0 ends. Its first control point mirrors
			// path 0's outgoing tangent (end + (end - prevControl)) so the camera
			// keeps the same speed and direction through the junction instead of
			// lurching. That tangent match is what smooths out the choppiness.
			splinepath[1] = Spline(
					orbit + r * vec3( 8.0f, 0.0f,  8.0f),
					orbit + r * vec3(14.0f, 0.0f, 24.0f),
					orbit + r * vec3(-5.0f, 0.0f, 12.0f),
					orbit + r * vec3(-8.0f, 0.0f, -8.0f),
					7.0f
					);

			birdEye = splinepath[0].getPosition();

			// Keep the camera pointed at the chest throughout the fly-around.
			birdLookAt = chestLocation;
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
						if (!splinepath[0].isDone()) {
							splinepath[0].update(frametime);
							birdEye = splinepath[0].getPosition();
						}
						else if (!splinepath[1].isDone()) {
							splinepath[1].update(frametime);
							birdEye = splinepath[1].getPosition();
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

		Model->pushMatrix();
		Model->translate(chestLocation);
		Model->scale(vec3(0.003));
		Model->rotate(1.57f, vec3(0.0f, 1.0f, 0.0f));
		chestObject.render(shader, Model);
		Model->popMatrix();

		shader->unbind();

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
