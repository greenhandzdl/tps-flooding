# Island Roam · tps-flooding

基于 [`glad-cmake-configure`](https://github.com/greenhandzdl/glad-cmake-configure) 模板项目的**使用 fork（use fork）**。仓库保留模板的 `gldx` 引擎、窗口/CLI 库和 28 个单功能 demo，同时将根目标 `GLFW_Template` 改造成可游玩的第三人称海岛漫游应用。

> `GLFW_Template` 只是为兼容模板构建与发布流程而保留的目标名；实际应用名为 **Island Roam**。

## 当前实现

- 第三人称相机：WASD 移动、鼠标视角、滚轮缩放、Space 跳跃；Shift 在步行时切跑姿，其他动作中同步加速动画和移动。
- Ctrl 按住蹲伏，移动时进入蹲行；左键挥砍与训练目标命中反馈；idle / walk / run / crouch / crouchwalk / attack / jump / swim 动作及碰撞反应。
- 统一高度场：地形网格、角色落地、相机防穿地、陡坡与障碍物碰撞共享同一数据源；岩石使用较小的侧面碰撞、可行走的椭球顶面和坡度限制。
- 深水自动游泳、浅水恢复陆地动作，角色和相机高度与场景一致。
- 实例化植被与岩石、训练目标、天空与 IBL、线性 RGBA16F HDR、按超阈值贡献计算的 Bloom、ACES 与一次 gamma 校正、HUD。
- 可选 hybrid deferred：静态场景 G-buffer + SSAO + deferred lighting，角色与透明水面继续 forward；forward 管线支持 1/2/4x MSAA，LDR 阶段可选 FXAA。
- 游泳按俯卧骨骼姿态反解水线，躯干中线保持在水下 5 cm，避免整具角色悬空。
- PBR 水面：IOR Fresnel、GGX / Smith、环境反射、Beer–Lambert 吸收、水深和岸线效果。
- 每对象独立的 PBR / Gooch / Blinn-Phong：三套 shader 启动时分别编译，切换时不重新编译。
- PMX 异步解码、GPU 蒙皮、逐材质贴图；模型缺失时保留场景并显示占位角色。

## 操作

| 输入 | 行为 |
| --- | --- |
| `W A S D` | 相对相机移动 |
| 鼠标移动 / 滚轮 | 调整视角 / 缩放 |
| `Shift` | 步行时切跑姿；其他动作保持原动作并加速动画和移动 |
| `Ctrl` | 按住蹲伏；移动时蹲行 |
| `Space` | 跳跃 |
| 鼠标左键 | 攻击橙色训练目标 |
| `Tab` | 循环选择要修改着色的对象 |
| `1` / `2` / `3` | 仅当前对象使用 PBR / Gooch / Blinn-Phong |
| `4` / `5` / `6` | 全部对象统一使用 PBR / Gooch / Blinn-Phong |
| `F` | 捕获或释放鼠标 |
| `H` | 显示或隐藏 HUD |
| `Esc` | 先释放鼠标，再次退出 |
| `X` | 立即退出 |

进入深水会自动切换到游泳，无需额外按键。

着色选择包括 Terrain、Trees、Rocks、三个独立 Target、Character 和 Water。树木与岩石按实例化 draw batch 切换；角色和水面各自作为独立对象。切换某个对象不会覆盖其他对象的模式。

### HDR 与 Bloom

场景保持线性 RGBA16F HDR，Bloom 只叠加超过阈值的贡献，随后统一执行曝光、ACES 和一次 `pow(1/2.2)` gamma；不会重复做 gamma。游戏默认 `bloom-threshold=1.0`、`bloom-strength=0.25`、4 次模糊迭代，可用同名 CLI 参数调整阈值和强度，`--off bloom` 可完全关闭。

### 渲染管线与抗锯齿

| 管线 | 用途 |
| --- | --- |
| `--pipeline hybrid`（默认） | 单采样 G-buffer、静态 deferred lighting、可选 SSAO；角色/水面 forward；默认 FXAA |
| `--pipeline forward` | 原前向路径，支持 `--msaa 1`、`2`、`4`，默认 4x；可选 FXAA |

`--off ssao` 可关闭环境光遮蔽，`--off fxaa` 可关闭后期抗锯齿。Hybrid 与 MSAA 不混用；请求 `--pipeline hybrid --msaa 4` 会明确报错。FXAA 在 gamma 后的 LDR 阶段执行，HUD 随后绘制，因此文字不会被柔化。

## 构建与运行

### 环境要求

- CMake ≥ 3.28、Ninja。
- 支持 C++20 named modules 的编译器：Clang ≥ 19、GCC ≥ 14 或新版 MSVC。
- macOS 必须使用 Homebrew LLVM，不能使用缺少 `clang-scan-deps` 的 AppleClang。
- 完整依赖和平台安装说明见[模板入门文档](doc/user/1-getting-started.md)。

### 只构建海岛应用

macOS 使用仓库 preset：

```bash
git clone --recursive https://github.com/greenhandzdl/tps-flooding.git
cd tps-flooding
cmake --preset Release -DGLDX_BUILD_DEMOS=OFF
cmake --build --preset Release --target GLFW_Template
./output/IslandRoam
```

其他平台可使用通用形式：

```bash
cmake -S . -B build -G Ninja -DCMAKE_BUILD_TYPE=Release -DGLDX_BUILD_DEMOS=OFF
cmake --build build --target GLFW_Template
./output/IslandRoam
```

### CMake 选项

| 变量 | 默认值 | 用途 |
| --- | --- | --- |
| `GLDX_BUILD_DEMOS` | `ON` | 是否构建模板保留的 28 个 demo；设为 `OFF` 可显著缩短游戏构建 |
| `GLDX_OUTPUT_DIR_NAME` | `output` | 可执行文件和默认模型缓存的输出目录名；仅接受单级目录名 |
| `GLDX_ENABLE_ASSIMP` | `ON` | 是否启用 Assimp 模型导入 |
| `GLDX_ENABLE_FREETYPE` | `ON` | 是否使用 FreeType；关闭后回退到 stb_truetype |

例如，构建全部 demo 或将产物改到 `dist/`：

```bash
cmake -S . -B build -G Ninja -DGLDX_BUILD_DEMOS=ON
cmake -S . -B build-dist -G Ninja -DGLDX_BUILD_DEMOS=OFF -DGLDX_OUTPUT_DIR_NAME=dist
```

配置阶段生成的 `scripts/build.sh`、`scripts/run.sh` 和 `scripts/clean.sh` 会使用同一输出目录。

## 模型资源

默认角色路径：

```text
src/assets/models/aigei/Lamy_Idol_Mark2_1.0.pmx
```

模型目录按仓库规则不入 Git，因此 fresh clone 需要自行投放资产，或显式指定：

```bash
./output/IslandRoam --model /path/to/character.pmx
```

缺模不会阻止程序运行。第三方模型的来源见[资源说明](src/assets/models/aigei/README.md)，其使用权和许可条件独立于本仓库代码，不随仓库许可证重新授权。

## 源码结构

```text
src/main.cpp                 应用入口与 CLI
src/game/app/               装配、输入、固定 120 Hz 仿真、HUD
src/game/render/            逐对象着色状态、场景程序注入、实例化 shader
src/game/world/             高度场、实例化场景、碰撞、训练目标、PBR 水面
src/game/character/         MMD 命名适配、角色控制、动作状态机、GPU 蒙皮
src/gldx/                   模板引擎（named module）
src/gldxwin/                窗口、输入和帧循环
src/gldxcli/                命令行解析
src/demo/                   模板保留的 28 个单功能 demo
```

更详细的操作、验证参数和输入注入方式见[`src/game/README.md`](src/game/README.md)。

## 快速验证

```bash
# 构建后冒烟
./output/IslandRoam --quit-after 5

# 默认场景冻结截图
./output/IslandRoam --off hud --freeze-at 2 \
  --snapshot /tmp/island.png --snap-at 3

# 深水游泳
./output/IslandRoam --action swim --pos-x 48 --pos-z 48 \
  --off hud,bloom --freeze-at 2 --snapshot /tmp/swim.png --snap-at 3
```

仿真使用固定 120 Hz 步长；冻结或显式截图运行时禁用普通交互输入。退出时 stderr 输出最终动作、位置、水深、碰撞和命中计数。

### 着色对照

```bash
# 全部对象使用同一种路径，便于检查三个独立编译的 program
./output/IslandRoam --shading gooch --quit-after 5
./output/IslandRoam --shading blinn-phong --quit-after 5

# 默认全部 PBR；t=0.5s 时仅把 Character 切为 Gooch，其余对象保持 PBR
GLDX_PRESS_AT=0.5 GLDX_PRESS_KEY=8 ./output/IslandRoam \
  --object character --shading pbr --off hud --freeze-at 2 \
  --snapshot /tmp/character-gooch.png --snap-at 3
```

`--shading` 设置所有对象的初始模式，`--object` 只选择当前编辑对象。脚本注入 `7/8/9` 分别设置当前对象的模式，`10` 切换到下一个对象。

## 后续版本路线

1. **渲染质量与性能**：继续优化 G-buffer 格式、SSAO 采样和 deferred/forward 画面对齐。
2. **抗锯齿增强**：在现有 1/2/4x MSAA 与 FXAA 基础上评估 TAA 和更高采样方案，降低时间序列走样。

路线图表示后续工作方向，不表示这些能力已经在当前版本全部实现。

## 与模板的关系

应用代码集中在 `src/main.cpp` 和 `src/game/`；模板引擎、窗口库、CLI 和单功能 demo 继续作为独立基础使用。模板基线为 [`v1.9.0`](https://github.com/greenhandzdl/glad-cmake-configure/releases/tag/v1.9.0)，引擎设计与线程约束见[开发者文档](doc/developer/README.md)。

代码许可证见[LICENSE](LICENSE)。
