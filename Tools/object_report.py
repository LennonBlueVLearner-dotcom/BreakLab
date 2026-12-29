"""Validate the cooked generic component and profile its first 24 simulated frames."""
from __future__ import annotations
import argparse
from pathlib import Path
import json
import re
import shutil
from report import read, metrics

SUBJECTS = ['封印木箱','镶金玉环','朱红灯笼','组合摆件']
PROFILES = ['完整对照','精简 GPU','标准 GPU','标准原材质','特写 GPU','标准 GPU 同步']
BASE = Path(__file__).resolve().parents[1]


def verify_pose(source, dest):
    from PIL import Image
    import numpy as np
    pair = read(source/'data.csv')
    assert [r['path'] for r in pair]==['worker','immediate']
    assert all(pair[0][k]==pair[1][k] and int(pair[0][k])>0 for k in ('main','triangles','vertices'))
    contents = []
    for key in ('worker','immediate'):
        img = source/(key+'.png')
        with Image.open(img) as frame:
            values=np.array(frame.convert('RGB'),dtype=np.int16)
            assert values.shape==(900,1600,3) and values.std()>15
            contents.append(values)
        shutil.copyfile(img, dest/img.name)
    delta=np.abs(contents[0]-contents[1])
    mae=float(delta.mean())
    assert mae<1.5, f'worker pose differs by {mae:.3f}/255'
    return dict(geometry=pair[0],pixel_mae=round(mae,6),max_error=int(delta.max()))


def benchmark(work, suffix, dest, label):
    task='PackObjectPerf'+suffix
    folder=work/'Output'/task
    log=(work/(task+'.log')).read_text(encoding='utf-8-sig', errors='replace')
    def extract(pattern):
        m=re.search(pattern,log,flags=re.I)
        assert m, pattern
        return m.group(1)
    meta=dict(cpu=extract(r'CPU: ([^,]+), GPU:'),gpu=extract(r'Metadata set : gpu="([^"]+)"'),
              x=int(extract(r'-ResX=(\d+)')), y=int(extract(r'-ResY=(\d+)')),
              engine=extract(r'Metadata set : engineversion="([^"]+)"'),
              run=extract(r'\[(20\d{2}\.\d{2}\.\d{2}-\d{2}\.\d{2}\.\d{2})'))
    checks=read(folder/'checks.csv')
    assert len(checks)>=1920 and all(r['pass']=='1' for r in checks)
    assert 'BREAKLAB_PASS ObjectPerf' in log and '-d3d11' in log.lower()
    data=read(folder/'data.csv')
    assert len(data)==24*32*24
    shutil.copyfile(folder/'data.csv',dest/(label+'.csv'))
    shutil.copyfile(folder/'checks.csv',dest/(label+'-checks.csv'))
    meta['checks']=len(checks)
    meta['rows']=len(data)
    lines=[f"## {meta['gpu']} · {meta['x']} × {meta['y']}","",
        f"使用 {meta['cpu']}。共 {len(data):,} 帧，含每组两轮预热。保留每组 30 次命中或完整物体对照，每次连续取 24 个间隔。"
        f"查看[逐帧记录]({label}.csv)与[运行检查]({label}-checks.csv)。","",
        "| 物体 | 状态 | 主体范围 | 触发中位 | 触发 P95 | 切割中位 | 后台提交中位 | 就绪 P95 | 整帧中位 | 整帧 P95 |",
        "|---|---|---:|---:|---:|---:|---:|---:|---:|---:|"]
    results=[]
    pairs={}
    for case in range(24):
        model,profile=divmod(case,6)
        specific=[r for r in data if int(r['case'])==case]
        assert all(int(r['model'])==model and int(r['profile'])==profile for r in specific)
        rows,events,done=[],[],[]
        for trial in range(32):
            subset=[r for r in specific if int(r['round'])==trial]
            assert [int(x['frame']) for x in subset]==list(range(24))
            first,last=subset[0],subset[-1]
            if profile:
                assert float(first['trigger_ms'])>0 and all(float(x['trigger_ms'])==0. for x in subset[1:])
                assert int(last['pieces'])>1 and int(last['proxy'])==0 and int(last['building'])==0
                assert int(last['chips'])=={1:8,2:25,3:25,4:51,5:25}[profile]
                assert int(last['sections'])=={1:1,2:2,3:3,4:2,5:2}[profile]
                assert int(last['original_groups'])==int(profile==3)
                assert int(last['background'])==int(profile in (1,2,4))
                assert float(last['ready_ms'])>0
                if profile in (2,3,5):
                    key=(model,trial)
                    same=tuple(last[k] for k in ('seed','pieces','chips','source','triangles'))
                    assert pairs.setdefault(key,same)==same, (key,same,pairs[key])
            else:
                assert all(int(x['pieces'])==0 and float(x['trigger_ms'])==0. for x in subset)
            if trial>=2:
                rows.extend(subset)
                events.append(first)
                done.append(last)
        assert len(rows)==720
        result=dict(model=SUBJECTS[model],profile=PROFILES[profile],trigger_ms=metrics(events,'trigger_ms'),
                    pieces=[min(int(x['pieces']) for x in done),max(int(x['pieces']) for x in done)],
                    wall_peak_ms=max(float(x['wall_ms']) for x in rows),
                    trigger_peak_ms=max(float(x['trigger_ms']) for x in events),
                    **{c:metrics(rows,c) for c in ('wall_ms','game_ms','render_ms','gpu_ms','draws')},
                    **{c:metrics(done,c) for c in ('geometry_ms','commit_ms','ready_ms','triangles','vertices','source')})
        results.append(result)
        def metric(field,index=0):
            return f"{result[field][index]:.3f}" if profile or field=='wall_ms' else '—'
        low,high=result['pieces']
        counts=str(low) if low==high else f'{low}–{high}'
        commit=metric('commit_ms') if profile in (1,2,4) else '—'
        lines.append(f"| {result['model']} | {result['profile']} | {counts if profile else '—'} | "
            f"{metric('trigger_ms')} | {metric('trigger_ms',1)} | {metric('geometry_ms')} | {commit} | "
            f"{metric('ready_ms',1)} | {metric('wall_ms')} | {metric('wall_ms',1)} |")
    def interval(index,column,stat=0):
        measured=[row[column][stat] for row in results[index::6]]
        return f'{min(measured):.3f}–{max(measured):.3f}'
    worst=max(results,key=lambda r:r['wall_peak_ms'])
    lines+=['',f"这组样本中，四种物体的标准 GPU 后台触发中位数为 {interval(2,'trigger_ms')} ms，"
            f"同步触发为 {interval(5,'trigger_ms')} ms。后台版本从请求到提交的 P95 为 {interval(2,'ready_ms',1)} ms。"
            f"全部保留样本的最慢整帧为 {worst['wall_peak_ms']:.3f} ms，出现在{worst['model']}的{worst['profile']}组。",'']
    print(meta,interval(2,'trigger_ms'),interval(5,'trigger_ms'),interval(2,'ready_ms',1))
    return dict(meta=meta,results=results),lines


