# Burst Lite 2.0 · 把现有物体变成可破碎物件

保留现有 Actor、静态网格和蓝图父类。可以在关卡里批量添加破碎组件，也可以在武器命中时直接用一个蓝图节点触发。默认模式把碎片合成一个网格批次，运动由 GPU 驱动。

## 安装

1. 关闭目标工程，将本仓库 `Plugins` 下的 `BurstLite` 文件夹放入项目的 `Plugins`，确认有 `Plugins/BurstLite/BurstLite.uplugin`。保留文件夹名，以保持 `/BurstLite/` 的资产引用。
2. 启用 **Burst Lite** 和引擎自带的 **Procedural Mesh Component**，使用对应工具链编译目标工程后重启编辑器。已验证 UE 5.9.0 Win64 编辑器 BuildId `61469031`，其他 UE 版本可能需要适配。
3. 第一次体验可以在内容浏览器打开“显示插件内容”，拖入 `/BurstLite/Examples/BP_BurstAny`。它的父类是普通 `Actor`，更换 `SubjectMesh` 就能换模型。额外提供[参数化窗玻璃与花瓶](Props.md)两个专用蓝图。

## 给现有物体加效果

| 从哪里接入 | 操作 |
|---|---|
| 已摆好的关卡 | 在编辑状态选中一个或多个 Actor，右键 **Burst Lite · 应用爆炸破碎**，选择预设。原来已有组件时更新预设，保留其他设置。可用 Ctrl+Z 撤销，确认效果后保存关卡 |
| 会重复生成的蓝图 | 打开 Actor 蓝图，添加 **Burst Lite Fracture** 组件，设置 **Pattern**，编译、保存。所有新实例继承这些设置 |
| 运行中临时选中的物体 | 在蓝图中调用 **Explode Actor**，把 Actor 引用接到 Target。它会查找或创建组件，以整体包围盒中心为爆心 |
| 锤头扫掠、武器射线 | 把命中结果接入 **Explode Hit**。传锤头或弹丸的前进方向。Direction 为零时优先使用射线方向，其次取负命中法线。勾选 **Only Hit Part** 可只击碎命中的部件 |
| 希望先调参数 | **Get or Add Burst Lite → 设置 Pattern、Finish 等 → Strike**。World Hit 和 World Direction 使用世界坐标。也可以调用 **Explode at Center** |

**不用接线就能试**　给关卡里的物体添加组件，进入编辑器的 **Simulate**。选中模拟实例的 Burst Lite Fracture 组件，点击 **试爆或复原 / Test or Reset**。再次点击可复原。若已看不到外壳，从世界大纲中重新选中 Actor。试爆只作用在运行中的实例，返回编辑模式后不会保留破坏状态。

**用蓝图验证**　将任意静态网格拖进关卡并选中它。在关卡蓝图中创建该 Actor 的引用。按键事件接 **Explode Actor**，Pattern 选 **Blast**，Strength 设 1，Seed 设 17。把首次成功调用返回的组件存为变量，另一按键对该变量调用 **Rearm**。按 Play 测试。调用失败返回空引用，先用 Is Valid 检查。已有组件若希望沿用编辑器预设，调用组件自身的 **Strike Hit** 或 **Explode at Center**，库函数会使用传入的 Pattern。

**已有伤害系统**　手动或右键添加的组件默认监听普通、点和径向伤害。单次实际伤害达到 `Damage Threshold`（默认 1）即触发，按 `Damage Strength` 和 `Damage Seed` 播放。确保 Actor 允许接收伤害。点伤害保留命中点和射击方向，径向冲击从爆心向外。普通伤害使用整体中心。若要累计生命值，关闭 `Break on Damage`，在自己的逻辑判定耐久耗尽时调用 Strike。仅发生碰撞或射线命中时，要明确调用破碎节点或发送伤害。

**用碰撞直接击碎**　在组件上启用 `Break on Hit`。物理模拟需要在物体的碰撞设置中打开 Simulation Generates Hit Events，移动扫掠需要实际产生阻挡命中。默认法向冲量至少 3,500 kg·cm/s 或沿接触法线的相对速度至少 350 cm/s 时触发。单项填 0 可停用对应判据。物体初始重叠不触发。沿用 Damage Strength 和 Damage Seed。没有物理冲量且 Actor 不提供速度的手动位移，请显式用 **Strike** 传入接触点和方向。

## 五种预设

| Pattern | 动作和适用对象 | 起始建议 |
|---|---|---|
| Blast 径向爆散 | 重块向四方抛起，命中点喷出高速细屑。箱子、石块、能量冲击 | Strength 1，Spread Scale 1.15 |
| Shatter 脆性炸裂 | 落点附近密集切碎，向外延迟扩散并伴随少量反喷。玻璃、玉石、硬壳 | 锤击传工具速度方向。薄片可开 Translucent Shards |
| Pierce 定向贯穿 | 入射侧细屑回喷，出口碎片沿入射方向加速。弹击陶瓷、靶板 | Axial Scale 1.3，Spread Scale 0.85 |
| Splinter 顺纹劈裂 | 大部分切面平行纤维，夹杂少量横断。木板、灯笼 | Grain Axis 使用物体局部轴，例如沿 Y 轴设 (0,1,0) |
| Lift 上升消散 | 自上而下剥离，带切向旋转向上抛起。机关、魔法道具 | Extra Lift 40，Delay Scale 1.15 |

