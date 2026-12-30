extends RefCounted
## Values are milliseconds. The engine's rendering monitors may lag a frame.
var _samples := {}
var _budget := 1000.0 / 60.0
var _slow := 0

func record(frame_ms: float, cpu_ms: float, gpu_ms: float, draws: int, memory_bytes: int):
	var row := {"frame_ms":frame_ms, "cpu_ms":cpu_ms, "gpu_ms":gpu_ms, "draws":draws, "static_bytes":memory_bytes}
	for key in row:
		if row[key] < 0:
			continue
		if not _samples.has(key):
			_samples[key] = []
		_samples[key].append(row[key])
	if frame_ms > _budget:
		_slow += 1

func capture(start_us: int, ready_us: int, viewport: Viewport):
	var end := Time.get_ticks_usec()
	record((end-start_us)/1000.0, (ready_us-start_us)/1000.0,
		RenderingServer.viewport_get_measured_render_time_gpu(viewport.get_viewport_rid()),
		RenderingServer.get_rendering_info(RenderingServer.RENDERING_INFO_TOTAL_DRAW_CALLS_IN_FRAME),
		OS.get_static_memory_usage())

func report() -> Dictionary:
	var result := {"over_60hz_budget":_slow}
	for key in _samples:
		var values: Array = _samples[key].duplicate()
		values.sort()
		var count := values.size()
		result[key] = {"count":count, "mean":float(values.reduce(func(a,b):return a+b,0.0))/count,
			"p50":values[ceili(count*0.50)-1], "p95":values[ceili(count*0.95)-1],
			"p99":values[ceili(count*0.99)-1], "max":values.back()}
	return result

static func compare(before: Dictionary, after: Dictionary) -> Dictionary:
	var result := {}
	for key in before:
		if before[key] is Dictionary and after.has(key) and before[key].mean > 0:
			result[key] = 100.0 * (after[key].mean / before[key].mean - 1.0)
	return result
