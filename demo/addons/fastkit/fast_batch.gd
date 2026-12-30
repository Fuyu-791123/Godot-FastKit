extends MultiMeshInstance2D
## One ordered draw segment. Caller supplies conservative local-space bounds.
## Independent of FastData and the animation extension.
var _owner: RefCounted
var _layout := {}
var _count := 0

func configure(mesh: Mesh, sheet: Texture2D, count: int, bounds: Rect2) -> bool:
	if mesh == null or sheet == null or count <= 0 or not bounds.has_area():
		return false
	RenderingServer.canvas_item_set_material(get_canvas_item(), RID())
	_layout = {}
	_owner = null
	_count = count
	texture = sheet
	var mm := MultiMesh.new()
	mm.transform_format = MultiMesh.TRANSFORM_2D
	mm.use_custom_data = true
	mm.mesh = mesh
	mm.instance_count = count
	mm.visible_instance_count = 0
	mm.custom_aabb = AABB(Vector3(bounds.position.x, bounds.position.y, -1), Vector3(bounds.size.x, bounds.size.y, 2))
	multimesh = mm
	return true

func upload(rows: PackedFloat32Array) -> bool:
	if not _count or rows.size() != 12 * _count:
		return false
	multimesh.buffer = rows
	multimesh.visible_instance_count = _count
	return true

func bind_animation(bank: RefCounted, first: int, last: int, count: int, bounds: Rect2, accessory := Vector2i(-1, -1)) -> bool:
	var layout: Dictionary = bank.describe(first, last)
	if layout.is_empty():
		return false
	layout.extra = accessory.x >= 0
	var overlay := 0
	if layout.extra:
		var other: Dictionary = bank.describe(accessory.x, accessory.y)
		if other.is_empty() or other.material != layout.material or other.texture != layout.texture or other.slots != 1:
			return false
		overlay = other.layer + 1
	var vertices := PackedVector2Array()
	var uv := PackedVector2Array()
	var indices := PackedInt32Array()
	for slot in range(layout.slots + int(layout.extra)):
		for point in [Vector2.ZERO, Vector2.DOWN, Vector2.ONE, Vector2.RIGHT]:
			vertices.append(point)
			uv.append(Vector2(slot, overlay))
		for j in [0,1,2,0,2,3]:
			indices.append(slot*4+j)
	var arrays := []
	arrays.resize(Mesh.ARRAY_MAX)
	arrays[Mesh.ARRAY_VERTEX] = vertices
	arrays[Mesh.ARRAY_TEX_UV] = uv
	arrays[Mesh.ARRAY_INDEX] = indices
	var mesh := ArrayMesh.new()
	mesh.add_surface_from_arrays(Mesh.PRIMITIVE_TRIANGLES, arrays)
	if not configure(mesh, layout.texture, count, bounds):
		return false
	_owner = bank
	_layout = layout
	RenderingServer.canvas_item_set_material(get_canvas_item(), layout.material)
	return true

func sample(columns: RefCounted, seconds: float, scale_factor := 1.0) -> bool:
	if _layout.is_empty():
		return false
	return upload(columns.buffer(seconds, scale_factor, _layout.slots, _layout.layer, _layout.extra))
