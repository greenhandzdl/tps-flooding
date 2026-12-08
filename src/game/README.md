# Island Roam

`GLFW_Template` 构建目标的完整第三人称海岛游戏，实际可执行文件为 `output/IslandRoam`。模板 demo 可用 `GLDX_BUILD_DEMOS=OFF` 跳过。

## 游戏流程

1. **Main Menu**：Start Game、Settings、Quit。
2. **Playing**：探索海岛、游泳、蹲行、跳跃、攻击僵尸和训练目标。
3. **Paused / Settings**：继续、设置、重开、返回主菜单；Bloom、SSAO、FXAA、音量与灵敏度即时生效。
4. **经验驱动生成 / Defeat**：击杀获得经验，经验提高周边怪物上限；按生成间隔补怪，超过约 3 倍玩家半径销毁。玩家 HP 归零才进入 Defeat，可重开或返回。

僵尸有 50 HP 和独立血条；玩家有 100 HP 和受击闪屏。玩家每次命中造成 25 伤害，僵尸近身攻击每次造成 10 伤害。每个僵尸在生成时固定获得不同的移动速度、转向速度、攻击距离和侧向绕行趋势，并保留分离避让，减少最终挤成一团的情况。受伤后默认延迟 4 秒恢复，默认速率 3 HP/s、上限 100 HP；设置页可调节，`--regen-delay`、`--regen-rate`、`--regen-cap` 也可覆盖，速率设为 0 可关闭恢复。

## 操作

- 主菜单/结算：方向键选择，Enter 激活，或鼠标点击。
- WASD：移动；鼠标：视角；滚轮：缩放。
- Shift：普通步行切跑姿；其他动作保持原动作并同步加速动画和移动。
- Ctrl：按住蹲伏，移动时蹲行；Ctrl+Shift 不切成跑步。
- Space：跳跃；左键：发射向前直线飞行的远程刀光弹体，角色自动转向当前轨道视线方向，并支持向上/向下适量瞄准；刀光几何与碰撞使用同一三维方向基，逐固定步检测僵尸、训练目标与地形，命中后扣血并消失，射程约 12m。
- Esc：暂停/继续；设置页返回；主菜单退出。X：立即退出。
- F：捕获/释放鼠标；H：总 HUD 开关；V：血量显示；B：调试信息；M：打开/关闭独立浮动地图。地图打开时暂停游戏，先释放主窗口鼠标，再主动聚焦地图；关闭或传送后显式聚焦场景并恢复鼠标捕获状态。传送回调先恢复主场景 GL 上下文，再重建地形资源，避免地图上下文造成画面异常。点击锚点或红叉使用 Retina 缩放后的坐标，地形高度用连续颜色渐变显示。
- Tab：选择着色对象；1/2/3：全部对象统一 PBR/Gooch/Blinn-Phong；4/5/6：仅当前对象切换；设置页“着色风格”按钮可循环切换全场 PBR → Gooch → Blinn-Phong。
- 设置 → 键位绑定：回车/点击选中后按新键，或用鼠标滚轮直接循环候选键。移动、攻击、跳跃、跑步、蹲伏、暂停、地图、HUD、鼠标捕获、物体选择和三种着色切换均可绑定，候选键覆盖 A–Z、数字、方向键和常用功能键，鼠标左键仍可攻击。

## 渲染

`--pipeline forward`（默认）使用原前向路径，默认 1x MSAA + FXAA，场景渲染分辨率为 55%，HUD/菜单保持原生分辨率；`--pipeline hybrid` 使用单采样静态 G-buffer、deferred lighting 和可选 SSAO，角色、僵尸和水面继续 forward，默认 FXAA。Hybrid 不接受 MSAA>1。`--render-scale 0.5..1.0` 可覆盖分辨率，设置页可循环 100/85/75/60%。

