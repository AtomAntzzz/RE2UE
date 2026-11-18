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

初次键鼠验收时，荒野与鬼武者两张关卡只显示身体组件，画面中缺少头部。三张关卡都显示一项灯光待构建提示。本次验收覆盖演示关卡的控制输入；角色部件装配、原作动作还原和最终灯光效果仍应按各自证据评估。

## 头部装配、灯光与独立重载

G004 中的三张演示关卡已保存。荒野在已验证的猎人服装身体 `ch04_001_0000` 上装配同作可用的猎人脸 `ch00_000_0000`，这是演示选用的一种外观。鬼武者的身体 `ch001_00_00` 使用玩家预制体 `partslist/head/ch001_00_10.pfb.18` 指定的头部。两个头使用各自绑定姿势的 Head 骨对齐身体的同名骨，在关卡中随角色动画移动。PRAGMATA 原有头盔随身体一起显示。三张关卡的方向光、天光均使用动态模式，天光使用日光环境贴图为人物背光面补光。

独立 D3D12 编辑器 PID 75452 逐个重载并进入 PIE，每张关卡都由原角色蓝图接管。通过引擎输入按住 W 采样 45 帧，三作最高速度均为 350 厘米/秒。两个独立头骨的位置同步误差均小于 0.000001 厘米。每个运行世界执行 `DumpUnbuiltLightInteractions`，三次均为 0 盏灯、0 个物体待构建。近照只在该次游玩中临时移动相机。[逐帧测试汇总](evidence/2026-11-18-player-assembly/reload-pie.json) · [引擎日志](evidence/2026-11-18-player-assembly/render-log.txt)

| 游戏 | W 位移 | PIE 游戏视口 | 正面近照 |
| --- | ---: | --- | --- |
| 荒野 | 190.74 cm | [全身](evidence/2026-11-18-player-assembly/MHWILDS-play.jpg) | [脸与衣领](evidence/2026-11-18-player-assembly/MHWILDS-front.jpg) |
| 鬼武者 | 130.15 cm | [全身](evidence/2026-11-18-player-assembly/ONIMUSHA-play.jpg) | [脸与衣领](evidence/2026-11-18-player-assembly/ONIMUSHA-front.jpg) |
| PRAGMATA | 111.44 cm | [全身](evidence/2026-11-18-player-assembly/PRAGMATA-play.jpg) | [头盔](evidence/2026-11-18-player-assembly/PRAGMATA-front.jpg) |

荒野脸部仍偏白，见[材质画面复核第 01 项](2026-11-18-three-game-visual-review.md)。本次只验收演示关卡中的头部与身体随动、灯光和前进操作；动态表情、完整发型与原作衣装搭配仍未验证。

已有 G004 验收资产可在独立编辑器执行 [assemble_player_demos.py](../../scripts/assemble_player_demos.py) 重新装配并保存三张关卡，重新打开即可使用。此次只调整演示关卡，插件的格式支持与交付标准无需变更。
