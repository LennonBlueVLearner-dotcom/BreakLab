# 余震 · 冲击破碎试验场

**Burst Lite 2.0** 可以直接给关卡中的 Actor 添加破碎效果。选中一个或多个物体，右键 **Burst Lite · 应用爆炸破碎**，选择预设。进入 **Simulate**，在组件上按 **试爆或复原** 预览，再按一次恢复。也可以在武器蓝图中把射线命中结果直接接到 **Explode Hit**。

**[20 秒通用效果](Results/BurstObjects.mp4)　·　[锤击玻璃与子弹击瓷](Results/BreakLab.mp4)　·　[接入说明与代码](Plugins/BurstLite/README.md)　·　[实测数据](Results/Universal/Data/README.md)　·　[试玩操作](Docs/试玩说明.md)**

| 脆性炸裂 · 锤击镶金玉环 | 定向贯穿 · 弹击木箱 |
|---|---|
| ![玉环在命中点附近炸裂](Results/Universal/Screens/U10-Jade.png) | ![沿弹道扯开的木箱](Results/Universal/Screens/U05-Pierce.png) |

| 顺纹劈裂 · 保留原材质 | 径向爆散 · 多组件物件 |
|---|---|
| ![灯笼拆成条片并翻转](Results/Universal/Screens/U13-LanternSplit.png) | ![四个部件从同一个爆心飞出](Results/Universal/Screens/U16-AssemblyBurst.png) |

## 从源码启动

在 Windows x64 上准备 UE 5.9、匹配的 MSVC 和 Windows SDK。把仓库放在短英文路径，用 PowerShell 7 在 [BreakLab.uproject](BreakLab.uproject) 所在目录运行以下命令。若引擎安装在自定义位置，两条命令都加上 `-Engine "D:\UE_5.9\Engine"` 并替换为实际路径。

```powershell
pwsh -NoProfile -File ./Tools/Lab.ps1 -Mode Build
pwsh -NoProfile -File ./Tools/Lab.ps1 -Mode Run
```

编译完成后，也可以打开工程并按 **Play**。[场景代码](Source/BreakLab) 在运行时创建试验场。更多步骤见[构建与复测](Docs/构建与复测.md)。

## 试玩

- 按 **4** 进入通用物件。按 **Z** 换木箱、玉环、灯笼或组合摆件。按 **E** 轮换径向爆散、脆性炸裂、定向贯穿、顺纹劈裂和上升消散。按 **M** 比较 GPU 碎片着色和保留原材质。
- 左键点物体或按空格。用 **F** 重放上次落点和种子，按 **R** 复原。滚轮改变力度，**Q** 切档，**F1** 看生成时间与预算。按 **S** 慢放，**P** 暂停，拖时间轴或按左右方向键逐帧查看，**A / D** 绕到侧面，**K** 开关镜头反馈。
- 按 **1** 锤击玻璃，**2** 射击花瓶，**3** 测试 12 个物件并发。完整键位见[试玩说明](Docs/试玩说明.md)。

## 用在自己的项目中

[BurstLite](Plugins/BurstLite) 包含 [C++ 源码](Plugins/BurstLite/Source)、[材质与示例蓝图](Plugins/BurstLite/Content)和 [HLSL](Plugins/BurstLite/MaterialSource)。仅使用插件时，无需复制试验场的游戏模块。

1. 关闭目标项目的编辑器，将本仓库 `Plugins` 下的 `BurstLite` 文件夹放进 `<项目>\Plugins`，确认文件路径为 `Plugins\BurstLite\BurstLite.uplugin`。启用 Burst Lite 和引擎自带的 Procedural Mesh Component，编译目标项目的 Development Editor 后重新打开工程。其他引擎版本可能需要适配。
2. 要批量设置关卡里的实例，使用右键菜单。要让每个新生成的物体都可破坏，给现有 Actor 蓝图添加 **Burst Lite Fracture**。运行时可调用 **Explode Actor** 或 **Explode Hit**。在 **Explode Hit** 上勾选 Only Hit Part 可单独破坏命中部件。
3. 已有伤害系统可直接使用点伤害或径向伤害。需要真实碰撞触发时，开启 Break on Hit，在原物体上设置阻挡和命中事件。需要在打包后保留复杂轮廓时，保存组件的网格快照，或为合适的静态模型启用 Allow CPU Access。
4. 打开插件内容中的 `BP_BurstAny` 即可查看用普通 Actor 组装的示例，替换 SubjectMesh 能换模型。`BP_BurstWindow` 和 `BP_BurstVase` 提供按专门形状切分的玻璃与瓷器，详见[专用物件说明](Plugins/BurstLite/Props.md)。

