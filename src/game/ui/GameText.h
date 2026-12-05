#pragma once

namespace game {

// Every non-ASCII string used by the game UI and HUD. Font deduplicates this
// at bake time, so it is also the single manifest for the CJK glyph atlas.
inline constexpr std::string_view kGameTextManifest = R"MANIFEST(
海岛求生
海岛地图
玩家
第三人称海岛生存
游戏暂停
仿真已暂停
游戏设置
画面 音频 操作
胜利
海岛已恢复安宁
挑战失败
洪水吞没了这次旅程
开始游戏
设置
退出游戏
继续游戏
重新开始
返回主菜单
返回
泛光
环境光遮蔽
抗锯齿
总音量
音乐音量
音效音量
鼠标灵敏度
开启
关闭
生命
用时
击杀
动作
坐标
地面
水深
帧率
仿真
秒
碰撞
命中
植被
树
岩石
游泳
空中
已捕获
释放
自由
移动
跑
加速
蹲行
跳跃
鼠标
滚轮视角
左键攻击
入水自动游泳
暂停
选择物体
全场
当前物体
恢复速率
恢复上限
经验
怪物
生成间隔
怪物上限
梦幻色彩
轮廓线
血量显示
调试信息
着色风格
场景分辨率
白天
黄昏
夜晚
晴天
雨
雪
键位绑定
总HUD
捕获鼠标
选择物体
全场PBR
全场Gooch
全场Blinn
前进
后退
左移
右移
攻击
跳跃
跑步
蹲伏
暂停
第波
：（）
)MANIFEST";

} // namespace game
