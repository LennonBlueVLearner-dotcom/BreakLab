# Burst Lite · 参数化玻璃与瓷器

把窗玻璃或空心花瓶拖进关卡，给出世界空间的命中点与冲击方向，就能得到对应的裂纹、飞片和细屑。想给自己的模型添加破碎，请参阅[通用组件与一键触发](README.md)。试验场里的锤子、弹道、镜头、布景和操作面板由示例工程负责。

## 安装和第一次击碎

1. 关闭目标工程的编辑器。解压到 `<工程>/Plugins/`，确认路径是 `Plugins/BurstLite/BurstLite.uplugin`。本插件内容目录挂载在 `/BurstLite/`，请保留文件夹名称。
2. 启用 **Burst Lite** 与引擎自带的 **Procedural Mesh Component**。预编译版对应 Windows x64、UE 5.9.0、编辑器 BuildId `61469031`。其他引擎构建用源码版编译目标工程的 Editor 模块。C++ 工程若需调用 API，在调用模块的 `Build.cs` 中添加依赖 `"BurstLite"`。
3. 在内容浏览器的设置中显示插件内容，搜索 `BP_BurstWindow` 或 `BP_BurstVase`，拖至场景。原点在底面中心，竖直方向为本地 +Z，窗面朝本地 −X。单独的窗框可与玻璃共存，请给射线留出命中玻璃的通道。
4. 快速自检时，在关卡蓝图中引用刚放的物体。接好 **键盘事件 → Strike**，World Hit 接物体位置加世界 Z 方向 70 cm，World Direction 接物体的 Forward Vector，Strength 设 1，Seed 设 17。另一按键调用 **Rearm**。开始游戏后即可试击。例子假定物件直立且未缩放。

已有武器使用 `Apply Point Damage` 或 `Apply Radial Damage` 时，可沿用伤害事件。默认 `Break on Damage` 开启，单次实际伤害达到 `Damage Threshold` 就破碎，默认阈值为 1。点伤害优先按射线求表面，径向伤害从爆心指向物件，普通伤害使用近中心点。按伤害触发时采用 `Damage Seed`，可逐物件调整。每次破碎选一条触发路径，避免一次事件重复调用。

## 按真实落点触发

- 锤击用锤头接触位置与前后帧位移方向。弹击用射线方向或弹体速度。`World Direction` 指向冲击前进方向，直接使用朝外法线会让飞散方向颠倒。
- 射线先通过场景阻挡检测找到候选 Actor。`HitProxy` 是低成本盒体，花瓶颈部两侧也在盒内。需要精确判断时，用 `Aim Ray` 复核轮廓。未命中轮廓时可忽略该盒体并继续查询后方目标。近战扫掠可直接传接触点。
- `Strike` 返回值代表逻辑破坏是否生效。第一次生效就立即关闭盒体、广播一次 `On Broken`。预算不足或太远时仍会破坏，仅 `Report.Outcome == Played` 才有飞散画面。用 `Get Last Report` 查看实时档位、顶点、三角形、网格段以及命中点。

C++ 中的射线调用可直接放在已有武器的命中处理处。`RayStart` 和 `RayEnd` 均为世界坐标。

```cpp
#include "BurstLiteProp.h"

bool TryBreakProp(AActor* Candidate, FVector RayStart, FVector RayEnd, int32 ShotSeed)
{
    ABurstLiteProp* Prop = Cast<ABurstLiteProp>(Candidate);
    const FVector Dir = (RayEnd - RayStart).GetSafeNormal();
    FVector SurfacePoint;
    if (!Prop || !Prop->AimRay(RayStart, Dir, SurfacePoint))
        return false;
    if (FVector::DistSquared(RayStart, SurfacePoint) > FVector::DistSquared(RayStart, RayEnd))
        return false;
    return Prop->Strike(SurfacePoint, Dir, 1.0f, ShotSeed);
}
```

`RayEnd` 应覆盖整条有效射线。若用盒体第一接触点截断射线，曲面可能位于截断点之后。`AimRay` 也支持重放定位，本身不检查已破坏状态。`Strike` 会拒绝重复命中、零能量和无效数值。

## 参数与手感

