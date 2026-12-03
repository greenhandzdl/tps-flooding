# Island Roam

根目标 GLFW_Template 的第三人称海岛漫游项目。其他 src/demo 演示不参与本程序。

## 操作

- WASD：相对相机移动；鼠标：视角；滚轮：缩放。
- Shift：跑动；Space：跳跃；左键：攻击橙色训练目标。
- 进入深水自动游泳，回到浅水自动恢复陆地动作。
- F：捕获/释放鼠标；H：HUD；Esc：先释放鼠标，再次退出；X：退出。

## 代码结构

- app/：应用装配、输入、固定 120 Hz 仿真和 HUD。
- world/：统一高度场、实例化场景、碰撞、训练目标、PBR 水面。
- character/：MMD 命名适配、角色资源、动作状态机、GPU 蒙皮绘制。

角色默认读取 src/assets/models/aigei/Lamy_Idol_Mark2_1.0.pmx，可用 --model PATH 替换。模型目录按仓库规则不入 Git；缺模时程序保留可漫游场景并显示占位角色。

## 验证参数

    ./artifacts/GLFW_Template --quit-after 5
    ./artifacts/GLFW_Template --off hud --freeze-at 2 --snapshot /tmp/island.png --snap-at 3
    ./artifacts/GLFW_Template --action swim --off hud --freeze-at 2 --snapshot /tmp/swim.png --snap-at 3
    ./artifacts/GLFW_Template --action attack --off hud --freeze-at 0.5 --snapshot /tmp/attack.png --snap-at 1

仿真使用固定 120 Hz 步长。冻结或显式截图运行时禁用交互输入，模型在帧时钟开始前完成上传。

可用 GLDX_PRESS_AT=秒 GLDX_PRESS_KEY=编号 注入定时输入：1=向前走，2=向前跑，5=左键攻击，6=跳跃，0=停止移动。退出时 stderr 会打印最终动作、位置、水深、碰撞和命中计数。
