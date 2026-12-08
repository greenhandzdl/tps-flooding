# Island Roam · tps-flooding

基于 [`glad-cmake-configure`](https://github.com/greenhandzdl/glad-cmake-configure) 模板项目的**使用 fork（use fork）**。仓库保留模板的 `gldx` 引擎、窗口/CLI 库和 28 个单功能 demo，同时将根目标 `GLFW_Template` 改造成可游玩的第三人称海岛漫游应用。

> `GLFW_Template` 只是为兼容模板构建与发布流程而保留的目标名；实际应用名为 **Island Roam**。

## 游戏闭环

- **主菜单**：Start Game / Settings / Quit，支持鼠标与键盘。
- **暂停与设置**：Esc 暂停/继续，设置页可调整 Bloom、SSAO、FXAA、三类音量、鼠标灵敏度、生命恢复、场景分辨率，以及独立切换血量显示、调试信息和全场着色风格（PBR → Gooch → Blinn-Phong）。设置页使用固定视窗加滚动，支持鼠标滚轮、键盘导航自动跟随和右侧滚动条；音量与场景分辨率使用可拖动滑条，另有键位绑定页支持回车/点击后按新键或滚轮循环候选键。设置按界面、渲染、场景、音频和游戏分组，组间留空行，键位绑定位于第一组；返回按钮固定在滚动区外，随时可点。键位页与设置页分别记录返回位置，连续返回可回到主菜单。移动、攻击、跳跃、跑步、蹲伏、暂停、地图、HUD、鼠标捕获、物体选择和三种着色切换均可绑定，候选键覆盖 A–Z、数字、方向键和常用功能键。菜单使用采样场景 LDR 的液态玻璃，包含局部模糊、轻微折射、边缘 Fresnel 和斜向高光；生命面板复用同一玻璃渲染器，提供磨砂面板、圆角生命条和渐变填充。
- **无限连续地形与 LOD**：24m chunk 按玩家位置流送，近/中/远采样步长 1/2/4m，覆盖约 204m；高低起伏包含海盆、丘陵和高山，12m 以上进入雪山地貌。
- **经验与动态生成**：击杀僵尸获得经验，经验越高周边允许的怪物越多。按生成间隔补怪，出生限制在玩家半径内，超过约 3 倍半径销毁；生成间隔和怪物上限可在设置调整。生命恢复速率、恢复上限、生成间隔和怪物上限支持文本框输入，非法数字不会覆盖原值。
- **独立地图窗口**：M 打开浮动地图并暂停游戏，显示玩家中心地形、怪物和本次随机传送锚点；锚点只在地图中存在，点击后传送并关闭地图，重复打开只保留一个窗口。地图创建时先释放主窗口鼠标，再主动聚焦地图；关闭或传送后显式聚焦场景并恢复鼠标捕获状态。点击坐标按 Retina 比例换算，地形高度用连续颜色渐变显示。
- **生命与结算**：玩家 100 HP，受击闪屏；受伤后经过恢复延迟可自动回血，恢复速率和上限可在设置页或 CLI 调整。清波不会结束游戏，HP 归零才进入 Defeat，可重开或返回主菜单。
- **玻璃风 UI**：圆角半透明材质、边缘高光、选中/hover 状态和 HiDPI 坐标适配。
- **占位音频**：菜单/海岛背景循环、UI/攻击/命中/受伤/击杀/胜负音效，支持独立音量。

## 当前实现

- 第三人称相机：WASD 移动、鼠标视角、滚轮缩放、Space 跳跃；Shift 在步行时切跑姿，其他动作中同步加速动画和移动。
- Ctrl 按住蹲伏，移动时进入蹲行；左键发动向前直线飞行的远程刀光弹体，保留原攻击动画；攻击时角色自动转向当前轨道视线方向，并支持适量俯仰。刀光几何与碰撞使用同一三维方向基，避免视觉轨迹和实际轨迹不一致。弹体以固定碰撞半径命中僵尸或训练目标后扣血并消失，射程约 12m。idle / walk / run / crouch / crouchwalk / attack / jump / swim 动作及碰撞反应。
- 统一高度场：地形网格、角色落地、相机防穿地、陡坡与障碍物碰撞共享同一数据源；岩石使用较小的侧面碰撞、可行走的椭球顶面和坡度限制。
- 深水自动游泳、浅水恢复陆地动作；入水/出水音效、循环滑水声与移动划水声均随真实状态触发，角色和相机高度与场景一致。
- 实例化植被与岩石、训练目标、天空与 IBL、线性 RGBA16F HDR、按超阈值贡献计算的 Bloom、ACES 与一次 gamma 校正、HUD。
- 级联阴影贴图与平滑点光衰减；夜晚/黄昏时最近一盏路灯另有 6 面立方体点光阴影，角色与僵尸也接收路灯光照（不再只按全局月光着色）；地形、角色和僵尸均加入深度投射，`BeginCascade(false)` 保留同级联已有深度，不再互相覆盖。昼夜场景（白天/黄昏/夜晚）和雨雪天气可在设置页或 CLI 切换，夜间生成 6 盏由圆柱灯杆、弯臂、灯罩和灯泡组成的路灯，并额外按 26m 网格流送远处实例灯。近处保留完整灯杆和灯罩，远处简化为发光标记，只有近处灯参与点光计算；初始区域实测 86 个实例灯、30 个点光源。灯泡与灯罩内侧使用 HDR 自发光，Hybrid G-buffer 同步保存发光强度。Bloom 光晕收紧，地面 roughness 提高到 0.98；轮廓线改为 Roberts-cross 邻域亮度差，在色调映射后混入深靛蓝墨色，开关差异明显。项目版本为 `0.2.10`。CI 在编译后运行 `--self-test` 并抓取日志，Linux 额外用 Xvfb + Mesa 软件渲染真正打开窗口验证。
- 可选 hybrid deferred：静态场景 G-buffer + SSAO + deferred lighting，角色与透明水面继续 forward；forward 管线支持 1/2/4x MSAA，LDR 阶段可选 FXAA。
- 天气使用固定 seed 的雨/雪粒子与对应雾效，资源位于 `src/assets/fx/rain.png` 和 `src/assets/fx/snow.png`；`--scene day|sunset|night`、`--weather clear|rain|snow`、`--off shadows`、`--shadow-size 512|1024|2048`、`--off pointshadow` 可直接验证。
- 天空优先读取 `src/assets/skybox/` 的 `Skybox 03`（白天）、`Skybox 05b`（黄昏）、`Skybox 09`（夜晚），以 sRGB 解码后生成环境 cube；缺少文件才回退程序化天空。
- 游泳按俯卧骨骼姿态反解水线，躯干中线保持在水下 5 cm，避免整具角色悬空。
- PBR 水面：IOR Fresnel、GGX / Smith、环境反射、Beer–Lambert 吸收、水深和岸线效果。
- 每对象独立的 PBR / Gooch / Blinn-Phong：启动时分别编译，运行时切换不重新编译；Gooch 使用偏冷的四档色阶，Blinn-Phong 使用卡通漫反射与简化高光，避免非 PBR 只是换了明暗。
- PMX 异步解码、GPU 蒙皮、逐材质贴图；模型缺失时保留场景并显示占位角色。

## 操作

| 输入 | 行为 |
| --- | --- |
| `W A S D` | 相对相机移动 |
| 鼠标移动 / 滚轮 | 调整视角 / 缩放 |
| `Shift` | 步行时切跑姿；其他动作保持原动作并加速动画和移动 |
| `Ctrl` | 按住蹲伏；移动时蹲行 |
| `Space` | 跳跃 |
| 鼠标左键 | 发射向前直线飞行的远程刀光弹体，碰撞后扣血 |
| `Tab` | 循环选择要修改着色的对象 |
| `1` / `2` / `3` | 全部对象统一使用 PBR / Gooch / Blinn-Phong |
| `4` / `5` / `6` | 仅当前对象使用 PBR / Gooch / Blinn-Phong |
| `F` | 捕获或释放鼠标 |
| `H` | 总 HUD 开关 |
| `V` | 独立切换血量显示 |
| `B` | 独立切换调试信息 |
| `Esc` | 游戏中暂停/继续；设置页返回；主菜单退出 |
| `X` | 立即退出 |

主菜单和结算界面可用方向键选择、Enter 激活，也可直接点击按钮。菜单与关键 HUD 使用中文 FreeType 字形，系统无中文字体时会明确报告而不会显示乱码。每次开始/重开都会选择确定性的陆地安全出生点，并提供 5 秒开局保护；本局与暂停时间分别计时，不会一次性补算。进入深水会自动切换到游泳，无需额外按键。

着色选择包括 Terrain、Trees、Rocks、三个独立 Target、Character 和 Water。树木与岩石按实例化 draw batch 切换；角色和水面各自作为独立对象。切换某个对象不会覆盖其他对象的模式。

### HDR 与 Bloom

场景保持线性 RGBA16F HDR，Bloom 只叠加超过阈值的贡献，随后统一执行曝光、ACES 和一次 `pow(1/2.2)` gamma；不会重复做 gamma。游戏默认 `bloom-threshold=1.0`、`bloom-strength=0.25`、1 次模糊迭代，可用同名 CLI 参数调整阈值和强度，`--off bloom` 可完全关闭。设置页“梦幻色彩”使用冷紫阴影、桃色高光和轻量 HDR 调色，支持 `--off anime` 与 `--anime-strength 0..1`。新增基于 `fwidth` 的轻量轮廓线，可用 `--off outline` 关闭；地形流送使用距离滞后，减少边界反复重建。

### 渲染管线与抗锯齿

| 管线 | 用途 |
| --- | --- |
| `--pipeline forward`（默认） | 原前向路径，默认 1x MSAA + FXAA，优先保证菜单与战斗流畅度；支持 `--msaa 1`、`2`、`4` |
| `--pipeline hybrid` | 单采样 G-buffer、静态 deferred lighting、可选 SSAO；角色/水面 forward；默认 FXAA |

`--off ssao` 可关闭环境光遮蔽，`--off fxaa` 可关闭后期抗锯齿。Hybrid 与 MSAA 不混用；请求 `--pipeline hybrid --msaa 4` 会明确报错。FXAA 在 gamma 后的 LDR 阶段执行，HUD 随后绘制，因此文字不会被柔化。默认场景渲染分辨率为 55%，HUD/菜单保持原生分辨率；`--render-scale 0.5..1.0` 可调整，设置页也可循环 100/85/75/60%。

生命恢复默认延迟 4 秒、速率 3 HP/s、上限 100 HP，可用 `--regen-delay 秒`、`--regen-rate HP/s`、`--regen-cap HP` 调整；设为 0 可关闭恢复。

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

### 可运行打包

普通编译不重复复制 290MB 资源；需要可直接分发的目录时执行：

```bash
cmake --build build --target stage_game
```

该目标把 `IslandRoam`、`src/assets`（模型、天空、天气纹理）和 `assets`（音频）安装到 `output/`，解压后可直接运行。CI 在推送 `v*` 标签时会对 Linux、macOS、Windows 三平台执行同样的安装步骤，并把三个含完整资源的 zip 自动上传到对应 GitHub Release。

### CMake 选项

| 变量 | 默认值 | 用途 |
| --- | --- | --- |
| `GLDX_BUILD_DEMOS` | `ON` | 是否构建模板保留的 28 个 demo；设为 `OFF` 可显著缩短游戏构建 |
| `GLDX_BUNDLE_ASSETS` | `ON` | 打包时把可执行文件与全部运行资源安装到同一目录 |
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
src/game/app/               游戏状态、输入、固定 120 Hz 仿真、HUD
src/game/ui/                Liquid Glass 风格菜单与结算界面
src/game/audio/             背景音乐、音效和音量管理
src/game/enemies/           方块僵尸 AI、动画、血量和血条
src/game/render/            逐对象着色状态、场景程序注入、实例化 shader
src/game/world/             高度场、实例化场景、碰撞、训练目标、PBR 水面
src/game/character/         MMD 命名适配、角色控制、动作状态机、GPU 蒙皮
src/gldx/                   模板引擎（named module）
src/gldxwin/                窗口、输入和帧循环
src/gldxcli/                命令行解析
src/demo/                   模板保留的 28 个单功能 demo
```

更详细的操作、验证参数和输入注入方式见[`src/game/README.md`](src/game/README.md)。

### 替换占位音频

WAV 位于 `assets/audio/`，可直接用同名文件替换。修改生成脚本后可重新生成全部占位资源：

```bash
python3 scripts/generate_audio.py
```

音频使用系统播放器，无新增第三方库；播放器不可用时仅禁用音频，不影响游戏。背景音乐由场景和天气决定，游泳不会切换或停止；入水、出水和划水声作为独立音效播放。

优先使用 `src/assets/fx/bg.mp3`、`rain.mp3`、`snow.mp3`、`wind.mp3`、`attack.mp3`、`hurt.mp3`；对应占位 WAV 仅在未提供这些文件时使用。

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
