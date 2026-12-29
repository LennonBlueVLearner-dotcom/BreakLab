"""Validate the engine CSVs and create a small reproducible performance report."""
from __future__ import annotations
import argparse
import csv
import json
import math
import re
import shutil
import statistics as st
from pathlib import Path

BASE = Path(__file__).resolve().parents[1]
NAMES = ["精简", "标准", "特写"]
BODIES = {"window": "玻璃", "vase": "花瓶"}
COUNTS = {"window": [(30,12),(64,46),(132,90)], "vase": [(29,10),(61,36),(105,76)]}

def read(file):
    with file.open(encoding="utf-8-sig", newline="") as stream:
        return list(csv.DictReader(stream))

def percentile(values, p):
    return sorted(values)[math.ceil(len(values) * p) - 1]

def metrics(rows, column):
    data = [float(row[column]) for row in rows]
    assert all(math.isfinite(x) and x >= 0 for x in data), column
    return [round(st.median(data), 4), round(percentile(data, .95), 4)]

def build(work: Path, packed: bool, dest: Path, tag: str):
    out = work / "Output"
    prefix = "Pack" if packed else ""
    dest.mkdir(exist_ok=True, parents=True)
    def file(job, name="data.csv"):
        return out / (prefix + job + tag) / name

    numbers = []
    for job in ("Test", "Soak", "Perf", "Input", "Motion", "Shots"):
        check_path = file(job, "checks.csv")
        rows = read(check_path)
        assert rows and all(x["pass"] == "1" for x in rows), job
        numbers.append((job,len(rows)))
        shutil.copyfile(check_path, dest/(job+"-checks.csv"))
    editor = json.loads((out/"EditorTest"/"index.json").read_text(encoding="utf-8-sig"))
    results = {x["fullTestPath"]:x["state"] for x in editor["tests"]}
    assert len(results)>=3 and all(x=="Success" for x in results.values()),results
    (dest/"Automation.json").write_text(json.dumps(results,indent=2), encoding="utf-8")
    for job in ("Perf","Soak","Motion"):
        shutil.copyfile(file(job),dest/(job+".csv"))
    timings = read(file("Soak"))
    frames = read(file("Perf"))
    assert len(timings)==1500 and len(frames)==3600
    log = (work / (prefix+"Perf"+tag+".log")).read_text(encoding="utf-8-sig",errors="replace")
    cpu = re.search(r"CPU: ([^,]+), GPU:",log)
    gpu = re.search(r'Metadata set : gpu="([^"]+)"',log)
    resx = re.search(r"[-]ResX=(\d+)",log,flags=re.I)
    resy = re.search(r"[-]ResY=(\d+)",log,flags=re.I)
    stamp = re.search(r"\[(20\d{2}\.\d{2}\.\d{2}-\d{2}\.\d{2}\.\d{2})",log)
    meta = dict(target=prefix or "Editor", cpu=cpu.group(1) if cpu else "unknown",
                gpu=gpu.group(1) if gpu else "unknown",size=(resx.group(1)+" × "+resy.group(1)) if resx and resy else "unknown",
                run=stamp.group(1) if stamp else "",checks=dict(numbers))
    lines = ["# 运行成本与验证", "",
       f"本次实测使用 UE 5.9.0 Win64 Development，{meta['cpu']}。独显组使用 {meta['gpu']}，D3D11，{meta['size']} 离屏。"
       "测量会受系统负载、功耗策略和着色器缓存影响。这些数据只代表本机、这版材质和这组相机。",
       "", "## 命中时的 CPU 工作", "",
       "每种物件、每档 250 次，交替命中不同部位，每次重新生成和复原。每组去掉开头 10 次，用剩余 240 次求中位数和第 95 百分位。"
       "以下是游戏线程调用 Strike 的耗时，含预算判断、解除碰撞、切片和提交网格。使用 NullRHI，不含绘制、GPU 执行、声音或下一次复原。"
       "表中的三角形和顶点是各组平均值，包含闪光及短线。", "",
       "| 物件 | 档位 | 大片 + 细屑 | 网格段 | 顶点 | 三角形 | 中位 ms | P95 ms |",
       "|---|---|---:|---:|---:|---:|---:|---:|"]
    cpu_rows = []
    for body in BODIES:
        for tier in range(3):
            allrows=[x for x in timings if x["body"]==body and int(x["tier"])==tier]
            assert [int(x["trial"]) for x in allrows] == list(range(250))
            rows = allrows[10:]
            n,c = COUNTS[body][tier]
            sec = 1 if tier==0 else 2
            assert all((int(x["pieces"]),int(x["chips"]),int(x["sections"]))==(n,c,sec) for x in rows)
            v,tri = (round(st.mean(int(x[k]) for x in rows)) for k in ("vertices","triangles"))
            med,tail = metrics(rows,"strike_us")
            cpu_rows.append(dict(body=body,tier=tier,pieces=n,chips=c,sections=sec,vertices=v,triangles=tri,
                                 strike_us=[med,tail],reset_us=metrics(rows,"rearm_us")))
            lines.append(f"| {BODIES[body]} | {NAMES[tier]} | {n} + {c} | {sec} | {v:,} | {tri:,} | {med/1e3:.3f} | {tail/1e3:.3f} |")
    lines.extend(["", "## 绘制中的整帧开销", "",
        "同一个场景和机位，隐藏 HUD、关闭震动。每类 3 轮，第二轮倒序，每次 210 帧并丢掉开头 60 帧，最后每类保留 450 帧。"
        "按固定 1/60 秒模拟步长、0.135 倍特效速度取样，让飞散段持续足够久。整帧时间使用真实墙钟测量，包含环境和引擎开销。"
        "RHI 的全帧 GPU 读数可能有延迟。各线程能并行，不能把各列简单相加。", "",
        "| 物件 | 状态 | 整帧中位 ms | 整帧 P95 ms | 游戏线程中位 ms | 渲染线程中位 ms | GPU 中位 ms | 全帧绘制调用中位 |",
        "|---|---|---:|---:|---:|---:|---:|---:|"])
    gpu_rows=[]
    for k in range(8):
        parts=[x for x in frames if int(x["case"])==k]
        assert len(parts)==450 and all(len([x for x in parts if int(x["pass"])==j])==150 for j in range(3))
        body = ("window","vase")[k//4]
        tier=k%4-1
        expected = sum(COUNTS[body][tier]) if tier>=0 else 0
        assert all(int(x["pieces"])==expected and int(x['active'])==int(tier>=0) for x in parts)
        perf = {key:metrics(parts,key) for key in ("wall_ms","game_ms","render_ms","gpu_ms","draws","primitives")}
        gpu_rows.append(dict(body=body,tier=tier,**perf))
        state = NAMES[tier] if tier>=0 else "完整"
        wall,tail=perf["wall_ms"]
        fmt=lambda key: (f'{perf[key][0]:.3f}' if perf[key][0]>0 else '无读数')
        draw = str(round(perf['draws'][0])) if perf['draws'][0]>0 else "无读数"
        lines.append(f"| {BODIES[body]} | {state} | {wall:.3f} | {tail:.3f} | {fmt('game_ms')} | {fmt('render_ms')} | {fmt('gpu_ms')} | {draw} |")
    lines.extend(["", "完整状态和破碎状态绘制的表面积、透明度及遮挡不同，直接相减不能当成插件的独占耗时。"
        "网格段只描述提交的几何分组，不能等同于整帧 Draw Call。未测试移动设备、主机或其他 RHI。",
        "", "## 可复核文件", "",
        "- [1,500 条生成与复原原始记录](Soak.csv) 和 [3,600 条整帧记录](Perf.csv)",
        "- [汇总 JSON](Summary.json) 和 [UE 自动化检查](Automation.json)",
        "- [正常播放的时间与可见几何段](Motion.csv)",
        *[f"- [{name} 的 {n} 项检查]({name}-checks.csv)" for name,n in numbers],
        "", "P95 采用从小到大排序后的向上取整秩。构建参数和复现实验的方法见[工程说明](../../README.md)。", ""])
    result = dict(meta=meta,impact=cpu_rows,frame=gpu_rows)
    extra_file = out / (prefix+"Perf"+tag+"Intel") / "data.csv"
    if extra_file.exists():
        igpu = read(extra_file)
        assert len(igpu)==3600
        extra_log = (work/(prefix+"Perf"+tag+"Intel.log")).read_text(encoding="utf-8-sig",errors="replace")
        name = re.search(r'Metadata set : gpu="([^"]+)"',extra_log).group(1)
        assert "Intel" in name and "ResX=1280" in extra_log and "ResY=720" in extra_log
        extra_checks=read(extra_file.with_name("checks.csv"))
        assert extra_checks and all(c["pass"]=="1" for c in extra_checks)
        shutil.copyfile(extra_file,dest/"Integrated.csv")
        shutil.copyfile(extra_file.with_name("checks.csv"), dest/"Integrated-checks.csv")
        more=["## 集成显卡实测","",f"使用 {name}、1280 × 720、D3D11 离屏，保留相同的场景、镜头和采样方法。"
              "以下均为整帧数据。两种显卡测试的分辨率不同，不宜直接做性能比值。"
              "可查看[逐帧数据](Integrated.csv)与[检查结果](Integrated-checks.csv)。","",
              "| 物件 | 状态 | 整帧中位 ms | 整帧 P95 ms | GPU 中位 ms | GPU P95 ms |",
              "|---|---|---:|---:|---:|---:|"]
        result["integrated"] = dict(gpu=name,size="1280 × 720",frames=[])
        for k in range(8):
            body = ("window","vase")[k//4]
            tier=k%4-1
            parts = [r for r in igpu if int(r["case"])==k]
            assert len(parts)==450 and all(int(p['pieces'])==(sum(COUNTS[body][tier]) if tier>=0 else 0) for p in parts)
            perf = {key:metrics(parts,key) for key in ("wall_ms","game_ms","render_ms","gpu_ms","draws","primitives")}
            result["integrated"]["frames"].append(dict(body=body,tier=tier,**perf))
            med,p95=perf["wall_ms"]
            gm,gp=perf["gpu_ms"]
            state=NAMES[tier] if tier>=0 else "完整"
            more.append(f"| {BODIES[body]} | {state} | {med:.3f} | {p95:.3f} | {gm:.3f} | {gp:.3f} |")
        lines[lines.index("## 可复核文件"):lines.index("## 可复核文件")]=more+[""]
    onset_file=out/(prefix+"Impact"+tag+"Intel")/"data.csv"
    if onset_file.exists():
        onset=read(onset_file)
        onset_checks=read(onset_file.with_name("checks.csv"))
        assert len(onset)==6144 and onset_checks and all(c['pass']=="1" for c in onset_checks)
        onset_log=(work/(prefix+"Impact"+tag+"Intel.log")).read_text(encoding='utf-8-sig',errors='replace')
        assert 'gpu="Intel' in onset_log and 'ResX=1280' in onset_log and 'ResY=720' in onset_log
        shutil.copyfile(onset_file,dest/"Impact.csv")
        shutil.copyfile(onset_file.with_name("checks.csv"),dest/"Impact-checks.csv")
        result["onset"]=[]
        more=["## 命中与最初 0.4 秒","",
              "Intel 核显 1280 × 720，D3D11，正常速度。每个场景重复 32 轮，前 2 轮预热。每轮先让完整物件稳定 12 帧，"
              "在命中帧开始计时，保留包括这帧在内的 24 个相邻游戏线程起点间隔。"
              "每个状态共 720 帧，含命中闪光、玻璃的锤头回弹或花瓶的弹道。完整对照组保持物体静止。"
              "命中帧列单独统计 30 次，包含 Strike，渲染管线的部分成本可能出现在后续帧。"
              "以 60 Hz 固定模拟步长运行，表内毫秒均为实测墙钟时间。","",
              "| 物件 | 状态 | 命中帧中位 ms | 命中帧 P95 ms | 24 帧窗口中位 ms | 窗口 P95 ms | 窗口最慢 ms |",
              "|---|---|---:|---:|---:|---:|---:|"]
        direct=["## 开启渲染后的单次触发","",
                "Intel 核显 1280 × 720，D3D11。每件每档 30 次有效命中，用高精度时钟围住游戏线程上的 Strike 调用。"
                "这里包含切片、碰撞变更、网格提交和可能发生的等待。后续渲染线程与 GPU 异步工作另计。"
                "前两轮预热数据已排除，结果适合估算已加载资源时的触发开销。","",
                "| 物件 | 档位 | 调用中位 ms | P95 ms | 最慢一次 ms |",
                "|---|---|---:|---:|---:|"]
        for k in range(8):
            body,tier=("window","vase")[k//4],k%4-1
            expected=sum(COUNTS[body][tier]) if tier>=0 else 0
            allparts=[x for x in onset if int(x['case'])==k]
            assert all(int(x['pieces'])==expected for x in allparts)
            for j in range(32):
                assert [int(x["frame"]) for x in allparts if int(x["round"])==j] == list(range(24))
            parts=[x for x in allparts if int(x['round'])>=2]
            contact=[x for x in parts if int(x['frame'])==0]
            assert len(parts)==720 and len(contact)==30
            assert all((float(x['strike_ms'])>0)==(tier>=0) for x in contact)
            med,tail=metrics(parts,"wall_ms")
            frame0=metrics(contact,"wall_ms")
            slowest=max(float(x["wall_ms"]) for x in parts)
            strike=metrics(contact,"strike_ms")
            max_call=max(float(x['strike_ms']) for x in contact)
            result["onset"].append(dict(body=body,tier=tier,first_ms=frame0,window_ms=[med,tail],
                                        max_ms=slowest,strike_ms=strike,max_strike_ms=max_call))
            if tier>=0:
                direct.append(f"| {BODIES[body]} | {NAMES[tier]} | {strike[0]:.3f} | {strike[1]:.3f} | {max_call:.3f} |")
            title=NAMES[tier] if tier>=0 else "完整"
            more.append(f"| {BODIES[body]} | {title} | {frame0[0]:.3f} | {frame0[1]:.3f} | {med:.3f} | {tail:.3f} | {slowest:.3f} |")
        lines[lines.index("## 命中时的 CPU 工作"):lines.index("## 命中时的 CPU 工作")]=direct+[""]
        more+=["","完整行的命中帧表示相同采样位置，未实际击打。"
               "[6,144 条原始记录](Impact.csv) 还包含实际开启渲染时的单次 Strike 耗时和[入场检查](Impact-checks.csv)。"
               "这些值与前面的 NullRHI 测试测量条件不同。",""]
        lines[lines.index("## 可复核文件"):lines.index("## 可复核文件")]=more
    crowd_file=out/(prefix+"Crowd"+tag+"Intel")/"data.csv"
    if crowd_file.exists():
        trials=read(crowd_file)
        crowd_checks=read(crowd_file.with_name("checks.csv"))
        assert len(trials)==1890 and crowd_checks and all(c['pass']=="1" for c in crowd_checks)
        crowdlog=(work/(prefix+"Crowd"+tag+"Intel.log")).read_text(encoding='utf-8-sig',errors='replace')
        assert 'gpu="Intel' in crowdlog and 'ResX=1280' in crowdlog and 'ResY=720' in crowdlog
        shutil.copyfile(crowd_file,dest/"Crowd.csv")
        shutil.copyfile(crowd_file.with_name("checks.csv"),dest/"Crowd-checks.csv")
        result['crowd']=[]
        more=["## 12 个花瓶的并发测试","",
              "Intel 核显 1280 × 720，标准档，正常速度。每种情况 3 轮，每轮预热 30 帧后记录 210 帧。"
              "每轮覆盖触发、飞散、清理，时间从一帧开头量到下一帧开头。保留没有触发或已清空的帧。"
              "三种情况的总绘制量随完整瓶身消失而变化。","",
              "| 场景 | 破坏数 | 峰值组数 | 峰值片数 | 整帧中位 ms | 整帧 P95 ms | 最慢整帧 ms |",
              "|---|---:|---:|---:|---:|---:|---:|"]
        active_lines=["","只看至少有一组碎片在场的记录，可以去掉清场后空场景对帧时间的影响。"
                      "活跃数来自当前逻辑帧，墙钟间隔跨相邻两帧，边界有约一帧偏移。","",
                      "| 场景 | 活跃记录数 | 整帧中位 ms | P95 ms | 最慢整帧 ms |",
                      "|---|---:|---:|---:|---:|"]
        for k,title in enumerate(["全部完整","每 85 ms 击破一个","同一帧击破全部"]):
            group=[x for x in trials if int(x['mode'])==k]
            assert len(group)==630
            attempts=max(int(x["attempted"]) for x in group)
            admitted=max(int(x["active"]) for x in group)
            pieces=max(int(x["pieces"]) for x in group)
            assert attempts==(0,12,12)[k] and admitted==(0,6,4)[k] and pieces==admitted*97
            for j in range(3):
                batch=[x for x in group if int(x['pass'])==j]
                assert len(batch)==210 and int(batch[-1]['pieces'])==0
                assert max(int(x["active"]) for x in batch)==admitted
            med,tail=metrics(group,"wall_ms")
            peak=max(float(x["wall_ms"]) for x in group)
            result['crowd'].append(dict(mode=k,attempts=attempts,active=admitted,pieces=pieces,
                                        wall_ms=[med,tail],max_ms=peak,gpu_ms=metrics(group,'gpu_ms')))
            more.append(f"| {title} | {attempts} | {admitted} | {pieces} | {med:.3f} | {tail:.3f} | {peak:.3f} |")
            if k:
                subset=[x for x in group if int(x["active"])>0]
                fly=metrics(subset,"wall_ms")
                fly_max=max(float(x['wall_ms']) for x in subset)
                result['crowd'][-1].update(flying_frames=len(subset),flying_ms=fly,flying_max_ms=fly_max)
                active_lines.append(f"| {title} | {len(subset)} | {fly[0]:.3f} | {fly[1]:.3f} | {fly_max:.3f} |")
        worst=max(trials,key=lambda r:float(r["wall_ms"]))
        more+=active_lines+["",f"本轮最慢帧为 {float(worst['wall_ms']):.3f} ms，记录时还有 {worst['active']} 组飞散效果。"
               "单个峰值不足以判断原因。超过限额的花瓶立即解除碰撞并隐藏。预算记录包括主体和细屑，附加闪光与短线按档位额外生成。"
               "全部轮次最后一帧的活跃片数均为零。可查看[逐帧数据](Crowd.csv)与[检查结果](Crowd-checks.csv)。",""]
        lines[lines.index("## 可复核文件"):lines.index("## 可复核文件")]=more
    if (dest/"Motion-diff.json").exists():
        motion=json.loads((dest/"Motion-diff.json").read_text(encoding="utf-8"))
        more=["## 正常播放与暂停检查","",
              "UE 按 60 Hz 模拟步长推进，用与游戏相同的材质时钟。命中后约 0.15 秒暂停，在暂停期间相隔 9 帧取两次样，"
              "恢复后再取 0.40 秒画面。比较画面中间 60% 宽、80% 高的区域。任意 RGB 通道相差超过 10 个灰阶即视为像素变化。"
              "渲染中的细微抖动可能产生少量差异。","",
              "| 物件 | 暂停两帧变化率 | 恢复播放变化率 |",
              "|---|---:|---:|"]
        for name,label in (("Glass","玻璃"),("Clay","花瓶")):
            diff=motion[name]['comparisons']
            hold,resume=diff[3]["fraction_over_10"],diff[4]["fraction_over_10"]
            assert hold<.005 and resume>.01
            more.append(f"| {label} | {hold:.3%} | {resume:.2%} |")
        more+=["","[逐阶段像素差异](Motion-diff.json) 与 [记录脚本](../../Tools/check_motion.py) 均保留供复核。",""]
        lines[lines.index("## 可复核文件"):lines.index("## 可复核文件")]=more
    (dest/"Summary.json").write_text(json.dumps(result,ensure_ascii=False,indent=2),encoding="utf-8")
    (dest/"README.md").write_text("\n".join(lines),encoding="utf-8")
    print(json.dumps(meta,ensure_ascii=False))

if __name__=="__main__":
    parser=argparse.ArgumentParser()
    parser.add_argument("work",type=Path)
    parser.add_argument("--tag",default="")
    parser.add_argument("--editor",action="store_true")
    parser.add_argument("--dest",type=Path,default=BASE/"Results"/"Data")
    args=parser.parse_args()
    build(args.work,not args.editor,args.dest,args.tag)