| 设置 | 作用与推荐起点 |
|---|---|
| Body / Width / Height / Thickness | 平板或旋转瓶身。单位 cm，瓶宽取最大外径。尺寸优先通过属性修改，在运行时改形状后调用 Rearm |
| Floor Depth | 从 Actor 原点往世界 −Z 到承接面的距离。瓶底放在桌面时取 0，窗底离地 90 cm 时取 90 |
| Strength / Seed | 正强度限制到 0.15–2.5。用 1 起步。固定输入和随机种子可复现切片及运动 |
| Tuning · Axial Scale | 调整沿冲击轴的贯穿与回喷速度。细长喷射可从 1.3 起试 |
| Tuning · Spread Scale | 调整垂直冲击轴的扩散。大锤横向炸开可试 1.2 |
| Tuning · Extra Lift | 世界竖直速度增量，单位 cm/s，在总强度之前生效。上扬可试 40 |
| Tuning · Spin Scale / Delay Scale | 自转和分区起飞间隔。Delay 为 0 时同步抛出。可先保留 1，再比较 0.5 和 1.5 |
| Tuning · Accents / Translucent Glass | 分别控制额外闪光、粉尘、短线，以及飞行玻璃的透明层。精简档自动省略附加层，飞片用不透明材质 |
| Lifetime / Impact Sound | 默认 2.1 秒。Impact Sound 可挂自己的 SoundBase，成功播放特效时触发一次，示例默认留空 |

用 `Set Playback(0.09, 0)` 检查破口，用 `Set Playback(Get Age(), 0.2)` 慢放。暂停期间保留预算。`Finish Burst` 立即清场并保持破坏状态，`Rearm` 重新生成完整表面与盒体，正常播放到期或销毁也会归还预算。一次受击后若要重新从头播放，先 Rearm 再以相同参数 Strike。

## 运行预算

| 档位 | 玻璃主体 + 细屑 | 花瓶主体 + 细屑 | 几何段 |
|---|---:|---:|---:|
| Economy 精简 | 30 + 12 | 29 + 10 | 1 |
| Balanced 标准 | 64 + 46 | 61 + 36 | 1 或 2 |
| Close Up 特写 | 132 + 90 | 105 + 76 | 1 或 2 |

`Detail` 是允许的最高档。默认 `Cull Distance` 为 2600 cm，按命中点到最近本地相机的距离计算。超过 35% 最多标准档，超过 65% 用精简档，超过全程省去视觉。设 0 可禁用距离限制。没有本地相机时保留请求档位。

每个 World 由 `UBurstLiteBudget` 共享上限，默认 6 组、600 片主体和细屑、每帧新建 4 组。闪光、粉尘与短线按档位另计。剩余片数不够时逐档降低，若仍超限则省略整组特效。对已有特效降低上限时，会在后续申请中生效。可用世界子系统的 `Set Limits` 和 `Get Counters`，或在 C++ 中这样收紧预算。

```cpp
#include "BurstLiteBudget.h"
#include "Engine/World.h"

void SetBreakBudget(UWorld* World)
{
    if (!World) return;
    if (auto* Budget = World->GetSubsystem<UBurstLiteBudget>())
    {
        FBurstLimits Limits;
        Limits.MaxBursts = 3;
        Limits.MaxPieces = 240;
        Limits.MaxStartsPerFrame = 2;
        Budget->SetLimits(Limits);
    }
}
```

## 两种专用蓝图的接入边界

- 形状为参数化矩形窗和特定旋转瓶型。材质为风格化 Unlit，几何与 GPU 运动数据配套。直接替换为普通静态网格材质会丢失运动。修改 `MaterialSource` 后需在完整工程用 `Tools/Lab.ps1 -Mode Art` 重建材质资产。
- 物件飞散期间保持 Actor 变换固定。碎片使用重力、阻力近似和水平面两次反弹，无逐片刚体、墙面碰撞、导航或碎片伤害。用 `On Broken` 独立处理玩法判定。
- 完整阶段一个盒体，破坏后立即关闭。如和既有道具叠放，需要同步隐藏旧外壳并处理旧碰撞。独立服务器跳过飞散。联机项目需自行同步破坏状态与命中参数。
- 打包时确认引用到对应蓝图和 `/BurstLite/Art` 资产。仅用字符串动态加载的项目可参考试验场的 `Config/DefaultGame.ini`，将 `/BurstLite/Examples` 和 `/BurstLite/Art` 加入始终烘焙目录。