`Strength` 须大于 0，内部限制为 0.15–2.5。`Tuning` 可分别调轴向速度、横向速度、旋转、起飞时差、竖直初速度和附加闪光。`Lifetime` 默认 2.1 秒。光效与粉尘在附加网格段合并绘制。`Impact Sound` 默认为空，可接自己的 SoundBase。相同网格、变换、落点、入射方向、档位、参数和种子可用于重放。

## 只破坏该破坏的部分

- 默认收集该 Actor 上可见的网格组件。设置 `Source Tag` 只收集具有此**组件标签**的部件。给要保留的框架、底座或附件添加 `BurstIgnore`。要收集 Child Actor Component 中的网格，打开 `Include Child Actors`。
- **Strike Part** 指定一个 Primitive Component。ISM / HISM 必须尽量提供 `Hit.Item`，蓝图 **Explode Hit** 和 **Strike Hit** 会自动传递。只遮蔽命中的一项，保持相邻索引。没有 Item 时，最多查找 4,096 项中最近的非零缩放实例。大批植被请优先传 Item。一个组件可连续击碎不同部件或实例，整件破碎后需要先 Rearm。
- 默认立即关闭选中网格的碰撞并在提交碎片时隐藏外壳。后台切割时普通网格会保留到主碎片就绪，独立的角色胶囊、触发体、AI 和移动逻辑仍由玩法管理。仅想叠加飞屑时，将 `Hide Source` 与 `Disable Source Collision` 同时关闭。实例通过零缩放遮蔽，不独立切换整个 ISM 的碰撞。破碎到复原之间请勿重排实例索引。
- `On Broken` 在每次逻辑破坏时触发一次。`Get Last Report → Burst → Outcome` 为 Played 表示已生成视觉。预算不足、过远、独立服务器等也会执行已配置的隐藏、碰撞切换和通知。游戏伤害与掉落应由自己的逻辑决定。
- `Set Playback(0.10, 0)` 定格最近一次飞散，`Set Playback(Get Age(), 1)` 继续。`Finish Burst` 清除该组件的所有特效并保持破坏状态。`Rearm` 同时复原全部命中部件及其可恢复的可见性和碰撞状态，不回滚角色状态、刚体历史或已经被删除的源对象。飞散挂在世界中，删除源 Actor 后仍能完成。

## 网格、材质与打包

| 数据来源 | 命中时的处理 |
|---|---|
| Static Mesh、Spline Mesh | 优先使用组件上保存的静态快照。也可现场从 CPU 可读的驻留 LOD 采样。样条网格应用各切片的变形 |
| ISM、HISM | 使用单个实例的世界变换，按该实例的原静态网格处理 |
| Procedural Mesh、Dynamic Mesh | 读取当前可见的程序化网格段或运行时动态三角形。超预算时尝试简化或降级 |
| Skinned Mesh、Skeletal Mesh | 在索引、顶点和蒙皮权重可读时取当前骨骼姿态。否则使用物理资产或骨段近似，最后回退到包围盒。布料、形变目标和材质位移不参与还原 |
| 其他 Primitive、没有模型的 Actor | 有有效范围时生成近似外形，没有可读取外壳时以 `Fallback Size` 在 Actor 原点生成效果。没有网格的对象由玩法处理其逻辑与生命周期 |

**如何在打包后保留形状**　静态资产启用 `Allow CPU Access` 会保留额外 CPU 数据。若希望不改原资产，可在编辑器挂载组件后用 **Bake Sources**，检查 `Baked Mesh Count`，然后保存关卡或蓝图。默认 `Bake on Save` 开启，只烘焙网格快照，切面仍在命中时生成。临时运行时添加的组件没有编辑器快照。大批量相同资产可共享启用 CPU 访问的网格，关闭自动烘焙并执行 **Clear Baked Sources**，避免在每个实例上存储快照。重新导入或替换源模型后再烘焙。

