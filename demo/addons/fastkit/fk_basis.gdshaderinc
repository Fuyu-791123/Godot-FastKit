// Shared by dense walkers and variable-length CanvasItem draw lists.
highp vec4 fk_basis(highp float mode, highp vec4 turns, highp vec4 scales, highp float weight) {
	if (mode == 2.0) return turns;
	highp vec2 angles = turns.xy + turns.zw * weight;
	highp vec2 stretch = scales.xy + scales.zw * weight;
	highp float second = angles.x + angles.y;
	return vec4(cos(angles.x), sin(angles.x), -sin(second), cos(second)) * stretch.xxyy;
}
