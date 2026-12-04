"""The page of a run of play.py: progress.html beside its log.jsonl, written after every round; an open page loads itself again.

    python tools/net/progress.py build/net/play"""

import json
import sys
from pathlib import Path

PAGE = """<!DOCTYPE html>
<html lang="ru"><head><meta charset="utf-8"><meta http-equiv="refresh" content="30"><title>Обучение сети</title>
<style>
:root{--bg:#f9f9f7;--card:#fcfcfb;--ink:#0b0b0b;--soft:#52514e;--grid:#e1e0d9;--axis:#898781;--line:#2a78d6;--band:#2a78d633}
@media(prefers-color-scheme:dark){:root{--bg:#0d0d0d;--card:#1a1a19;--ink:#fff;--soft:#c3c2b7;--grid:#2c2c2a;--axis:#898781;--line:#3987e5;--band:#3987e544}}
body{margin:0;padding:24px;background:var(--bg);color:var(--ink);font:15px/1.45 system-ui,sans-serif}
main{max-width:960px;margin:auto}h1{font-size:22px;margin:0 0 4px}h2{font-size:16px;margin:0}p{margin:2px 0 10px;color:var(--soft)}
.tiles{display:flex;gap:12px;flex-wrap:wrap;margin:16px 0}.tile,.card{background:var(--card);border:1px solid var(--grid);border-radius:8px;padding:14px 16px}
.tile{flex:1 1 180px;color:var(--soft);font-size:13px}.tile b{display:block;font-size:26px;color:var(--ink);font-weight:600}
.card{margin:12px 0;position:relative}svg{width:100%;display:block;overflow:visible}svg text{fill:var(--soft);font-size:12px}
#tip{position:fixed;display:none;pointer-events:none;background:var(--card);border:1px solid var(--axis);border-radius:6px;padding:6px 10px;font-size:13px;white-space:pre}
table{border-collapse:collapse;font-variant-numeric:tabular-nums}td,th{padding:3px 14px 3px 0;text-align:right;font-weight:400}th{color:var(--soft)}
</style></head><body><main>
<h1>Обучение сети игрой против уровня 8</h1><p id="state"></p><div class="tiles" id="tiles"></div>
<div class="card"><h2>Проверка: сила против уровня 8, очков за руку</h2><p>Сеть играет лучшими ходами, 0 - это сам уровень 8. Полоса - интервал 95 %.</p><svg id="checks"></svg></div>
<div class="card"><h2>Руки обучения, очков за руку</h2><p>Здесь сеть пробует разные ходы, поэтому играет слабее, чем на проверке. Точки - раунды, линия - среднее десяти последних.</p><svg id="points"></svg></div>
<details class="card"><summary>Таблица проверок</summary><table id="table"></table></details>
</main><div id="tip"></div><script>
const rounds=__DATA__,total=__TOTAL__;
const num=v=>(v>0?"+":"")+v.toFixed(2).replace(".",","),byId=id=>document.getElementById(id);
const checks=rounds.filter(r=>r.check).map(r=>({x:r.round,y:r.check.points,half:r.check.half}));
const last=rounds.at(-1),hands=rounds.reduce((s,r)=>s+r.hands,0),recent=rounds.slice(-10),pace=recent.reduce((s,r)=>s+r.play_s+r.learn_s,0)/recent.length;
byId("state").textContent=last.round>=total?"Прогон закончен.":"Прогон идёт, страница обновляется сама. Осталось примерно "+Math.max(1,Math.round((total-last.round)*pace/60))+" мин.";
const tile=(value,label)=>`<div class="tile"><b>${value}</b>${label}</div>`;
byId("tiles").innerHTML=(checks.length?tile(num(checks.at(-1).y),"очков за руку против уровня 8, ± "+checks.at(-1).half.toFixed(1).replace(".",",")):"")+tile(last.round+" / "+total,"раундов")+tile((hands/1e6).toFixed(1).replace(".",",")+" млн","сыграно рук");
function chart(id,marks,line,band){
 const svg=byId(id),W=920,H=260,L=44,R=12,T=12,B=28,xs=Math.max(total,last.round),all=marks.concat(line).flatMap(p=>[p.y-(p.half||0),p.y+(p.half||0)]).concat(0);
 const span=Math.max(...all)-Math.min(...all)||1,step=[.5,1,2,5,10].find(s=>span/s<=7)||20,lo=Math.floor(Math.min(...all)/step)*step,hi=Math.ceil(Math.max(...all)/step)*step||step;
 const X=x=>L+(W-L-R)*x/xs,Y=y=>T+(H-T-B)*(hi-y)/(hi-lo);let out="";
 for(let y=lo;y<=hi+1e-9;y+=step)out+=`<line x1="${L}" x2="${W-R}" y1="${Y(y)}" y2="${Y(y)}" stroke="var(${Math.abs(y)<1e-9?"--axis":"--grid"})"/><text x="${L-8}" y="${Y(y)+4}" text-anchor="end">${String(+y.toFixed(1)).replace(".",",")}</text>`;
 const tick=xs/5;for(let i=0;i<=5;i++)out+=`<text x="${X(i*tick)}" y="${H-6}" text-anchor="middle">${Math.round(i*tick)}</text>`;
 if(band&&line.length>1)out+=`<path fill="var(--band)" d="M${line.map(p=>X(p.x)+","+Y(p.y+p.half)).join("L")}L${line.slice().reverse().map(p=>X(p.x)+","+Y(p.y-p.half)).join("L")}Z"/>`;
 if(line.length>1)out+=`<path fill="none" stroke="var(--line)" stroke-width="2" d="M${line.map(p=>X(p.x)+","+Y(p.y)).join("L")}"/>`;
 for(const p of marks)out+=`<circle cx="${X(p.x)}" cy="${Y(p.y)}" r="${band?4:2.5}" fill="var(--line)" ${band?'stroke="var(--card)" stroke-width="2"':'opacity=".45"'}/>`;
 svg.setAttribute("viewBox",`0 0 ${W} ${H}`);svg.innerHTML=out;
 svg.onmousemove=e=>{if(!marks.length)return;const box=svg.getBoundingClientRect(),at=(e.clientX-box.left)*W/box.width,p=marks.reduce((a,b)=>Math.abs(X(b.x)-at)<Math.abs(X(a.x)-at)?b:a),tip=byId("tip");
  tip.textContent=`раунд ${p.x}\\n${num(p.y)}${p.half?" ± "+p.half.toFixed(2).replace(".",","):""} очков за руку`;tip.style.display="block";tip.style.left=Math.min(e.clientX+14,innerWidth-220)+"px";tip.style.top=e.clientY+14+"px"};
 svg.onmouseleave=()=>byId("tip").style.display="none"}
chart("checks",checks,checks,true);
const played=rounds.map(r=>({x:r.round,y:r.points}));
chart("points",played,played.map((p,i)=>{const w=played.slice(Math.max(0,i-9),i+1);return{x:p.x,y:w.reduce((s,q)=>s+q.y,0)/w.length}}),false);
byId("table").innerHTML="<tr><th>раунд</th><th>очков за руку</th><th>±</th></tr>"+checks.map(c=>`<tr><td>${c.x}</td><td>${num(c.y)}</td><td>${c.half.toFixed(2).replace(".",",")}</td></tr>`).join("");
</script></body></html>
"""


def write_page(folder: Path, total: int) -> None:
    lines = (folder / "log.jsonl").read_text(encoding="utf-8").splitlines()
    part = folder / "progress.part"
    part.write_text(PAGE.replace("__DATA__", json.dumps([json.loads(line) for line in lines])).replace("__TOTAL__", str(total)), encoding="utf-8")
    part.replace(folder / "progress.html")


if __name__ == "__main__":
    write_page(Path(sys.argv[1]), int(sys.argv[2]) if len(sys.argv) > 2 else 100)
