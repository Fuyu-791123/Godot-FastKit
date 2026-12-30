extends Node2D

const Kit = preload("res://addons/fastkit/animation.gd")
const Swarm = preload("res://swarm.gd")
const Bench = preload("res://addons/fastkit/fast_bench.gd")
var dense := Swarm.new()
var large := Swarm.new()
var dressed := false
var show_extra := true
const MODES = ["CPU", "GPU", "GPU + ordered batches", "Table", "Table 2048"]
var renderer = Kit.new()
var bank = Kit.create_bank()
var layer := Node2D.new()
var label := Label.new()
var elapsed := 0.0
var mode := 3
var grouped := 0

func make_bank() -> bool:
	# Three diamonds cut from a single procedurally generated atlas.
	var image := Image.create(72, 24, false, Image.FORMAT_RGBA8)
	for k in 3:
		for y in range(1, 23):
			for x in range(1, 23):
				if absf(x - 11.5) + absf(y - 11.5) < 11:
					var color: Color = [Color("47e3c4"), Color("609afd"), Color("ffd695")][k]
					image.set_pixel(24*k+x, y, color if y < 12 else color.darkened(0.21))
	var atlas := ImageTexture.create_from_image(image)
	var parts := []
	var pairs := []
	for i in 3:
		var side := float(i*2-1) if i < 2 else 0.0
		var start := Transform2D(side*0.22, Vector2(0.89, 0.56), 0.0, Vector2(side*8, 0))
		var end := Transform2D(side*0.85, Vector2(0.54, 0.38), side*0.13, Vector2(side*5, -5))
		if i == 2:
			start = Transform2D(0.0, Vector2(0.29, 0.63), 0.0, Vector2.ZERO)
			end = start
		start = start.translated_local(Vector2(-12,-12))
		end = end.translated_local(Vector2(-12,-12))
		parts.append([atlas, Rect2(i*24, 0, 24, 24), start])
		pairs.append([i, start, end])
	var hat := [atlas, Rect2(0,0,24,24), Transform2D(0.4, Vector2(0.57,0.38), 0.0, Vector2(-4,-9))]
	if not bank.prepare(0, 1, parts, pairs) or not bank.prepare(1, 2, [hat], []):
		return false
	# Full copies are references for the regression test only.
	if "--smoke" in OS.get_cmdline_user_args():
		for slot in 4:
			var full := parts.duplicate()
			full.insert(slot, hat)
			var shifted := pairs.duplicate(true)
			for pair in shifted:
				if pair[0] >= slot:
					pair[0] += 1
			if not bank.prepare(10+slot, 11+slot, full, shifted):
				return false
	return true

func _ready():
	add_child(layer)
	add_child(label)
	label.position = Vector2(24, 16)
	if not make_bank():
		push_error("Cannot prepare frame pair")
		get_tree().quit(1)
		return
	if not dense.setup(bank, 192) or not large.setup(bank, 2048):
		push_error("Cannot bind dense table")
		get_tree().quit(1)
		return
	for swarm in [dense, large]:
		add_child(swarm.batch)
		swarm.batch.hide()
	large.equip(true)
	for i in 192:
		var actor = Kit.Actor.new()
		actor.position = Vector2(45 + (i%16)*58, 80 + floorf(i/16.0)*38)
		actor.scale = Vector2(1.6, 1.6)
		layer.add_child(actor)
	if "--smoke" in OS.get_cmdline_user_args():
		set_process(false)
		label.hide()
		if not await preload("res://checks.gd").new().run(get_tree()):
			push_error("Module checks failed")
			get_tree().quit(1)
			return
		await verify()
	elif "--bench" in OS.get_cmdline_user_args():
		set_process(false)
		label.hide()
		await benchmark()

func draw_sample(time: float) -> bool:
	layer.visible = mode < 3
	dense.batch.visible = mode == 3
	large.batch.visible = mode == 4
	if mode >= 3:
		var swarm = dense if mode == 3 else large
		grouped = swarm.count
		return swarm.draw(time)
	for actor in layer.get_children():
		var i := actor.get_index()
		var t := 0.5 + 0.5*sin(time*(4.0 + i%7*0.25) + i*0.52)
		var first := 10 + i%4 if dressed and i%3 != 0 else 0
		if not actor.sample(bank, first, first+1, t, mode != 0):
			return false
	grouped = renderer.submit(layer, mode == 2)
	return true

