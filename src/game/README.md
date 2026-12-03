# Island Roam

根目标 `GLFW_Template` 的第三人称海岛漫游项目。模板保留的 `src/demo` 演示不参与本程序，可用 `GLDX_BUILD_DEMOS=OFF` 跳过。

## 操作

- WASD：相对相机移动；鼠标：视角；滚轮：缩放。
- Shift：跑动；Space：跳跃；左键：攻击橙色训练目标。
- 进入深水自动游泳，回到浅水自动恢复陆地动作。
- Tab：循环选择 Terrain、Trees、Rocks、Target 0/1/2、Character、Water。
- 1 / 2 / 3：只把当前对象设为 PBR / Gooch / Blinn-Phong。
- F：捕获/释放鼠标；H：HUD；Esc：先释放鼠标，再次退出；X：退出。

三种 fragment shader 在启动时分别编译，按键只切换已编译 program。地形和每个训练目标逐 `SceneNode` 保存模式；树木和岩石按实例化 draw batch 切换；角色和水面各自独立。天空、HUD、阴影深度 pass 和后处理不参与切换。

## 代码结构

- `app/`：应用装配、输入、固定 120 Hz 仿真和 HUD。
- `render/`：逐对象模式、场景 program 注入和实例化 shader。
- `world/`：统一高度场、实例化场景、碰撞、训练目标和水面。
- `character/`：MMD 命名适配、角色资源、动作状态机和 GPU 蒙皮绘制。

角色默认读取 `src/assets/models/aigei/Lamy_Idol_Mark2_1.0.pmx`，可用 `--model PATH` 替换。模型目录按仓库规则不入 Git；缺模时程序保留可漫游场景并显示占位角色。

## 验证参数

    ./artifacts/GLFW_Template --quit-after 5
    ./artifacts/GLFW_Template --off hud --freeze-at 2 --snapshot /tmp/island.png --snap-at 3
    ./artifacts/GLFW_Template --action swim --off hud --freeze-at 2 --snapshot /tmp/swim.png --snap-at 3
    ./artifacts/GLFW_Template --action attack --off hud --freeze-at 0.5 --snapshot /tmp/attack.png --snap-at 1

着色参数：

- `--shading pbr|gooch|blinn-phong`：设置所有对象的初始模式。
- `--object terrain|trees|rocks|target0|target1|target2|character|water`：选择启动时的当前编辑对象。
- 非法名称会打印诊断并返回 2，不再静默退回 PBR。

例如，全部从 PBR 开始，在 0.5 秒时仅将角色切为 Gooch：

    GLDX_PRESS_AT=0.5 GLDX_PRESS_KEY=8 ./artifacts/GLFW_Template       --object character --shading pbr --off hud --freeze-at 2       --snapshot /tmp/character-gooch.png --snap-at 3

仿真使用固定 120 Hz 步长。冻结或显式截图运行时禁用普通交互输入，模型在帧时钟开始前完成上传。

可用 `GLDX_PRESS_AT=秒 GLDX_PRESS_KEY=编号` 注入定时输入：

| 编号 | 动作 |
| --- | --- |
| 1 / 2 | 向前走 / 向前跑 |
| 5 / 6 | 左键攻击 / 跳跃 |
| 0 | 停止移动 |
| 7 / 8 / 9 | 当前对象设为 PBR / Gooch / Blinn-Phong |
| 10 | 选择下一个着色对象 |

退出时 stderr 会打印最终动作、位置、水深、碰撞和命中计数。
