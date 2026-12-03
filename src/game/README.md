# Island Roam

根目标 `GLFW_Template` 的第三人称海岛漫游项目。模板保留的 `src/demo` 演示不参与本程序，可用 `GLDX_BUILD_DEMOS=OFF` 跳过。

## 操作

- WASD：相对相机移动；鼠标：视角；滚轮：缩放。
- Shift：普通步行切跑姿；其他动作保持原动作，位移、跳跃物理和动画按同一倍率加速。
- Ctrl：按住蹲伏，移动时蹲行；Ctrl+Shift 保持蹲行并提速，不切换成跑步。
- Space：跳跃；左键：攻击橙色训练目标。
- 进入深水自动游泳，回到浅水自动恢复陆地动作。
- Tab：循环选择 Terrain、Trees、Rocks、Target 0/1/2、Character、Water。
- 1 / 2 / 3：只把当前对象设为 PBR / Gooch / Blinn-Phong。
- 4 / 5 / 6：把全部对象统一设为 PBR / Gooch / Blinn-Phong。
- F：捕获/释放鼠标；H：HUD；Esc：先释放鼠标，再次退出；X：退出。

三种 fragment shader 在启动时分别编译，按键只切换已编译 program。地形和每个训练目标逐 `SceneNode` 保存模式；树木和岩石按实例化 draw batch 切换；角色和水面各自独立。天空、HUD、阴影深度 pass 和后处理不参与切换。

场景在线性 RGBA16F HDR 中渲染，Bloom 只叠加超阈值贡献，最后统一做 ACES 和一次 gamma。默认 `--bloom-threshold 1.0 --bloom-strength 0.25`，可命令行覆盖或 `--off bloom`。非 PBR 漫反射与 PBR 一样按 `1/π` 归一，Gooch 暗部和 rim 单独约束，避免人物像自发光。

`--pipeline hybrid`（默认）使用单采样静态 G-buffer、deferred lighting 和可选 SSAO，角色/水面继续 forward，默认 FXAA；`--pipeline forward` 使用原前向路径，支持 `--msaa 1|2|4`，默认 4x。Hybrid 不接受 MSAA>1。FXAA 位于 gamma 后、HUD 前。游泳水线由当前髋/胸骨骼姿态反解，躯干中线保持水下 5 cm。

岩石使用较小的侧面碰撞和旋转椭球顶面：低处可踏上，陡峭侧面需要跳跃，顶部允许行走与落地；顶面高度同时用于角色支撑、HUD 和水分状态。

## 代码结构

- `app/`：应用装配、输入、固定 120 Hz 仿真和 HUD。
- `render/`：逐对象模式、场景 program 注入和实例化 shader。
- `world/`：统一高度场、实例化场景、碰撞、训练目标和水面。
- `character/`：MMD 命名适配、角色资源、动作状态机和 GPU 蒙皮绘制。

角色默认读取 `src/assets/models/aigei/Lamy_Idol_Mark2_1.0.pmx`，可用 `--model PATH` 替换。模型目录按仓库规则不入 Git；缺模时程序保留可漫游场景并显示占位角色。

## 验证参数

    ./output/IslandRoam --quit-after 5
    ./output/IslandRoam --off hud --freeze-at 2 --snapshot /tmp/island.png --snap-at 3
    ./output/IslandRoam --action swim --off hud --freeze-at 2 --snapshot /tmp/swim.png --snap-at 3
    ./output/IslandRoam --action attack --off hud --freeze-at 0.5 --snapshot /tmp/attack.png --snap-at 1

着色参数：

- `--shading pbr|gooch|blinn-phong`：设置所有对象的初始模式。
- `--object terrain|trees|rocks|target0|target1|target2|character|water`：选择启动时的当前编辑对象。
- 非法名称会打印诊断并返回 2，不再静默退回 PBR。

例如，全部从 PBR 开始，在 0.5 秒时仅将角色切为 Gooch：

    GLDX_PRESS_AT=0.5 GLDX_PRESS_KEY=8 ./output/IslandRoam       --object character --shading pbr --off hud --freeze-at 2       --snapshot /tmp/character-gooch.png --snap-at 3

仿真使用固定 120 Hz 步长。冻结或显式截图运行时禁用普通交互输入，模型在帧时钟开始前完成上传。

可用 `GLDX_MOVE=1`、`GLDX_RUN=1`、`GLDX_CROUCH=1` 设置持续移动、Shift 和 Ctrl；`GLDX_ROCK_REPORT=1` 打印岩石中心、顶高、缩放和朝向。再用 `GLDX_PRESS_AT=秒 GLDX_PRESS_KEY=编号` 注入一次定时输入：

| 编号 | 动作 |
| --- | --- |
| 1 / 2 | 向前走 / 向前跑 |
| 5 / 6 | 左键攻击 / 跳跃 |
| 0 | 停止移动 |
| 7 / 8 / 9 | 当前对象设为 PBR / Gooch / Blinn-Phong |
| 10 | 选择下一个着色对象 |
| 11 | 切换持续 Ctrl 蹲伏状态 |
| 12 / 13 / 14 | 全部对象设为 PBR / Gooch / Blinn-Phong |

退出时 stderr 会打印最终动作、位置、水深、碰撞和命中计数。
