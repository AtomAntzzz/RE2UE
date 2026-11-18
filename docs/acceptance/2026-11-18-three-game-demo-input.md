# 三作主角演示的可见键鼠操作

2026-11-18 在 G004 的 UE 5.8.4 正常渲染窗口（PID 33540）依次打开三张已保存的 L_PlayerDemo，进入编辑器内游玩（PIE）。每张关卡均由第一个玩家控制器接管对应角色。测试结束时已退出游玩，编辑器中待保存的关卡和内容包均为零。

## 桌面键鼠

聚焦游戏视口，从桌面发送 Q、方向键位和鼠标横向拖动，逐帧读取角色坐标、朝向、速度和姿态。三作的角色与动画实例均随 Q 切换 WeaponMode，鼠标都改变了玩家控制器的水平朝向。三作均测到键盘短按造成的实际位移。表中的速度是短按期间测到的峰值，单位为厘米/秒。

| 演示 | 桌面短按时捕获的输入状态 | 峰值速度 | 证据 |
| --- | --- | ---: | --- |
| 荒野 | 前进、慢走，慢走速度上限变为 150 | 24.21 | [画面](evidence/2026-11-18-browser-interaction/wilds-demo.jpg) · [采样](evidence/2026-11-18-browser-interaction/mhwilds-demo.json) |
| 鬼武者 | 向右 | 21.45 | [画面](evidence/2026-11-18-browser-interaction/oni-demo.jpg) · [采样](evidence/2026-11-18-browser-interaction/onimusha-demo.json) |
| PRAGMATA | 向左 | 37.00 | [画面](evidence/2026-11-18-browser-interaction/prag-demo.jpg) · [采样](evidence/2026-11-18-browser-interaction/pragmata-demo.json) |

桌面工具以短按发送按键，按下与释放有时发生在同一帧。采样文件中 `beforeEngineHeldKeys` 保存持续按键测试前的结果；荒野另有 `secondDesktopOnlyTrial` 记录一次独立的桌面键鼠测试。

## 持续按键

在同三张可见关卡中使用 UE 的 `Input.+key` 和 `Input.-key` 控制按下与松开，逐帧记录实际受控角色。按 W，随后依次加左 Shift、左 Ctrl，再分别按 A、S、D、Space。四个方向和两个修饰键都在三作角色蓝图中出现，速度上限均依次记录到 350、600、150 厘米/秒，实际最高水平速度均达 600 厘米/秒。三次起跳前的角色高度约 92.15 厘米，最高约 219.70 厘米，相差约 127.55 厘米。

荒野与鬼武者两张关卡当前只显示身体组件，画面中缺少头部。三张关卡都显示一项灯光待构建提示。本次验收覆盖演示关卡的控制输入；角色部件装配、原作动作还原和最终灯光效果仍应按各自证据评估。
