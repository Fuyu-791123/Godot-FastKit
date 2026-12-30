# Godot FastKit

[English](README.md) · [下载预编译包](https://github.com/Fuyu-791123/Godot-FastKit/releases/tag/v0.2.0)

这是给 Godot 4.7.2 用的实验性工具集。动画库和 FastLoad 可以分别使用。

## 先看动画

下载发布页的 FastKit-v0.2.0-prebuilt.zip，解压后用 Godot 导入 **demo/project.godot**，按 F5。按空格依次切换 192 只小虫的 CPU 插值、GPU 插值、GPU 有序合批、密集实例表和 2048 只小虫的密集实例表。最后一档按 E 切换附件。图集在运行时生成。源码包需要先按[编译步骤](README.md#build-the-extension)构建扩展。

把编译好的 demo/addons/fastkit 复制到项目的 res://addons/fastkit 即可使用。每个资源先准备帧对和部件，再独立采样每个角色，最后每层提交一次。示例见 [main.gd](demo/main.gd)，详细限制和数据格式见[接口说明](README.md#runtime-contract)。

- 动画库共享不可变帧对、姿势页和材质。深度、顺序、图集、姿势页相容时合并绘制。播放时间、动作切换与事件由调用方管理。
- 每库最多 128 个帧对，每帧最多 256 个部件。不同换装和显隐布局使用独立库。请使用默认材质及无子节点的角色。
- 逐节点 GPU 路径下，Windows 兼容渲染器的默认实例参数缓冲区在本机跑 512 个 GPU 角色时超限。合批仍会占用单体参数。其他着色器也会消耗预算，密集实例表无需逐角色分配着色器参数，也可以改用 CPU 采样。
- 示例只用一张图集，普通路径本身就可能只需一次绘制。合批人数和实际节省的绘制次数应分开观察。
- 目前验证了 Windows x64。图形回归测试需真实图形环境，运行方式见英文说明。Android ARM64 和 ARM32 只编译了扩展库，未做真机验证。Linux 未验证。

## 六个模块

|模块|当前可用的能力|
|---|---|
|FastData|按列存储位置、速度和独立动画参数。C++ 按块更新，支持 SSE2、NEON 和标量路径|
|FastJobs|基于 Godot 工作线程池，按依赖分组，提前拒绝循环依赖|
|FastBatch|可独立使用的 MultiMesh 缓冲提交，或绑定同一图集的动画帧对|
|FastAnimation|每实例独立采样，共享身体轨道，在不同槽位插入单个可选附件|
|FastLoad|Python 依赖分析、引擎可选补丁、运行时异步请求去重和有预算的主线程预热|
|FastBench|同场景正反序测量 CPU、GPU、帧耗时、长帧、绘制调用与静态内存，输出 JSON|

在仓库根目录运行 `python verify.py --godot 你的Godot可执行文件路径`，需要图形环境。结果写入 fastkit-report.json。详见[模块接口及实验边界](MODULES.md)。密集示例是程序生成的动画微基准，不能预测完整游戏帧率。模块借鉴数据导向、并行任务与原生向量计算的思路，未引入 Unity 运行时或编译器。

## 再看加载依赖

从仓库根目录执行以下命令，使用 Python 3.10 或更新版本。

~~~sh
python fastload/tools/analyze_dependencies.py demo res://main.gd --out graph.json
cd fastload
python -m unittest discover -s tests
~~~

[FastLoad](fastload/README.zh-CN.md) 固定收录上游 110f52f 版本，保留依赖分析、合成基准、兼容性测试和可选的引擎源码补丁。分析脚本和运行动画均无需修改引擎。首次脚本加载的数据不能代表整个游戏的启动时间。

MIT 许可。再分发时请保留仓库和第三方许可文件。
