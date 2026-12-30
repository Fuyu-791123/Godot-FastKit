extends RefCounted
## Use separate instances for different layers. Call submit after all samples.
const Actor = preload("res://addons/fastkit/actor.gd")
const ShaderParts = preload("res://addons/fastkit/parts.gdshader")
var _manager = FastKitCanvas.new()

static func create_bank() -> RefCounted:
	var bank = FastKitCanvas.new()
	bank.enable_gpu(ShaderParts.get_rid())
	return bank

func submit(layer: Node2D, enabled := true) -> int:
	var actors := []
	if enabled:
		for child in layer.get_children():
			if child is Actor:
				actors.append(child)
	return _manager.order(layer, actors)

func clear():
	_manager.clear()
