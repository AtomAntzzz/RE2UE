# DD2 SCN 灯光接入

适用：当前 DD2 解包库，SCN21 / RSZ16，UE 5.8.4，G004。用户要求接入灯光，玩法暂不实现。

## 实现范围

| 源组件 | UE 结果 |
| --- | --- |
| via.render.PointLight | UPointLightComponent |
| via.render.SpotLight | USpotLightComponent |
| via.render.ProjectionSpotLight | USpotLightComponent，提示未导入投影贴图 |
| via.render.DirectionalLight | UDirectionalLightComponent，静态近似 |

组件附着在原场景节点下，可在 UE 详情面板直接编辑，使用 Movable，不要求先烘焙灯光。保留父子层级、开关、节点/父节点隐藏、RGB、强度、单位、色温开关与温度、间接光强度、镜面强度和阴影开关。源模型及其他节点继续导入。无效参数只跳过对应灯光并报告，不阻止整个 SCN。

点光/聚光使用 ReferenceEffectiveRange × 100 作为厘米衰减范围，SourceRadius × 100 作为光源半径。组件不继承节点缩放来改变光源大小，但位置仍正常受父节点缩放和旋转影响。UE 灯光沿局部 +X 发光，源 +Z 在当前坐标基下为 UE +Y，故聚光组件相对节点绕 Z 转 90°。

RE LightPowerUnitType 为 Lumen=0、Candela=1、None=2，显式映射到 UE 枚举，不能直接转换枚举序号。无单位值原样写入 UE Unitless，但两引擎的亮度不保证一致。HDR RGB 先按最大通道归一化，再把该倍率乘入强度，避免 UE 的 8 位 LightColor 截掉大于 1 的颜色值。

## 明确的近似和未支持项

- 聚光采用外半锥角 `clamp(Cone/2, .001, 89)`、内半锥角 `outer*(1-clamp(Spread/100,0,1))`。这是可编辑的初步近似，尚未通过游戏内光斑对照确认 Cone/Spread 的完整语义；源边缘 Falloff 未重建。
- 方向光 v26 字段在 dump 中没有正式名字。当前根据样本解释为“世界坐标中朝向太阳的向量”，转换坐标并取反作为 UE 射线方向；该正负号和世界/局部空间解释仍属推断。测试证明字段值、映射和保存一致，不证明与游戏运行时完全一致。
- RGB 暂按线性输入写入；RE 色彩空间、无单位亮度、方向光强度到 UE Lux 的绝对校准尚未完成。自定义距离衰减用 UE 衰减方式与参考范围近似。UE 会将镜面强度限制在自己的有效范围。
- IES 配光、投影贴图、阴影投影、烘焙阴影树、特殊照明对象/通道、特殊阴影参数未还原。相关可识别情况有导入提示。
- 天气、时间、过场和玩法控制器不重建。文件保存的 Enabled/Draw 不一定等于游戏运行中的最终状态，多个场景或过场的灯光可能同时出现。没有以性能为由私自关闭源灯光或阴影。

## 来源与独立调查

