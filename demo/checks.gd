extends RefCounted

const Jobs = preload("res://addons/fastkit/fast_jobs.gd")
const Loader = preload("res://addons/fastkit/fast_load.gd")
var a := 0
var b := 0
var total := 0
var warmed := 0

func warm(_resource):
	warmed += 1

func run(tree: SceneTree) -> bool:
	var queue := Loader.new()
	var path := "res://palette.tres"
	if queue.request(path, warm) != OK or queue.request(path, warm) != OK or queue.release(path):
		return false
	if queue.pump(0) != 0 or queue.request("res://missing.xxx") != ERR_FILE_NOT_FOUND:
		return false
	for i in 90:
		queue.pump(2000, 1)
		if queue.pending() == 0:
			break
		await tree.process_frame
	if warmed != 1 or queue.failed(path) or not queue.resource(path) or not queue.release(path):
		return false
	var tasks := {"left": func(): a = 17, "right": func(): b = 25, "sum": func(): total = a+b}
	if Jobs.run(tasks, {"left":["sum"], "sum":["left"]}) != ERR_CYCLIC_LINK or a+b != 0:
		return false
	if Jobs.run(tasks, {"sum":["left","right"]}) != OK or total != 42:
		return false
	var ref_data := FastData.new()
	var packed := FastData.new()
	var p := PackedVector2Array()
	var v := PackedVector2Array()
	var t := PackedFloat32Array()
	for i in 4099:
		p.append(Vector2(i, i%15))
		v.append(Vector2(i%7 - 3, 4 - i%11))
		t.append(i/16.0)
	if packed.reset(p, v, t, PackedFloat32Array()):
		return false
	for data in [ref_data, packed]:
		if not data.reset(p, v, t, t):
			return false
	for i in 20:
		ref_data.advance(0.0125, false, false)
		if packed.advance(0.0125, true, true) != 5:
			return false
	if ref_data.positions() != packed.positions() or packed.equip(-1, 0):
		return false
	var generic := preload("res://addons/fastkit/fast_batch.gd").new()
	var texture := ImageTexture.create_from_image(Image.create(8,8,false,Image.FORMAT_RGBA8))
	var valid := generic.configure(QuadMesh.new(), texture, 2, Rect2(0,0,32,32))
	var rows := PackedFloat32Array()
	valid = valid and not generic.upload(rows)
	rows.resize(24)
	valid = valid and generic.upload(rows) and generic.multimesh.visible_instance_count == 2
	generic.free()
	if not valid:
		return false
	print("PASS FastJobs DAG, FastLoad queue, FastData ", packed.backend(), " 4099 rows")
	return true
