extends RefCounted

const Batch = preload("res://addons/fastkit/fast_batch.gd")
var batch := Batch.new()
var data := FastData.new()
var count := 0
var factor := 1.6

func setup(bank: RefCounted, size: int) -> bool:
	count = size
	var p := PackedVector2Array()
	var v := PackedVector2Array()
	var phases := PackedFloat32Array()
	var rates := PackedFloat32Array()
	var columns := 16 if count == 192 else 64
	factor = 1.6 if count == 192 else 0.48
	for i in count:
		var x := i%columns
		var y := floori(float(i)/columns)
		p.append(Vector2(45 + x*58, 80 + y*38) if count == 192 else Vector2(10 + x*14.9, 60 + y*15))
		v.append(Vector2.ZERO)
		phases.append(i*0.52)
		rates.append(4.0 + i%7*0.25)
	return data.reset(p, v, phases, rates) and batch.bind_animation(bank, 0, 1, count, Rect2(-32,-32,1024,604), Vector2i(1,2))

func draw(seconds: float) -> bool:
	return batch.sample(data, seconds, factor)

func equip(active: bool):
	for i in count:
		data.equip(i, i%4 if active and i%3 != 0 else -1)
