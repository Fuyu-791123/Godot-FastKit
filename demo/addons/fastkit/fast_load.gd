extends RefCounted
## Main-thread queue. Requests are coalesced until release(). Warm callbacks
## run once per path. Budgets are soft because callbacks cannot be preempted.
var _queue: Array[String] = []
var _warm := {}
var _ready := {}
var _errors := {}

func request(path: String, warm := Callable()) -> Error:
	if _ready.has(path) or _warm.has(path):
		return OK
	if not ResourceLoader.exists(path):
		return ERR_FILE_NOT_FOUND
	var status := ResourceLoader.load_threaded_request(path)
	if status == OK:
		_queue.append(path)
		_warm[path] = warm
		_errors.erase(path)
	return status

func pump(budget_us := 1000, max_items := 4) -> int:
	var until := Time.get_ticks_usec() + budget_us
	var completed := 0
	for i in _queue.size():
		if completed >= max_items or Time.get_ticks_usec() >= until:
			break
		var path: String = _queue.pop_front()
		var status := ResourceLoader.load_threaded_get_status(path)
		if status == ResourceLoader.THREAD_LOAD_IN_PROGRESS:
			_queue.append(path)
			continue
		var callback: Callable = _warm[path]
		_warm.erase(path)
		var resource: Resource
		if status == ResourceLoader.THREAD_LOAD_LOADED or status == ResourceLoader.THREAD_LOAD_FAILED:
			resource = ResourceLoader.load_threaded_get(path)
		if resource:
			_ready[path] = resource
			if callback.is_valid():
				callback.call(resource)
		else:
			_errors[path] = status
		completed += 1
	return completed

func pending() -> int:
	return _queue.size()

func resource(path: String) -> Resource:
	return _ready.get(path)

func failed(path: String) -> bool:
	return _errors.has(path)

func release(path: String) -> bool:
	if _warm.has(path):
		return false
	_errors.erase(path)
	return _ready.erase(path)
