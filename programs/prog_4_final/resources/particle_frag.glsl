#version 330 core

in vec4 partCol;

out vec4 color;

void main() {
	// Build a soft round sprite from the point's local coordinates instead of
	// sampling a texture, so no image asset is needed.
	vec2 fromCenter = gl_PointCoord - vec2(0.5);
	float r = length(fromCenter);
	if (r > 0.5) {
		discard;
	}

	// Fade from solid center to transparent edge, then apply the particle's
	// own dying alpha on top.
	float edge = smoothstep(0.5, 0.0, r);
	color = vec4(partCol.rgb, partCol.a * edge);
}
