# 三游戏 MDF 结构接入（2026-11-17）

本轮只完成 B06 的 MDF 字段读取，不代表任一游戏完整接入或材质效果验收。

## 变更与证据

鬼武者 MDF51 的104字节记录、贴图计数+4及指针字段+4，与 DD2/PRAGMATA MDF51 的108字节记录不同。读取器根据第一贴图表恰在完整记录数组之后这一结构约定区分两种布局；两者都不匹配或同时匹配明确拒绝。没有使用游戏目录名猜格式，没有解析失败后静默改用另一版本。

独立 Python struct 头部检查：鬼武者6279/6279唯一匹配104；PRAGMATA13032/13032唯一匹配108；MHW9863/9863唯一匹配100。这里仅是布局判别，不是全文件解析通过率。

固定种子20261117，每游戏10个随机 MDF，C++实际读取总30项：30完整可读、0降级、0失败、0未执行。每个材质的名称、Master、flags、全部贴图槽/引用、全部参数名/分量/浮点值均与独立Python字节读取逐项一致。适配前同一集合鬼武者10/10失败，其余20通过。当前DD2的 `RE2UE.Formats.CurrentDD2Materials` 回归通过。LiveCoding编译成功，实际Editor Automation日志2026-11-17 02:08:13 UTC记录两项测试成功。

证据位于本次会话work：`baseline-results.json`、`mdf-representative.json`、`mdf-representative.json.results.json`、`mdf_oracle.py`。仓库可复现读取脚本为 `scripts/mdf_field_oracle.py MANIFEST OUTPUT`。源文件只读；该集合不等于安装最新build全库。引擎测试 `RE2UE.MultiGame.Readers` 从 `RE2UE_TEST_MULTIGAME_MANIFEST` 读取样本及独立期望值。

## 未闭合项与更新

2026-11-17 03:40:50 UTC补充：荒野全库调查发现4份MDF45含非零参数标志。24字节属性记录的+20是uint16分量数，+22是独立uint16标志；此前作为uint32读取把1个分量误认65537个。按真实字节与NSACloud `modules/mdf/file_re_mdf.py` 的独立字段定义修正，保留值块边界与有限数校验；未知标志不推断shader含义。4份真实失败样本修复前0/4可读，修复后4/4通过全部材质字段独立核对，清单为会话work的 `mdf-flags-oracle.json`。这是已支持属性记录的纯修错，交付能力无变化，标准无需再次提升。

本项未执行材质实导、保存重载、RHI shader与视觉检查；TEX、通道语义、MR/MI父链另行交付。不会自动更新已有资产，最终材质接入后需Override重导或新目录。标准R3提升B06同后缀异布局识别和逐字段核对要求；三个游戏支持页继续保留全部B01–B13欠账。
