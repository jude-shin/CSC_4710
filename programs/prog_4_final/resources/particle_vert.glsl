#version 330 core

// Per-instance attributes, supplied by particleSys::drawMe.
layout(location = 0) in vec3 vertPos; // world-space particle position
layout(location = 1) in vec4 vertCol; // rgba, a fades as the particle dies

uniform mat4 P;
uniform mat4 V;
uniform mat4 M;

out vec4 partCol;

void main() {
	vec4 viewPos = V * M * vec4(vertPos, 1.0);
	gl_Position = P * viewPos;

	// Shrink points with distance so the burst keeps a consistent size.
	float dist = max(-viewPos.z, 0.1);
	gl_PointSize = clamp(90.0 / dist, 3.0, 64.0);

	partCol = vertCol;
}