无限地形使用 24m chunk 和 1/2/4m LOD，视距约 204m，12m 以上出现雪山；水面按玩家 chunk 更新。经验、生成间隔和怪物上限可在设置或 `--monster-cap`、`--spawn-interval`、`--spawn-radius` 调整。生命恢复速率、恢复上限、生成间隔和怪物上限为可编辑文本框，支持退格、Enter 应用和 Esc 取消，非法输入会忽略。

支持级联阴影、平滑点光衰减、白天/黄昏/夜晚场景与雨雪天气。夜晚和黄昏时，离相机最近的一盏路灯另有 6 面立方体深度点光阴影：灯杆、灯罩、角色、僵尸与植被都会挡住灯光并在自己背光侧投下阴影，角色和僵尸也真正接收路灯光照（此前只按全局月光着色）。点光阴影只作用于那一盏灯，其余灯保留距离衰减；`--off pointshadow` 可单独关闭它而保留灯光照明。点光在 CPU 端先剔除超出玩家 22m 的灯，并限制 UBO 中最多 8 盏；GPU 衰减改为 `t² / (1 + 0.09d + 0.032d²)`，避免中距离光强过快下降。地形、角色和僵尸均加入深度投射，`BeginCascade(false)` 保留同级联已有深度。夜间生成 6 盏由圆柱灯杆、弯臂、灯罩和灯泡组成的路灯，额外按 26m 网格流送远处实例灯。近处完整、远处简化，只有 96m 内的灯参与点光选择，初始区域实测 86 个实例灯、30 个点光源。灯泡与灯罩内侧使用 HDR 自发光，Bloom 光晕收紧，地面 roughness 提高到 0.98，轮廓线加粗到 0.50。`--off shadows` 与 `--shadow-size 512|1024|2048` 可做阴影对照。设置页“场景”和“天气”可循环切换，也可使用 `--scene day|sunset|night`、`--weather clear|rain|snow`。音量与场景分辨率使用可拖动滑条，另有键位绑定页，返回按钮固定在滚动区外，滚动条支持直接拖动。

场景保持线性 RGBA16F HDR，Bloom 只叠加超阈值贡献，最后统一做 ACES 和一次 gamma。FXAA 位于 gamma 后、HUD 前。菜单在最终画面上叠加圆角半透明玻璃材质，适配 Retina/HiDPI。

三种着色在启动时分别编译，运行时只切换已编译 program。Gooch 使用偏冷的四档色阶，Blinn-Phong 使用卡通漫反射与简化高光；统一规则见 `src/gldx/shader/ToonShaders.h`。地形和训练目标逐 `SceneNode` 保存模式，树木和岩石按实例化 draw batch 切换，角色、僵尸和水面各自独立。雨雪粒子资源位于 `src/assets/fx/rain.png` 与 `src/assets/fx/snow.png`。

## 音频

`assets/audio/` 包含背景循环、滑水声、入水/出水声、划水声、斩击与 UI/战斗/结算音效，均可直接用同名 WAV 替换。`src/assets/fx/bg.mp3` 可替换菜单/海岛背景，`rain.mp3`、`snow.mp3`、`wind.mp3` 替换天气音乐，`attack.mp3`、`hurt.mp3` 替换攻击与受伤音效。`src/assets/skybox/Skybox 03` 用于白天，`05b` 用于黄昏，`09` 用于夜晚，均按 sRGB 解码。重新生成占位资源：

    python3 scripts/generate_audio.py

系统播放器：macOS `afplay`、Linux `aplay`、Windows PowerShell `SoundPlayer`。支持 master/music/sfx 音量；不可用时仅禁用音频，不阻塞游戏。背景音乐由场景和天气决定，游泳不会切换或停止，入水、出水和划水声作为独立音效播放。

