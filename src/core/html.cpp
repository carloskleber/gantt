#include "html.hpp"
#include "edit.hpp"
#include "resources.hpp"
#include "text.hpp"
#include "version.hpp"
#include <algorithm>

namespace gantt {

namespace {

// Cores e proporções iguais às de win/renderer.cpp. O MSVC limita cada literal a 16 KB.
const char kStyle[] = R"css(
*{box-sizing:border-box}
html,body{height:100%;margin:0}
body{display:flex;flex-direction:column;font:12px "Segoe UI",system-ui,sans-serif;color:#141414;background:#fff}
header{display:flex;flex-wrap:wrap;align-items:center;gap:4px 24px;padding:6px 10px;border-bottom:1px solid #bec1c6}
h1{font-size:17px;margin:0}
header p{margin:0}
.leg{display:flex;flex-wrap:wrap;gap:2px 14px}
.leg span{display:flex;align-items:center;gap:5px}
.zoom{margin-left:auto;display:flex;gap:4px}
button{font:inherit;padding:3px 10px;cursor:pointer}
main{flex:1;display:flex;min-height:0}
footer{padding:4px 10px;border-top:1px solid #bec1c6;font-size:11px;color:#6e6e6e}
footer a{color:inherit}
#g,#c{overflow:scroll;position:relative;overscroll-behavior:none}
#g{flex:none;max-width:calc(100% - 85px)}
#c{flex:1;min-width:0}
#c:focus{outline:none}
#s{flex:none;width:5px;background:#e3e5e8;cursor:col-resize;touch-action:none}
#g::-webkit-scrollbar,#c::-webkit-scrollbar{width:14px;height:14px}
#g::-webkit-scrollbar:vertical{width:0}
::-webkit-scrollbar-track,::-webkit-scrollbar-corner{background:#f0f1f3}
::-webkit-scrollbar-thumb{background:#b4b7bc;border:3px solid #f0f1f3;border-radius:7px}
table{table-layout:fixed;border-collapse:separate;border-spacing:0}
th,td{padding:0 4px;overflow:hidden;white-space:pre;text-overflow:ellipsis;border:solid #dadce0;border-width:0 1px 1px 0;text-align:left}
th{position:sticky;top:0;height:40px;background:#f0f1f3;border-color:#bec1c6;text-align:center}
td{height:22px;line-height:21px}
.m{text-align:center}
.r{text-align:right}
.g{color:#6e6e6e}
.n{background:#f0f1f3;padding:0}
.y{color:#e67800}
tr.b td{font-weight:bold}
tr.b .x{font-weight:normal}
tr.sel td{background:#cce4f7}
#h{position:sticky;top:0;z-index:1;height:40px;background:#f0f1f3;overflow:clip}
#h div{position:absolute;height:20px;line-height:19px;border:solid #bec1c6;border-width:0 0 1px 1px;white-space:nowrap}
#h .t{top:0;font-weight:bold}
#h .t span{position:sticky;left:0;padding:0 4px}
#h .u{top:20px;font-size:11px;text-align:center}
svg{display:block}
#c text{font-size:11px;dominant-baseline:central}
)css";

// D = tarefas [início, término exclusivo, %, sinais, LB início, LB término, texto ao lado, dica
// e, se a cor foi escolhida, cor e tom da parte concluída]; L = vínculos
// [predecessora, sucessora, sai do término, chega no início]; O = opções; Z = níveis de zoom em px por dia.
const char kScript[] = R"js(
const SUM=1,MS=2,CRIT=4,CYC=8,RH=22;
const $=i=>document.getElementById(i),g=$('g'),c=$('c'),h=$('h'),v=$('v');
const MES=['janeiro','fevereiro','março','abril','maio','junho','julho','agosto','setembro','outubro','novembro','dezembro'];
const esc=s=>s.replace(/[&<>"]/g,k=>'&#'+k.charCodeAt(0)+';');
const civ=d=>{const t=new Date(d*864e5);return[t.getUTCFullYear(),t.getUTCMonth(),t.getUTCDate()]};
const day=(y,m,d)=>Date.UTC(y,m,d)/864e5;
const wday=d=>((d+4)%7+7)%7;
const mc=document.createElement('canvas').getContext('2d');
const textW=(s,b)=>{mc.font=(b?'bold 12px ':'11px ')+getComputedStyle(document.body).fontFamily;return mc.measureText(s).width};
let z=O.zoom,sel=-1,W=0;

// Unidades da escala de tempo: [início da unidade que contém d, início da próxima, rótulo].
const U={
 d:[d=>d,d=>d+1,d=>''+civ(d)[2]],
 w:[d=>d-(wday(d)+6)%7,d=>d+7,d=>{const a=civ(d);return a[2]+'/'+(a[1]+1)}],
 m:[d=>{const a=civ(d);return day(a[0],a[1],1)},d=>{const a=civ(d);return day(a[0],a[1]+1,1)},d=>MES[civ(d)[1]].slice(0,3)],
 q:[d=>{const a=civ(d);return day(a[0],a[1]-a[1]%3,1)},d=>{const a=civ(d);return day(a[0],a[1]+3,1)},d=>'T'+(civ(d)[1]/3+1)],
 y:[d=>day(civ(d)[0],0,1),d=>day(civ(d)[0]+1,0,1),d=>''+civ(d)[0]]
};
const tiers=p=>p>=14?'md':p>=3?'mw':p>=.8?'ym':'yq';

function draw(){
 const p=Z[z],n=D.length,H=n*RH,X=d=>Math.round((d-O.lo)*p);
 const half=Math.floor(p/2),B=O.baseline;
 const top=Math.floor(RH*.22),bot=Math.floor(RH*(B?.62:.78)),bh=bot-top;
 const msR=Math.floor(Math.floor(RH*.4)*.6)+1;
 const x0=t=>t[3]&MS?X(t[0])+half:X(t[0]);
 const x1=t=>t[3]&MS?x0(t):Math.max(X(t[1]),X(t[0])+1);
 W=Math.max(X(O.hi),c.clientWidth);
 for(const t of D)if(t[6])W=Math.max(W,Math.ceil(x1(t)+24+textW(t[6])));
 const end=O.lo+Math.ceil(W/p),T=tiers(p);
 const rect=(x,y,w,q,f,e='')=>`<rect x="${x}" y="${y}" width="${w}" height="${q}" fill="${f}"${e}/>`;
 const poly=(a,f)=>`<path d="M${a.join('L')}Z" fill="${f}"/>`;
 const diam=(x,y,r,f)=>poly([[x,y-r],[x+r,y],[x,y+r],[x-r,y]],f);

 let s='';
 for(let k=0;k<2;k++){
  const u=U[T[k]];
  for(let d=u[0](O.lo);d<end;d=u[1](d)){
   const a=Math.max(0,X(d)),w=Math.min(W,X(u[1](d)))-a,full=X(u[1](d))-X(d);
   let l=u[2](d);
   if(T[k]=='m'){
    const [y,m]=civ(d);
    if(!k){l=MES[m]+' '+y;if(textW(l,1)>w-8)l=MES[m].slice(0,3)+' '+y%100}
    if(textW(l,!k)>w-2)l=MES[m][0].toUpperCase();
   }
   if(textW(l,!k)>(k?full:w)-2||(k&&w<full))l='';
   s+=`<div class="${k?'u':'t'}" style="left:${a}px;width:${w}px"><span>${l}</span></div>`;
  }
 }
 h.style.width=W+'px';
 h.innerHTML=s;

 s='';
 if(p>=6){
  let q='';
  for(let d=O.lo;d<end;d++)if(wday(d)%6==0)q+=`M${X(d)} 0h${X(d+1)-X(d)}v${H}H${X(d)}z`;
  s+=`<path d="${q}" fill="#f6f6f6"/>`;
 }
 let q='';
 const u=U[T[1]];
 for(let d=u[0](O.lo);d<end;d=u[1](d))q+=`M${X(d)+.5} 0V${H}`;
 s+=`<path d="${q}" stroke="#ecedf0"/><rect id="sel" width="${W}" height="${RH}" fill="#e8f2fb" visibility="hidden"/>`;
 q='';
 for(let i=1;i<=n;i++)q+=`M0 ${i*RH-.5}H${W}`;
 s+=`<path d="${q}" stroke="#f2f3f5"/>`;
 if(O.status!=null)s+=`<path d="M${X(O.status+1)+.5} 0V${H}" stroke="#009650" stroke-width="2" stroke-dasharray="6 4"/>`;

 D.forEach((t,i)=>{
  const y=i*RH,a=x0(t),b=x1(t),f=t[3],own=t[8],cr=f&CRIT;
  s+=`<g><title>${esc(t[7])}</title>`;
  if(t[4]!=null){
   const u0=X(t[4]),u1=X(t[5]+1),bt=Math.floor(RH*.66),bb=Math.floor(RH*.8);
   if(f&MS&&t[5]<=t[4])s+=diam(u0+half,y+(bt+bb)/2,bb-bt,'#aaa');
   else s+=rect(u0,y+bt,Math.max(1,u1-u0),bb-bt,'#aaa');
  }
  if(f&SUM){
   const sb=y+top+Math.floor(bh*.45),w=Math.max(3,sb-y-top+2),k=own||'#1e1e1e';
   s+=rect(a,y+top,b-a,sb-y-top,k)+poly([[a,sb],[a+w,sb],[a,sb+w]],k)+poly([[b,sb],[b-w,sb],[b,sb+w]],k);
  }else if(f&MS){
   s+=diam(a,y+(top+bot)/2,msR,cr?'#de5246':own||'#1e1e1e');
   if(own&&cr)s+=diam(a,y+(top+bot)/2,msR-3,own);   // crítica com cor própria: contorno vermelho
  }else{
   const dark=own?t[9]:cr?'#961e19':'#265296',xd=Math.round((b-a)*t[2]/100),i4=Math.floor(bh/4);
   s+=rect(a,y+top,b-a,bh,own||(cr?'#de5246':'#5b8dd6'));
   if(xd>0)s+=rect(a,y+top+i4,xd,bh-2*i4,dark);
   if(own&&cr&&!(f&CYC)&&b-a>6)s+=rect(a+1,y+top+1,b-a-2,bh-2,'none',' stroke="#de5246" stroke-width="2"');
   else if(b-a>1)s+=rect(a+.5,y+top+.5,b-a-1,bh-1,'none',` stroke="${f&CYC?'#e67800':dark}"${f&CYC?' stroke-width="2"':''}`);
  }
  if(t[6])s+=`<text x="${b+9+(f&MS?msR:0)}" y="${y+RH*(B?.42:.5)}" fill="#141414">${esc(t[6])}</text>`;
  s+='</g>';
 });

 for(const [pi,si,ff,ts] of L){
  const P=D[pi],S=D[si],cy=Math.floor(RH*(B?.42:.5))+.5,m=6,ah=4;
  const edge=(t,fin)=>t[3]&MS?x0(t)+(fin?msR:-msR):fin?x1(t):x0(t);
  const ax=edge(P,ff),ay=pi*RH+cy,bx=edge(S,!ts),by=si*RH+cy,a1=ax+(ff?m:-m),b1=bx+(ts?-m:m),dir=ts?-1:1;
  const tip=bx+dir,col=P[3]&CRIT&&S[3]&CRIT?'#de5246':'#464646';
  const direct=ts?a1<=bx-ah:a1>=bx+ah,yb=by>ay?by-RH/2:by+RH/2;
  s+=`<path d="M${ax} ${ay}H${a1}V${direct?by:`${yb}H${b1}V${by}`}H${tip+dir*ah}" fill="none" stroke="${col}"/>`;
  s+=poly([[tip,by],[tip+dir*ah,by-ah],[tip+dir*ah,by+ah]],col);
 }
 v.setAttribute('width',W);
 v.setAttribute('height',H);
 v.innerHTML=s;
 mark(sel);
 $('zo').disabled=!z;
 $('zi').disabled=z==Z.length-1;
}

// Mantém no lugar o dia sob ax (px a partir da borda esquerda do gráfico).
function zoom(k,ax=c.clientWidth/2){
 k=Math.max(0,Math.min(Z.length-1,k));
 if(k==z)return;
 const d=(c.scrollLeft+ax)/Z[z];
 z=k;
 draw();
 c.scrollLeft=d*Z[z]-ax;
}

const rows=$('b').rows;
function mark(i){
 if(rows[sel])rows[sel].classList.remove('sel');
 sel=i;
 const r=$('sel');
 r.setAttribute('visibility',rows[i]?'visible':'hidden');
 if(rows[i]){rows[i].classList.add('sel');r.setAttribute('y',i*RH)}
}

// A grade e o gráfico rolam juntos na vertical.
c.onscroll=()=>{if(g.scrollTop!=c.scrollTop)g.scrollTop=c.scrollTop};
g.onscroll=()=>{if(c.scrollTop!=g.scrollTop)c.scrollTop=g.scrollTop};
let acc=0;
c.addEventListener('wheel',e=>{
 if(!e.ctrlKey)return;
 e.preventDefault();
 const d=e.deltaMode?e.deltaY*33:e.deltaY;
 acc=acc*d<0?d:acc+d;
 if(Math.abs(acc)<50)return;   // o gesto de pinça chega em passos pequenos
 zoom(z-Math.sign(acc),e.clientX-c.getBoundingClientRect().left);
 acc=0;
},{passive:false});
onkeydown=e=>{
 if(e.ctrlKey||e.altKey||e.metaKey)return;
 if(e.key=='+'||e.key=='=')zoom(z+1);
 if(e.key=='-')zoom(z-1);
};
$('zi').onclick=()=>zoom(z+1);
$('zo').onclick=()=>zoom(z-1);
v.onclick=e=>mark(Math.floor((e.clientY-v.getBoundingClientRect().top)/RH));
$('b').onclick=e=>{const r=e.target.closest('tr');if(r)mark(r.sectionRowIndex)};
$('b').onmouseover=e=>{const t=e.target;if(t.scrollWidth>t.clientWidth)t.title=t.textContent};
const sp=$('s');
sp.onpointerdown=e=>{sp.setPointerCapture(e.pointerId);e.preventDefault()};
sp.onpointermove=e=>{if(sp.hasPointerCapture(e.pointerId))g.style.width=Math.max(80,e.clientX)+'px'};
new ResizeObserver(()=>{if(c.clientWidth>W)draw()}).observe(c);
draw();
c.focus();
)js";

std::string num(long long v) { return toUtf8(toWString(v)); }

std::string escHtml(const std::wstring& s) {
    std::string out;
    for (char ch : toUtf8(s)) {
        switch (ch) {
            case '&': out += "&amp;"; break;
            case '<': out += "&lt;"; break;
            case '>': out += "&gt;"; break;
            case '"': out += "&quot;"; break;
            default: out += ch;
        }
    }
    return out;
}

// Literal de string JavaScript. '<' vira \u003c para que "</script>" num nome não encerre o script.
std::string jsString(const std::wstring& s) {
    static const char hex[] = "0123456789abcdef";
    std::string out = "\"";
    for (char ch : toUtf8(s)) {
        unsigned char u = static_cast<unsigned char>(ch);
        if (ch == '"' || ch == '\\') { out += '\\'; out += ch; }
        else if (u < 0x20 || ch == '<') { out += "\\u00"; out += hex[u >> 4]; out += hex[u & 15]; }
        else out += ch;
    }
    return out + "\"";
}

// px por dia com até duas casas (0.25, 8, 36), sem depender do separador decimal do sistema.
std::string decimal(double v) {
    int c = static_cast<int>(v * 100 + 0.5);
    std::string f = num(c % 100);
    return num(c / 100) + (c % 100 ? "." + std::string(2 - f.size(), '0') + f : "");
}

std::string gridHtml(const Project& p, const HtmlOptions& o) {
    int total = 0;
    for (int w : o.colWidths) total += w;
    std::string s = "<table style=\"width:" + num(total) + "px\"><colgroup>";
    for (int w : o.colWidths) s += "<col style=\"width:" + num(w) + "px\">";
    s += "</colgroup><thead><tr>";
    for (Col c : o.cols) s += "<th>" + escHtml(colTitle(c)) + "</th>";
    s += "</tr></thead><tbody id=\"b\">\n";
    for (int r = 0; r < static_cast<int>(p.tasks.size()); ++r) {
        const Task& t = p.tasks[r];
        s += t.summary ? "<tr class=\"b\">" : "<tr>";
        for (Col c : o.cols) {
            bool main = c == Col::Name || c == Col::Duration || c == Col::Start || c == Col::Finish || c == Col::Pct;
            std::string cls;
            switch (c) {
                case Col::Row: cls = "m n"; break;
                case Col::Start: case Col::Finish: case Col::BlStart: case Col::BlFinish: cls = "m"; break;
                case Col::Uid: case Col::Duration: case Col::Pct: case Col::Float: case Col::Variance: cls = "r"; break;
                default: break;
            }
            auto add = [&](const char* k) { cls += cls.empty() ? k : std::string(" ") + k; };
            if (c == Col::Name && t.inCycle) add("y");
            if (!main && t.summary) add("x");
            if (!main && !t.summary && (c == Col::Row || isReadOnly(p, r, c))) add("g");
            s += "<td";
            if (!cls.empty()) s += " class=\"" + cls + "\"";
            if (c == Col::Name && t.level) s += " style=\"padding-left:" + num(4 + 14 * t.level) + "px\"";
            s += ">" + escHtml(cellText(p, r, c)) + "</td>";
        }
        s += "</tr>\n";
    }
    return s + "</tbody></table>";
}

std::string tasksJs(const Project& p, const HtmlOptions& o) {
    std::string s = "const D=[\n";
    for (const Task& t : p.tasks) {
        bool ms = t.isMilestone();
        int flags = (t.summary ? 1 : 0) | (ms ? 2 : 0) | (o.critical && t.critical ? 4 : 0) | (t.inCycle ? 8 : 0);
        bool bl = o.baseline && t.blStart && t.blFinish;
        std::wstring res = o.resources ? resourcesText(p, t) : std::wstring();
        std::wstring label = ms ? formatBr(t.displayStart()).substr(0, 5) : res;
        std::wstring tip = t.name + L"\n" + formatBr(t.displayStart());
        if (!ms) tip += L" a " + formatBr(t.displayFinish()) + L" (" + toWString(t.summary ? t.pctCalc : t.pct) + L"%)";
        if (!res.empty()) tip += L"\n" + res;
        s += "[" + num(ms ? t.displayStart() : t.es) + "," + num(ms ? t.displayStart() : t.ef) + "," + num(t.summary ? t.pctCalc : t.pct) + "," + num(flags) + "," +
             (bl ? num(*t.blStart) + "," + num(*t.blFinish) : std::string("null,null")) + "," + jsString(label) + "," + jsString(tip) +
             (t.color ? "," + jsString(colorText(*t.color)) + "," + jsString(colorText(doneShade(*t.color))) : std::string()) + "],\n";
    }
    return s + "];\n";
}

std::string linksJs(const Project& p, const HtmlOptions& o) {
    std::string s = "const L=[";
    if (o.links) {
        std::vector<std::pair<int32_t, int>> byUid;
        for (int i = 0; i < static_cast<int>(p.tasks.size()); ++i) byUid.emplace_back(p.tasks[i].uid, i);
        std::sort(byUid.begin(), byUid.end());
        for (int i = 0; i < static_cast<int>(p.tasks.size()); ++i)
            for (const Link& l : p.tasks[i].preds) {
                auto it = std::lower_bound(byUid.begin(), byUid.end(), std::make_pair(l.pred, 0));
                if (it == byUid.end() || it->first != l.pred) continue;
                bool fromFinish = l.type == LinkType::FS || l.type == LinkType::FF;
                bool toStart = l.type == LinkType::FS || l.type == LinkType::SS;
                s += "[" + num(it->second) + "," + num(i) + (fromFinish ? ",1" : ",0") + (toStart ? ",1]," : ",0],");
            }
    }
    return s + "];\n";
}

std::string optionsJs(const Project& p, const HtmlOptions& o) {
    Day lo = p.start, hi = std::max(p.finish, p.start + 1);
    for (const Task& t : p.tasks) {
        lo = std::min({ lo, t.es, t.displayStart() });
        hi = std::max(hi, t.ef);
        if (o.baseline && t.blStart && t.blFinish) { lo = std::min(lo, *t.blStart); hi = std::max(hi, *t.blFinish + 1); }
    }
    if (p.statusDate) { lo = std::min(lo, *p.statusDate); hi = std::max(hi, *p.statusDate + 1); }
    std::string s = "const O={lo:" + num(lo - 2) + ",hi:" + num(hi + 14) + ",zoom:" + num(o.zoom) + ",baseline:" + (o.baseline ? "1" : "0") +
                    ",status:" + (p.statusDate ? num(*p.statusDate) : std::string("null")) + "};\nconst Z=[";
    for (double z : o.zoomLevels) s += decimal(z) + ",";
    return s + "];\n";
}

std::string legendHtml(const HtmlOptions& o) {
    auto item = [](const char* shape, const char* label) {
        return std::string("<span><svg width=\"22\" height=\"10\">") + shape + "</svg>" + label + "</span>";
    };
    std::string s = "<div class=\"leg\">" + item("<path d=\"M.5.5h21v9H.5z\" fill=\"#5b8dd6\" stroke=\"#265296\"/>", "Tarefa");
    if (o.critical) s += item("<path d=\"M.5.5h21v9H.5z\" fill=\"#de5246\" stroke=\"#961e19\"/>", "Crítica");
    s += item("<path d=\"M0 0h22v10H0z\" fill=\"#265296\"/>", "Concluído");
    s += item("<path d=\"M0 2h22v7l-4-3H4L0 9z\" fill=\"#1e1e1e\"/>", "Resumo");
    s += item("<path d=\"M11 0l5 5-5 5-5-5z\" fill=\"#1e1e1e\"/>", "Marco");
    if (o.baseline) s += item("<path d=\"M0 3h22v4H0z\" fill=\"#aaa\"/>", "Linha de base");
    return s + "</div>";
}

} // namespace

std::string writeHtml(const Project& p, const HtmlOptions& o) {
    std::string title = escHtml(p.name.empty() ? L"Cronograma" : p.name);
    std::string s = "<!DOCTYPE html>\n<html lang=\"pt-BR\">\n<head>\n<meta charset=\"utf-8\">\n"
                    "<meta name=\"viewport\" content=\"width=device-width,initial-scale=1\">\n"
                    "<meta name=\"generator\" content=\"GanttASAP\">\n<title>" + title + "</title>\n<style>";
    s += kStyle;
    s += "</style>\n</head>\n<body>\n<header>\n<h1>" + title + "</h1>\n";
    if (!p.client.empty()) s += "<p>Cliente: " + escHtml(p.client) + "</p>\n";
    s += "<p>Início: " + escHtml(formatBr(p.start));
    if (!p.tasks.empty()) s += " &nbsp; Término: " + escHtml(formatBr(p.lastDay));
    s += "</p>\n";
    if (p.statusDate) s += "<p>Data de status: " + escHtml(formatBr(*p.statusDate)) + "</p>\n";
    s += legendHtml(o);
    s += "\n<div class=\"zoom\"><button id=\"zo\" title=\"Diminuir zoom (Ctrl+roda ou -)\">Zoom −</button>"
         "<button id=\"zi\" title=\"Aumentar zoom (Ctrl+roda ou +)\">Zoom +</button></div>\n</header>\n<main>\n"
         "<div id=\"g\" style=\"width:" + num(o.gridWidth) + "px\">";
    s += gridHtml(p, o);
    s += "</div>\n<div id=\"s\"></div>\n<div id=\"c\" tabindex=\"0\"><div id=\"h\"></div><svg id=\"v\"></svg></div>\n</main>\n"
         "<footer>" GANTT_CREDIT "<a href=\"" GANTT_URL "\" target=\"_blank\" rel=\"noopener\">" GANTT_URL "</a></footer>\n<script>\n";
    s += tasksJs(p, o) + linksJs(p, o) + optionsJs(p, o);
    s += kScript;
    s += "</script>\n</body>\n</html>\n";
    return s;
}

} // namespace gantt
