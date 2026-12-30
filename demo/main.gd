extends Node2D

const Kit = preload("res://addons/fastkit/animation.gd")
const MODES = ["CPU", "GPU", "GPU + ordered batches"]
var renderer = Kit.new()
var bank = Kit.create_bank()
var layer := Node2D.new()
var label := Label.new()
var elapsed := 0.0
var mode := 2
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
	return bank.prepare(0, 1, parts, pairs)

func _ready():
	add_child(layer)
	add_child(label)
	label.position = Vector2(24, 16)
	if not make_bank():
		push_error("Cannot prepare frame pair")
		get_tree().quit(1)
		return
	for i in 192:
		var actor = Kit.Actor.new()
		actor.position = Vector2(45 + (i%16)*58, 80 + floorf(i/16.0)*38)
		actor.scale = Vector2(1.6, 1.6)
		layer.add_child(actor)
	if "--smoke" in OS.get_cmdline_user_args():
		set_process(false)
		label.hide()
		await verify()

func draw_sample(time: float) -> bool:
	for actor in layer.get_children():
		var i := actor.get_index()
		var t := 0.5 + 0.5*sin(time*(4.0 + i%7*0.25) + i*0.52)
		if not actor.sample(bank, 0, 1, t, mode != 0):
			return false
	grouped = renderer.submit(layer, mode == 2)
	return true

func _process(delta):
	elapsed += delta
	if not draw_sample(elapsed):
		push_error("Sampling failed")
		set_process(false)
	label.text = "PAPER WINGS     /     192     /     %s     /     %d grouped     /     %d FPS     /     %d draws     /     Space" % [MODES[mode], grouped, Engine.get_frames_per_second(), RenderingServer.get_rendering_info(RenderingServer.RENDERING_INFO_TOTAL_DRAW_CALLS_IN_FRAME)]

func _unhandled_key_input(event):
	if event.is_action_pressed("ui_accept"):
		mode = (mode + 1) % 3

func verify():
	var reference: Image
	for path in [0, 1, 2, 0]:
		mode = path
		if not draw_sample(0.37) or grouped != (192 if path == 2 else 0) or layer.get_child(0)._canvas.on_gpu() != (path != 0):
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

func _exit_tree():
	renderer.clear()