菜单与关键 HUD 使用中文 FreeType 字形。血量显示和调试信息可在设置页分别切换，快捷键为 H（总 HUD）、V（血量）、B（调试）。设置页采用固定视窗和滚动，按界面、渲染、场景、音频和游戏分组，键位绑定归入游戏设置，返回按钮固定在滚动区外，滚动条支持直接拖动。滚动步长随 HiDPI 缩放，键位页和设置页分别记录返回位置。设置页“梦幻色彩”可切换冷紫/桃色卡通调色，`--off anime` 与 `--anime-strength 0..1` 可覆盖。`src/game/ui/LiquidGlass.cpp` 直接采样场景 LDR，提供局部模糊、折射、Fresnel 和斜向高光，文字仍单独绘制；`PlayerVitalsPass` 复用同一玻璃渲染器显示生命面板和渐变生命条。HUD 与菜单底部不再显示操作小字。`--off outline` 可关闭基于 `fwidth` 的轻量轮廓线。地形重建使用距离滞后，减少边界的反复流送。`GLDX_PROFILE=1` 可输出启动耗时和每 120 帧的 CPU 时间，便于性能回归。

## 验证

正常启动进入主菜单。自动化截图默认直接进入游戏，使用 `--on menu` 可强制截取主菜单。

    output/IslandRoam --on menu --freeze-at 2 --snapshot /tmp/menu.png --snap-at 3
    output/IslandRoam --freeze-at 2 --snapshot /tmp/game.png --snap-at 3
    output/IslandRoam --pipeline forward --msaa 4 --quit-after 5

`GLDX_PRESS_AT=秒 GLDX_PRESS_KEY=编号` 可注入一次命令；`GLDX_PRESS_AT_2/3=秒` 与 `GLDX_PRESS_KEY_2/3=编号` 可注入后续命令。`GLDX_MOVE/RUN/CROUCH=1` 设置持续输入。`GLDX_GAME_TRACE=1` 输出出生和伤害，`GLDX_AUDIO_TRACE=1` 输出音乐与音效触发。命令 64 打开/关闭地图，65 关闭，66 激活第一个锚点，67 保存地图截图。

| 编号 | 用途 |
| --- | --- |
| 1 / 2 | 向前走 / 向前跑 |
| 5 / 6 | 攻击 / 跳跃 |
| 7 / 8 / 9 | 当前对象 PBR / Gooch / Blinn-Phong |
| 10 | 下一个着色对象 |
| 11 | 切换持续 Ctrl |
| 12 / 13 / 14 | 全部对象 PBR / Gooch / Blinn-Phong |
| 20 | Start Game |
| 21 | 暂停 / 继续 |
| 22 | 打开设置 |
| 23 | 设置页返回 |
| 24 | 玩家受到致命伤，进入 Defeat |
| 25 | 清空当前存活怪物，验证经验增长与补怪 |
| 26 | 玩家受到 25 伤害 |
| 27 | 重开 |
| 28 | 返回主菜单 |
| 29 / 30 / 31 | 切换 Bloom / SSAO / FXAA |
| 36 / 37 | 切换血量显示 / 调试信息 |
| 62 / 63 | 设置页滚动到底部 / 向上滚动 |
| 38 | 设置页循环切换全场着色风格 |

例如：

    GLDX_PRESS_AT=0.5 GLDX_PRESS_KEY=22 output/IslandRoam       --freeze-at 2 --snapshot /tmp/settings.png --snap-at 3

    GLDX_PRESS_AT=0.5 GLDX_PRESS_KEY=25 output/IslandRoam       --freeze-at 2 --snapshot /tmp/victory.png --snap-at 3

`GLDX_ROCK_REPORT=1` 输出岩石参数，`GLDX_SWIM_TRACE=1` 输出游泳水线。角色默认读取 `src/assets/models/aigei/Lamy_Idol_Mark2_1.0.pmx`，模型不入 Git，缺失时显示占位角色。开始与重开使用确定性的陆地安全出生点，并有 5 秒保护；正常开始、重开、暂停恢复都不会补算菜单或暂停时间。