- 单个组件最多保存 24 个不同的静态网格，合计 24,000 个输入三角形，每个最多 8,000 个。过密网格优先取较低 LOD，再尝试顶点聚类。每个事件最多逐一读取 32 个部件，超过时使用组合包围盒。简化可能影响薄面和 UV 接缝。需要精确轮廓时给模型准备合适的低 LOD。
- 运行时无法取得顶点时，静态物体尝试碰撞三角形或简单碰撞形状，再回退到包围盒。`Get Last Report` 中的 `Source`、`Read Meshes`、`Proxy Meshes`、`Simplified` 和 `Source Triangles` 可以区分实际数据来源。对 Nanite 模型只使用可读的普通回退数据，不读取 GPU 集群。未对每一种自定义渲染组件验证。
- 默认 **GPU** 结合顶点色、材质向量参数及 `Tint` 生成碎片颜色。优先查 `Color Parameter`，随后尝试 BaseColor、Color、Tint 等。不采样原贴图。脆性炸裂默认不透明，可在标准和特写档启用 `Translucent Shards`，多层外壳建议保持关闭。
- **Original** 把可读取的源材质、UV0、顶点法线和颜色传给程序化外壳，并由 CPU 按材质批量更新位置。切面、细屑、闪光仍走 GPU。标准档最多保留 4 组原材质，精简和特写分别为 2 和 6 组。代理几何、超出组数的材质使用统一着色。依赖额外 UV、实例自定义数据、骨骼、WPO、原对象坐标或特殊材质域的外观可能变化。
- 将插件内容保留在原目录。若仅通过字符串动态加载，打包时可在 **Additional Asset Directories to Cook** 添加 `/BurstLite/Art` 以及用到的 `/BurstLite/Examples`。自带两个专用蓝图和通用蓝图均可独立加载，无需 BreakLab 主模块。

## 性能与边界

| Detail | 输入三角形上限 | Blast 主体上限 + 细屑 | Shatter | Pierce | Splinter | Lift |
|---|---:|---:|---:|---:|---:|---:|
| Economy | 770 | 10 + 8 | 16 + 14 | 12 + 12 | 12 + 9 | 16 + 10 |
| Balanced | 2,350 | 22 + 25 | 34 + 43 | 26 + 36 | 27 + 29 | 36 + 34 |
| Close Up | 7,200 | 42 + 51 | 60 + 76 | 44 + 68 | 48 + 55 | 64 + 64 |

`Piece Limit` 单独限制主体数量，0 表示沿用预设。裁切还受几何复杂度约束，实际数量可能更少。默认 `Cull Distance` 为 3,500 cm。距离超过其 35% 时最多使用标准，超过 65% 时使用精简，超出范围时跳过视觉。设为 0 禁用。每个世界内通用组件和专用物件共享 `Burst Lite Budget`，默认最多同时 6 组、600 个主体和细屑、每帧启动 4 组。用 `Set Limits` 修改上限，过载时先降档，再省略视觉。暂停仍占预算。

精简档默认 1 个网格段，另两档可额外启用 1 个闪光和粉尘段。每个获准的通用事件生成一个临时 Actor。默认 GPU 飞散无逐帧游戏线程模拟，无逐片 Actor、碰撞与 Chaos 刚体。游戏线程负责读取源网格、切换原件状态和提交网格。默认启用 `Async Build`，GPU 模式且输入达到 384 个三角形时将切割和碎片组装交给工作线程。精简档省去闪光，后台工作完成后提交碎片。小物件、关闭后台、保留原材质或不支持多线程时走同步路径。弱设备优先用 Economy、关闭透明并控制每帧启动数。`Original` 更适合近景少量物件。

`On Broken` 可立即处理玩法。若 `Get Last Report → Building` 为真，主体数量和网格段尚未结算。监听 `On Fragments Ready` 获取最近一次已提交事件的完整报告，或稍后再读取。`Geometry Ms` 记录切割与组装耗时，`Commit Ms` 记录网格提交，`Ready Ms` 包含任务等待时间。后台可减少游戏线程阻塞，主体可能晚一帧或数帧出现。立即复原会等待已经开始的切割完成。需同帧访问全部几何数据时关闭 `Async Build`。

默认向下做一次可见性射线检测承接面。未命中时，以物体底部下方 `Floor Depth` 厘米为水平面。重力、旋转、两次反弹和消退由解析运动计算。墙面、斜坡、其他碎片和角色不会阻挡飞片。切面针对视觉效果，开口、非流形和嵌套模型不保证生成密闭实体。大世界坐标先减局部原点再计算，飞散脱离原物体，未继承原刚体惯性。多人游戏请在服务端判定破坏，在客户端同步触发和破坏状态，插件未实现自动网络复制。

## C++ 示例

调用模块的 `Build.cs` 加入 `"BurstLite"`。下面的函数接收已有武器射线命中，只处理标记为 Breakable 的 Actor，避免武器对场景中所有物体生效。该标签是此示例的玩法选择，插件本身不要求。

```cpp
#include "BurstLiteComponent.h"

UBurstLiteComponent* BreakFromWeapon(const FHitResult& Hit, int32 Seed)
{
    AActor* Target = Hit.GetActor();
    if (!IsValid(Target) || !Target->ActorHasTag(TEXT("Breakable")))
        return nullptr;
    const FVector Dir = (Hit.TraceEnd - Hit.TraceStart).GetSafeNormal();
    return UBurstLiteLibrary::ExplodeHit(Hit, Dir, EBurstPattern::Pierce, 1.1f, Seed, true);
}
```

如果希望保留组件已设的风格，改为获取 `UBurstLiteLibrary::GetOrAddBurstLite(Target)`，判空后调用 `FX->StrikeHit(Hit, Dir, 1.1f, Seed, true)`。公共接口在 [BurstLiteComponent.h](Source/BurstLite/Public/BurstLiteComponent.h)，预算接口在 [BurstLiteBudget.h](Source/BurstLite/Public/BurstLiteBudget.h)。