func _process(delta):
	elapsed += delta
	if not draw_sample(elapsed):
		push_error("Sampling failed")
		set_process(false)
	label.text = "PAPER WINGS     /     %s     /     %d grouped     /     %d FPS     /     %d draws     /     Space" % [MODES[mode], grouped, Engine.get_frames_per_second(), RenderingServer.get_rendering_info(RenderingServer.RENDERING_INFO_TOTAL_DRAW_CALLS_IN_FRAME)]

func _unhandled_key_input(event):
	if event.pressed and not event.echo and event.keycode == KEY_E:
		show_extra = not show_extra
		large.equip(show_extra)
	if event.is_action_pressed("ui_accept"):
		mode = (mode + 1) % 3

func verify():
	var reference: Image
	for path in [0, 1, 2, 3, 0, 3, 0]:
		if path == 0 and reference and not dressed:
			dressed = true
			dense.equip(true)
			reference = null
		mode = path
		if not draw_sample(0.37) or grouped != (192 if path in [2,3] else 0) or (path < 3 and layer.get_child(0)._canvas.on_gpu() != (path != 0)):
			push_error("Unexpected render path %d / grouped %d" % [path, grouped])
			get_tree().quit(1)
			return
		await RenderingServer.frame_post_draw
		var frame := get_viewport().get_texture().get_image()
		var lit := 0
		var errors := 0
		for y in frame.get_height():
			for x in frame.get_width():
				var c := frame.get_pixel(x, y)
				if c.g > 0.45:
					lit += 1
				if reference:
					var d := c - reference.get_pixel(x, y)
					if maxf(absf(d.r), maxf(absf(d.g), absf(d.b))) > 0.04:
						errors += 1
		print("Draw calls ", RenderingServer.get_rendering_info(RenderingServer.RENDERING_INFO_TOTAL_DRAW_CALLS_IN_FRAME), " mode ", path, " grouped ", grouped, " bright pixels ", lit, " outliers ", errors)
		if lit < 20000 or errors > 100:
			push_error("Visual regression")
			get_tree().quit(1)
			return
		if not reference:
			reference = frame
	mode = 4
	if not draw_sample(0.45):
		get_tree().quit(1)
		return
	await RenderingServer.frame_post_draw
	var pixels := get_viewport().get_texture().get_image()
	var lit_cells := 0
	for i in 2048:
		var center := Vector2i(roundi(10 + (i%64)*14.9), 60 + floori(i/64.0)*15)
		if pixels.get_pixelv(center).g > 0.2:
			lit_cells += 1
	print("Large table lit cells ", lit_cells)
	if lit_cells != 2048:
		get_tree().quit(1)
		return
	dressed = false
	dense.equip(false)
	mode = 2
	layer.get_child(64).visible = false
	if not draw_sample(0.6) or grouped != 191:
		push_error("Hidden actor must leave the batch")
		get_tree().quit(1)
		return
	await RenderingServer.frame_post_draw
	layer.get_child(64).visible = true
	layer.get_child(5).queue_free()
	await get_tree().process_frame
	await get_tree().process_frame
	if not draw_sample(0.9) or grouped != 191:
		push_error("Removal and rejoin failed")
		get_tree().quit(1)
		return
	print("PASS Paper Wings")
	get_tree().quit()

func benchmark():
	var vp := get_viewport()
	RenderingServer.viewport_set_measure_render_time(vp.get_viewport_rid(), true)
	var reports := {}
	var runs := [Bench.new(), Bench.new(), Bench.new(), Bench.new(), Bench.new()]
	var first := {}
	for path in [0,1,2,3,4,4,3,2,1,0]:
		mode = path
		var bench = runs[path]
		for i in 132:
			var start := Time.get_ticks_usec()
			if not draw_sample(i/60.0):
				get_tree().quit(1)
				return
			var ready := Time.get_ticks_usec()
			await RenderingServer.frame_post_draw
			if i == 0 and not first.has(MODES[path]):
				first[MODES[path]] = (Time.get_ticks_usec()-start)/1000.0
			if i>=12:
				bench.capture(start, ready, vp)
	for path in runs.size():
		reports[MODES[path]] = runs[path].report()
	reports["first_sample_ms"] = first
	reports["table_vs_cpu_percent"] = Bench.compare(reports[MODES[0]], reports[MODES[3]])
	print("BENCH ", JSON.stringify(reports))
	get_tree().quit()

func _exit_tree():
	renderer.clear()
