extends Node2D
## Leaf node. Its local transform and playback sample belong to this instance.
var _canvas = FastKitCanvas.new()

func sample(bank: RefCounted, first: int, last: int, weight: float, gpu := true) -> bool:
	_canvas.cpu_feedback(not gpu)
	return _canvas.display(bank, get_canvas_item(), first, last, weight, weight)

func _exit_tree():
	_canvas.clear()