字段来自已用于 SCN 解析的 REasy DD2 dump 与仓库 `Config/RSZ/DD2Scene.json`，未盲换 schema。单位枚举见 [REasy d146091 的 DD2 枚举](https://github.com/kagenocookie/REasy/blob/d146091c39879384d37e688f0e0259252b31ae90/resources/data/enums/dd2_enums.json)。UE 单位含义见 [Epic 物理光照单位](https://dev.epicgames.com/documentation/unreal-engine/using-physical-lighting-units-in-unreal-engine?lang=en-US)。运行时可编辑属性另对照 [RELit](https://github.com/originalnicodr/RELit/blob/main/RELit.lua)，它并未提供本轮未知参数的精确跨引擎换算。

独立 Python 解码 798 个带灯光的源 SCN，统计 19,391 个灯光组件：9,945 点光、9,431 聚光、13 投影聚光、2 方向光。局部光中 19,387 个使用 None、2 个使用 Candela，没有真实 Lumen 样本；Lumen 映射用输入变体覆盖。源文件组件计数不等于展开嵌套引用后的实例数。

## 验证

- 旧版失败复现：真实 `event/cutscene/cs/cs2900/flow/fl00/append.scn.21` 有 1 个点光，旧导入得到 0 个原生灯光。新增测试确实先失败。
- 新版全库读取：53,345/53,345 SCN 可读，19,391/19,391 灯光保留，0 个无效灯光跳过，0 个文件读取失败。调查输出 `Saved/scn-lights-survey.json`。
- 实导与既有场景回归：7/7 通过，其中 2 项带故意缺依赖/贴图的预期警告，0 失败。`Saved/scn-lights-green.json`。灯光参数测试包括三种单位、HDR、4500 K、开关、阴影、父级隐藏、绝对光源缩放；实际输入变体包括未知单位和 NaN，确认保留场景、报告并跳过无效灯光。
- 真实入口包含上述点光、`cs0301/flow/fl00/light.scn` 的 1 个聚光、`editdata/lightcommon.scn` 的 751 个展开灯光（包含方向光及三份子场景）、`appsystem/gui/scene/saveselect/light.scn` 的 29 个聚光和 1 个投影聚光。四个入口实际生成 783 个灯光，另有 4 个合成参数变体。
- 完整 `appdata/contents.scn.21` 覆盖导入通过：37,067 节点、9,840 模型组件、3,676 灯光；646/646 模型绑定准备成功，0 失败，2,377 个纹理引用。输出 `/Game/RE2UEAcceptance/SCNContents/L_contents`；灯光为 3,188 点光、487 聚光、1 投影聚光。NullRHI 进程物理内存峰值 19,282.5 MiB，不代表正常渲染编辑器的内存峰值。证据 `Saved/scn-lights-contents.json` 及 G004 `Saved/RE2UE/SCNContents/summary.txt`。
- 独立进程运行 `SceneContentsReload.Real`、`SceneLightsReload.Real`、`SceneReload.SavedMaps`，3/3 通过、0 警告、0 失败。检查根关卡 3,676 个灯光，以及代表关卡/参数变体的数量、附着、方向、单位、温度和可见性。证据 `Saved/scn-lights-reload.json`。
- 正常 RHI 编辑器 PID 65944 实际载入代表聚光灯；原生详情面板显示 Spot Light Component、Movable、Intensity 96166.40625、Unitless、3000 cm、内外锥角 16.25°/32.5°。另存 `/Game/RE2UEAcceptance/SCNLights/L_LightPreview`，仅增加平面和球体作照明接收面，源灯光参数保持不变。Lit 视口实测：开启时有暖色光斑并照亮球体；关闭后黑暗；恢复后重新照亮。最终灯光已恢复开启，地图无未保存修改。该图是功能验收图，不是原游戏画面对照。完整根关卡本轮做了无界面导入/重载，没有宣称全场景逐灯视觉校准。
- 编辑器由原生 Explorer 启动，确认 DD2/MHWILDS 库文件句柄没有 AppData 重定向。Development 完整编译、本地化生成和 `git diff --check` 均通过。新增 8 条灯光提示及已有 14 条未入目录的场景/骨骼提示已编译中英文资源；既有翻译没有改写。独立代码审查建议已处理。

结构读取与生成通过不等于完整画面还原；上述所有灯光仍受近似范围限制。全库灯光读取失败数为 0，真实实导入口及根场景的灯光生成/重载失败数为 0。全库全部 SCN 的关卡生成与游戏内光照对照未执行。汇总见 [证据摘要](evidence/2026-11-13-scn-lights.json)。

## 更新旧关卡

重新加载编译后的插件后，导入原 SCN 并启用 Override 才会重建旧关卡的灯光。先离开该目标关卡，或者使用新的导入目录。Reload 只刷新资源库，不重建已经导入的关卡。源文件和 `.reassetlib` 不需要为本次灯光支持重新提取。

个人 skill 的 DD2 参考同步更新；它在仓库外，不包含在项目 Git 提交中。