更多选项见[通用组件接入与边界](Plugins/BurstLite/README.md)。

## 运行成本

UE 5.9.0，Win64 Development，Core Ultra 9 275HX，Intel 核显，D3D11，1280 × 720 离屏。径向爆散标准档，每组 32 轮，去掉前 2 轮，保留 30 次命中，每次取 24 个连续帧间隔。下表单位均为毫秒。

| 物体 | 默认后台触发中位 | 默认后台触发 P95 | 主碎片就绪 P95 | 同步触发中位 | 保留原材质触发中位 |
|---|---:|---:|---:|---:|---:|
| 封印木箱 | 0.569 | 2.449 | 7.814 | 1.818 | 2.062 |
| 镶金玉环 | 0.844 | 1.637 | 8.554 | 4.046 | 4.204 |
| 朱红灯笼 | 0.547 | 1.488 | 8.705 | 2.450 | 2.761 |
| 组合摆件 | 0.921 | 3.206 | 7.307 | 3.693 | 3.999 |

**触发**计量游戏线程调用 Strike 的时间。默认 GPU 模式在输入达到 384 个三角形且支持多线程时把切割与拼装交给工作线程。**就绪**从请求算到主碎片提交，包含任务调度和等待。普通网格先关闭碰撞，到主碎片就绪再切走原外壳。闪光层在允许的档位可先播放。需要立即取得完整切面数据时关闭 Async Build。保留原材质模式在游戏线程按材质组更新外壳，成本更高。

性能数据只对应本机示例，不等于目标游戏中的帧率。可查阅[通用物件的原始数据与对照](Results/Universal/Data/README.md)。另外保留了[专用窗瓶的早期基准](Results/Data/README.md)和[第一轮记录](Results/FirstPass/README.md)，用于对照。

## 表现与限制

- 普通网格按实际命中点、入射方向、原有接缝和预设切面生成碎片。支持静态、样条、实例、程序化、动态网格，以及具备可读数据的骨骼姿态。对缺乏数据或超出预算的物体会尝试低 LOD、简化、碰撞、骨段或包围盒。无网格物体可按指定范围播放近似效果，不能凭空还原原始外形。
- 每个获准的通用事件对应一个临时 Actor，默认使用一至两个网格段，无逐片刚体或逐片 Tick。每个 World 共享 6 组、600 片、每帧启动 4 组的默认上限。预算不足时可降档或仅执行逻辑破坏。默认 GPU 路径使用顶点色与颜色参数，纹理外观可选 Original。
- 飞片支持旋转、重力、水平面反弹和清理。墙体、角色、斜坡和其他碎片不参与逐片碰撞。玩法伤害、角色控制和联机同步由项目处理。示例静音，可给 Impact Sound 接入已有资源。只在本机 Win64 环境验证，尚未验证移动端和主机。详见[破碎设计](Docs/破碎设计.md)。

| 锤击玻璃 · 命中后 74 ms | 子弹击瓷 · 命中后 108 ms |
|---|---|
| ![锤头回弹，破口扩大](Results/Screens/03b-Window.png) | ![蓝釉碎片翻转，露出断口](Results/Screens/12-Porcelain.png) |

## 许可

本项目的原创代码、文档和示例采用 [MIT + NO CLAUDE 1.0](LICENSE)（`LicenseRef-MITNC-1.0`）。再分发时请保留版权声明和许可全文，遵守第 2 条对 Anthropic 等主体的限制。Unreal Engine、引擎资源和第三方内容仍受各自的许可条款约束。
