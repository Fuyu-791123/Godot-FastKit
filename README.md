# Godot FastKit

[中文](README.zh-CN.md) · [Prebuilt kit](https://github.com/Fuyu-791123/Godot-FastKit/releases/tag/v0.2.0) · [FastLoad](fastload/README.md)

An experimental Godot 4.7.2 performance toolkit. [Six modules, API contracts and measurements](MODULES.md). The data layout, native SIMD kernels and worker barriers draw on data-oriented design. No Unity installation or modified engine is required.

* **Paper Wings** demonstrates a layered 2D animation runtime in C++ and Godot shaders. Press **Space** to cycle through 192 independently timed actors on CPU, GPU, ordered batches or a dense table, then 2048 instances in one table. Press **E** in the last mode to toggle accessories. The atlas is generated at startup.
* **FastLoad** maps script dependencies with Python. It also includes benchmarks and optional engine patches. The animation demo runs on the stock engine.

## Try it on Windows

Download the FastKit-v0.2.0-prebuilt.zip from [v0.2.0](https://github.com/Fuyu-791123/Godot-FastKit/releases/tag/v0.2.0), extract it, import **demo/project.godot** in Godot 4.7.2 and press F5. The GitHub source archives require a native build. To use the runtime in another project copy the entire compiled **demo/addons/fastkit** directory to **res://addons/fastkit**. Keep the shader include paths intact.

## Inspect the demo with FastLoad

Run from the repository root with Python 3.10+.

~~~sh
python fastload/tools/analyze_dependencies.py demo res://main.gd --out graph.json
cd fastload
python -m unittest discover -s tests
~~~

The graph covers GDScript dependencies. It does not measure texture decode, native library loading or time to interaction. The bundled [upstream snapshot](https://github.com/Fuyu-791123/Godot-FastLoad/tree/110f52f1982532b634d62c798efd2c3f9fc9956f) is pinned, so cloning requires no submodule setup. Run patch tools from fastload/ and follow [its instructions](fastload/README.md) on a separate engine checkout.

## Build the extension

Start in the FastKit root with Python, SCons 4, Git and MinGW-w64 on PATH. Use a separate godot-cpp checkout next to this folder, or set GODOT_CPP_DIR to its absolute path. The pinned bindings contain multiple API versions. Build for 4.7, single precision.

~~~sh
git clone https://github.com/godotengine/godot-cpp.git ../godot-cpp
git -C ../godot-cpp checkout 7d69bf214ce5f4bd2a75ce9047f606bdd536e679
cd native
scons -j4 platform=windows use_mingw=yes arch=x86_64 target=template_release api_version=4.7 build_profile=profile.json
cd ..
godot --headless --path demo --import
godot --path demo --audio-driver Dummy -- --smoke
~~~

The second command using Godot needs a real graphics context. Look for **PASS Paper Wings** and exit code 0. It compares images at a fixed time, checks the expected renderer and instance count, then exercises hiding, removal and rejoining. The RGB tolerance is 0.04 per channel with at most 100 outliers at 960×540. The first frame is the CPU reference. The comparison excludes the HUD.

## Runtime contract

See [the complete example](demo/main.gd). The high-level helper is [animation.gd](demo/addons/fastkit/animation.gd).

~~~gdscript
const Kit = preload("res://addons/fastkit/animation.gd")
var renderer = Kit.new()
var bank = Kit.create_bank()

func prepare(texture: Texture2D, layer: Node2D):
    var a = Transform2D.IDENTITY
    var b = Transform2D(0.5, Vector2(12, 0))
    var parts = [[texture, Rect2(Vector2.ZERO, texture.get_size()), a]]
    if not bank.prepare(0, 1, parts, [[0, a, b]]):
        return
    var actor = Kit.Actor.new()
    layer.add_child(actor)
    actor.sample(bank, 0, 1, 0.35, true)
    renderer.submit(layer)
~~~

* Prepare each frame pair once. Parts are ordered [texture, pixel region, local transform]. Each tween is [slot, exact start transform, end transform]. Unlisted slots hold their pose. Keep regions inside a plain texture or atlas sheet. Use a new bank for another skin or visibility layout. Each bank accepts 128 unique pairs, up to 256 parts per frame and frame indices 0–65535.
* Sample all instances with weights in [0, 1] before submitting once per layer per frame on the main thread. Use one manager per layer. Pass false to sample for CPU transforms, or false to submit to restore individual draws. Call renderer.clear() on shutdown. The caller owns playback and events.
* Use plain leaf actors with default materials, filtering, visibility layers and no custom clipping. Adjacent compatible runs of three or more share a MultiMesh by depth, pose page and texture. Other siblings break runs. Avoid Y sorting and changing the hierarchy between submit and draw.
* The per-node GPU path uses RGBA32F texture arrays and instance uniforms, even for actors later grouped. On our Windows Compatibility setup, 512 GPU actors exceeded the default instance uniform budget. Start with 192 or fewer and check the other shaders in your scene. Use the dense table to avoid allocating per-actor uniforms, or CPU sampling if necessary. The demo's simple single-atlas CPU draws can already batch into one draw. Group membership alone does not imply fewer calls or faster frames.
* Tested on Windows x64 with Godot 4.7.2 Compatibility. Linux is unverified. Android ARM64 and ARM32 libraries are cross-compiled only. Android runtime behavior is unverified. Experimental APIs may change.

## Run all checks

After building, run `python verify.py --godot /path/to/godot` from the repository root with a graphical display. This imports the demo, runs FastLoad tests, exercises the job graph, checks SIMD parity and captures a paired benchmark in fastkit-report.json. To just print the benchmark use `godot --path demo --disable-vsync -- --bench`.

## License

MIT. See [LICENSE](LICENSE), [godot-cpp notice](GODOT-CPP-LICENSE.md) and [FastLoad's Godot notice](fastload/GODOT-LICENSE.txt). The prebuilt package includes the native extension, not the Godot editor.
