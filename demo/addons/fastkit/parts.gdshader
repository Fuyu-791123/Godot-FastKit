shader_type canvas_item;
render_mode skip_vertex_transform;
#include "res://addons/fastkit/fk_basis.gdshaderinc"
uniform highp sampler2DArray tracks : filter_nearest, repeat_disable;
instance uniform highp vec3 pose_clock = vec3(0.0);

void vertex() {
	bool group = abs(INSTANCE_CUSTOM.y) >= 3.0;
	int slot = group ? int(UV.x) : int(VERTEX.x) >> 1;
	if (!group) VERTEX.x -= float(slot*2);
	highp vec3 clock = group ? vec3((INSTANCE_CUSTOM.x+INSTANCE_CUSTOM.w)/1024.0,INSTANCE_CUSTOM.y-2.0,INSTANCE_CUSTOM.z) : pose_clock;
	int layer=int(clock.z);
	// Negative count tags an insertion. UV.y stores the accessory layer + 1.
	// All other quads still address the same base tracks, in painter order.
	bool extra = group && INSTANCE_CUSTOM.y < 0.0 && UV.y >= 1.0;
	bool spare = group && !extra && slot>=int(clock.y);
	if (extra) {
		int insertion = int(-INSTANCE_CUSTOM.y)-3;
		if (slot==insertion) {
			slot=0;
			layer=int(UV.y)-1;
		} else if (slot>insertion) {
			slot-=1;
		}
	}
	if (spare) {
		VERTEX=vec2(0.0);
		slot=0;
	}
	highp vec4 basis = texelFetch(tracks, ivec3(0,slot,layer), 0);
	highp vec4 rect = texelFetch(tracks, ivec3(1,slot,layer), 0);
	highp vec4 motion = texelFetch(tracks, ivec3(2,slot,layer), 0);
	highp vec4 region = texelFetch(tracks, ivec3(5,slot,layer), 0);
	if (motion.z > 0.0 && clock.x > 0.0) {
		basis = fk_basis(motion.z,texelFetch(tracks,ivec3(3,slot,layer),0),texelFetch(tracks,ivec3(4,slot,layer),0),clock.x);
		rect.xy += motion.xy * clock.x;
	}
	vec2 pixel = VERTEX * rect.zw;
	UV = region.xy * region.zw + (rect.zw * region.zw) * VERTEX;
	vec2 x = (MODEL_MATRIX * vec4(basis.xy,0.0,0.0)).xy;
	vec2 y = (MODEL_MATRIX * vec4(basis.zw,0.0,0.0)).xy;
	VERTEX = x * pixel.x + y * pixel.y + (MODEL_MATRIX * vec4(rect.xy,0.0,1.0)).xy;
	if (spare) VERTEX=vec2(0.0);
}
