# FastKit 0.2 · contracts and validation

All APIs are experimental. Scripts live under [demo/addons/fastkit](demo/addons/fastkit). FastJobs, FastLoad, FastBench and the generic FastBatch path work as standalone scripts. FastData and animation use the same GDExtension binary. No gameplay rules, models or private project data are required.

## FastData and native execution

[FastData](native/fast_data.cpp) owns six contiguous float columns and a per-row accessory index. The row index is stable until reset. Call from a single owner on the main thread. Never mutate the same object concurrently.

~~~gdscript
var data = FastData.new()
var p = PackedVector2Array([Vector2(60, 80)])
var v = PackedVector2Array([Vector2(3, 0)])
var phases = PackedFloat32Array([0.5])
var rates = PackedFloat32Array([2.0])
if data.reset(p, v, phases, rates):
    data.advance(0.016, true, true)
    print(data.positions())
~~~

The last two advance arguments request worker blocks and SIMD respectively. The call joins before return and reports the number of blocks (one for the serial path). Native workers integrate disjoint ranges of 1024 rows with SSE2, NEON or portable code and scalar tails. Backend selection is compile-time. This is a small data-oriented motion kernel, not an ECS runtime or compiler. The sample checks exact equality on 4099 rows over 20 updates. The animation benchmark measures sampling and submission, not this integration kernel.

## FastJobs

[run(tasks, dependencies)](demo/addons/fastkit/fast_jobs.gd) accepts a dictionary of zero-argument callables and an optional dictionary of prerequisite arrays. Call on the main thread. The graph is validated before scheduling. Independent jobs within a wave use WorkerThreadPool. Each wave finishes before the next starts. The return code describes scheduling, not application-specific work inside a callback. Use separate output buffers. Do not access nodes or call blocking pool APIs from workers. See [the two producers and one consumer](demo/checks.gd).

## FastBatch and FastAnimation

[FastBatch](demo/addons/fastkit/fast_batch.gd) is a MultiMeshInstance2D. Use configure(mesh, sheet, count, bounds) with a 2D mesh, texture and conservative local-space bounds. Then upload exactly count × 12 floats. Each row stores two affine rows [xx, yx, 0, tx, xy, yy, 0, ty] followed by four custom components. Preserve painter order. Split draws at incompatible materials, sheets, depth changes or other intervening content. The supplied demo hides a whole layer when switching renderers.

For animation, use [the swarm example](demo/swarm.gd). Prepare the bank once as in [Paper Wings](demo/main.gd). Bind an immutable frame pair using bind_animation. Pass a second frame pair as Vector2i for the optional one-part accessory. Both transitions must share a page and texture, with matching clocks. Invalid bindings return false. Keep the bank alive and unchanged. The batch retains it while bound.

Call data.equip(row, slot) with a zero-based insertion point from 0 through the base part count, or -1 to remove it. Every instance can insert the same accessory at a different slot. The shader remaps only subsequent indices. It preserves authored draw order and samples a shared base track at each instance's own time. No automatic matching of unrelated assets is performed. For more complex stacks use the node path or prepare explicit variants.

The provided sample helper uses (1 + sin(time × rate + phase)) / 2 with radians, a uniform scale and independent translations. Custom players can call upload directly. The four animation values are floor(weight × 1024), base part count + 2 (or negative insertion index minus 3), transition layer and fractional remainder. Dense submission writes a full 48-byte row per actor per update. It does not yet merge dirty ranges. One 2048-instance update submits 98304 bytes of instance data. This is distinct from the persistent pose texture.

## FastLoad

[FastLoad runtime](demo/addons/fastkit/fast_load.gd) wraps ResourceLoader on the main thread. Queue request(path, optional_warm_callback) once per path. The first callback wins. Call pump(1000, 4) each frame to poll for up to 1000 microseconds or four completed items. An individual callback may take longer. Check pending(), failed(path) and resource(path). release(path) drops this queue's reference once complete. It does not cancel in-flight work or evict resources held elsewhere. The [standalone FastLoad tools](fastload/README.md) and engine patches remain optional.

## FastBench

Use [verify.py](verify.py) on a machine with a graphics context. Run python verify.py --logs smoke.log bench.log to validate existing logs. The benchmark runs five paths in forward and reverse order, 12 warmup and 120 measured frames per pass, 240 samples per path. It uses a fixed timeline without frame capture during timing. First observed samples are reported separately and are not cold process launches.

The CPU section ends at submission. Frame time ends after frame_post_draw. GPU duration is the engine viewport monitor and may lag. Static memory is process-wide Godot static memory, not peak RSS or GPU memory. The renderer and inactive sample objects coexist. The report includes nearest-rank percentiles, maximum, number of frames over 16.67 ms and changes in means (negative indicates a reduction). Compare only the 192-actor paths directly. The 2048 case is a separate coverage test with a different scale and layout.

The Windows run uses Godot 4.7.2 x64, OpenGL Compatibility, a 960×540 viewport and disabled vsync for the benchmark. All paths can already draw this simple atlas in one call. Expect different results on other devices. See the release JSON for one measured run. Android ARM64 and ARM32 libraries were built with NDK 29.0.14206865 using the same bindings and build profile, substituting platform=android arch=arm64 or arch=arm32 for the Windows platform, architecture and MinGW flags. They have not been run on a device.
