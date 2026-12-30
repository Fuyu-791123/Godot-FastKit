extends RefCounted
## Invoke run() on the main thread. Jobs must be worker-safe, no scene mutation.
## Edges are completion barriers. Reject invalid graphs before starting any work.
static func run(tasks: Dictionary, dependencies: Dictionary = {}) -> Error:
	for key in dependencies:
		if not tasks.has(key) or not dependencies[key] is Array:
			return ERR_INVALID_PARAMETER
	for key in tasks:
		if not tasks[key] is Callable or not tasks[key].is_valid():
			return ERR_INVALID_PARAMETER
		for dep in dependencies.get(key, []):
			if not tasks.has(dep):
				return ERR_DOES_NOT_EXIST
	var waves := []
	var done := {}
	while done.size() < tasks.size():
		var ready := []
		for key in tasks:
			if done.has(key):
				continue
			var blocked := false
			for dep in dependencies.get(key, []):
				if not done.has(dep):
					blocked = true
					break
			if not blocked:
				ready.append(key)
		if ready.is_empty():
			return ERR_CYCLIC_LINK
		waves.append(ready)
		for key in ready:
			done[key] = true
	for wave in waves:
		var running := []
		var error := OK
		for key in wave:
			var id := WorkerThreadPool.add_task(tasks[key], false, str(key))
			if id < 0:
				error = ERR_CANT_CREATE
				break
			running.append(id)
		for id in running:
			var status := WorkerThreadPool.wait_for_task_completion(id)
			if status != OK:
				error = status
		if error != OK:
			return error
	return OK