def main():
    p=argparse.ArgumentParser()
    p.add_argument('work',type=Path)
    p.add_argument('--tag',default='Release')
    p.add_argument('--dest',type=Path,default=BASE/'Results'/'Universal'/'Data')
    p.add_argument('--editor-tag',default='')
    a=p.parse_args()
    out=a.work/'Output'
    dest=a.dest
    dest.mkdir(parents=True,exist_ok=True)
    report={'checks':{},'test_cases':{},'runs':{}}
    for job in ('ObjectTest','ObjectInput','ObjectFallback','ObjectAsync','ObjectShots','ObjectMovie','Test','Input','Shots'):
        path=out/('Pack'+job+a.tag)
        log=(a.work/(path.name+'.log')).read_text(encoding='utf-8-sig',errors='replace')
        assert 'BREAKLAB_PASS '+job in log and 'BREAKLAB_FAIL' not in log
        assert not re.search(r'(Failed to compile Material .+M_BL_|M_BL_.+missing usage flag|LogLinker: Error:)',log)
        rows=read(path/'checks.csv')
        assert rows and all(r['pass']=='1' for r in rows),job
        report['checks'][job]=len(rows)
        shutil.copyfile(path/'checks.csv',dest/(job+'-checks.csv'))
        if job=='ObjectAsync':
            report['matching']=verify_pose(path,dest)
            shutil.copyfile(path/'data.csv',dest/'Topology.csv')
        if job=='ObjectShots':
            captures=read(path/'data.csv')
            assert len(captures)==18 and len(list(path.glob('U*.png')))==18
            for cap in captures:
                assert (path/(cap['file']+'.png')).stat().st_size>65536
                if int(cap['main'])>0:
                    assert not int(cap['proxy']) and int(cap['read'])>0
            shutil.copyfile(path/'data.csv',dest/'ObjectShots.csv')
        if job=='ObjectMovie':
            assert len(list(path.glob('frame*.png')))==600
    editor=json.loads((out/('EditorTest'+a.editor_tag)/'index.json').read_text(encoding='utf-8-sig'))
    for test in editor['tests']:
        report['test_cases'][test['fullTestPath']]=test['state']
        assert test['state']=='Success'
    assert len(report['test_cases'])>=7
    lines=['# 通用破碎组件 · 运行成本与验证','',
           'UE 5.9.0 Win64 Development，D3D11 离屏。物件使用相同的径向爆散预设、交替轮换的测试顺序和可重放种子。'
           '测试隐藏界面、关闭镜头反馈和限帧，使用固定 1/60 秒模拟步长、正常播放速度。数值为本机实测，单位均为毫秒。','',
           '## 读表方法','',
           '- **触发**是游戏线程从调用 Strike 到返回的时间，包含选取部件、预算、网格读取、启动、通知与隐藏。后台模式在这一段内启动切割任务并提交可用的命中光效。',
           '- **切割**计时覆盖几何分离、切面、拼装和细屑。精简、标准、特写 GPU 的这一列由工作线程执行。标准原材质和标准 GPU 同步组在游戏线程计算，已包含在触发时间内。',
           '- **后台提交**计时从游戏线程取到已完成任务开始，包含碎片网格段提交，不包含显卡后续执行。'
           '**就绪**从请求开始直到主碎片提交，覆盖等待工作线程与游戏帧调度。两者以不同时间点计量，不能按列相加。并行可减少阻塞，但可能推迟主体出现。',
           '- **整帧**为真实墙钟间隔，包括命中帧和后续约 0.4 秒的模拟时间，包含环境、调度和引擎工作。'
           '画面覆盖面积和遮挡随飞散变化，完整对照与飞散帧的差值不能当作插件独占成本。P95 按升序取向上取整的第 95 百分位。',
           '- **对照**共四件物品。木箱和玉环读静态三角形，灯笼来自程序化网格，组合摆件含一个静态和三个程序化组件。'
           '所有实测均验证未走包围盒或碰撞代理。测试环境里关闭额外地面检测，使用相同水平地面。当前测量不代表移动端、主机或其他游戏场景。','']
    for suffix,label in (('Intel','Integrated'),('','DefaultGPU')):
        if not (out/('PackObjectPerf'+a.tag+suffix)/'data.csv').is_file():
            continue
        summary,table=benchmark(a.work,a.tag+suffix,dest,label)
        report['runs'][label]=summary
        lines+=table
    assert report['runs']
    same=report['matching']
    geo=same['geometry']
    lines+=['## 后台和同步输出','',
        f"同一玉环、同一落点和种子，命中后 102 ms 的[后台截图](worker.png)与[同步截图](immediate.png)均有 "
        f"{geo['main']} 块主体、{int(geo['triangles']):,} 个三角形和 {int(geo['vertices']):,} 个顶点。"
        f"按 RGB 通道计算绝对值，平均差 {same['pixel_mae']:.4f}/255，最大通道差 {same['max_error']}/255。"
        "检查[拓扑数](Topology.csv)和[定格截图数据](ObjectShots.csv)。",'',
        '## 通过的检查','',
        f"通过 {len(report['test_cases'])} 组编辑器自动化测试，包括普通静态网格 Actor 的右键入口、非重复挂载、形状、预算与可重放性。"
        "打包版另按以下模式运行。ObjectTest 使用真实渲染，ObjectFallback 特意关闭渲染，分别覆盖可读表面和代理路径。",'',
        "ObjectAsync 还在同一个 Actor 上连续两帧击碎 8 个和 4 个部件。默认预算分别允许 4 组和 2 组飞片，"
        "其余 6 个部件只走逻辑破坏。12 个部件全部移除碰撞并隐藏，复原后逐一验证可见性、碰撞和预算释放。",'']
    lines += [f"- [{job} 的 {n} 项检查]({job}-checks.csv)" for job,n in report['checks'].items()]
    lines+=['','[机器可读汇总](Summary.json)含各组额外的计时、顶点、三角形和整帧绘制调用读数。部分 RHI 计数可能存在延迟或返回零。',
            '复测方法见[构建与复测](../../../Docs/构建与复测.md)。']
    if (dest/'Standalone.json').is_file():
        lines+=['','[独立插件验证](Standalone.json)记录安装到空白工程的插件版本、压缩包 SHA-256、三份蓝图与独立自动化结果。']
    (dest/'Summary.json').write_text(json.dumps(report,ensure_ascii=False,indent=2)+'\n',encoding='utf-8')
    (dest/'README.md').write_text('\n'.join(lines)+'\n',encoding='utf-8')
    print(report['checks'],report['matching'])


if __name__=='__main__':
    main()
