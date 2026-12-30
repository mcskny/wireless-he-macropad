const fs=require('fs'), path=require('path');
const {silindir}=require('./kaynak/alan.js');
const q=require('./kaynak/birlesik_sonuc.json').param, T=q.T, pitch=19.05, n=160;
const ang=a=>a*Math.PI/180, dot=(a,b)=>a[0]*b[0]+a[1]*b[1];
function rect(x,y,along,across,deg){let a=[Math.cos(ang(deg)),Math.sin(ang(deg))],b=[-a[1],a[0]];return {p:[x,y],a,b,h:[along,across]}}
function overlap(u,v){return [u.a,u.b,v.a,v.b].every(a=>Math.abs(dot([u.p[0]-v.p[0],u.p[1]-v.p[1]],a))<=u.h[0]*Math.abs(dot(u.a,a))+u.h[1]*Math.abs(dot(u.b,a))+v.h[0]*Math.abs(dot(v.a,a))+v.h[1]*Math.abs(dot(v.b,a))+1e-8)}
const holes=[rect(0,0,2,2,0),rect(-5.08,0,.875,.875,0),rect(5.08,0,.875,.875,0)];
// Centro DRV: KiCad SOT-23 atan 0: along Y, across X.
const drv=rect(0,0,1.7,1.93,90);
function kt(x,y,a){return rect(x,y,1.7,1.93,a)}
function cap(x,y,a){return rect(x,y,1.48,.73,a)}
function pin(x,y,a){const c=Math.cos(ang(a)),s=Math.sin(ang(a));return [x-.95*c-.9375*s,y-.95*s+.9375*c]}
function vertices(r){return [[-1,-1],[-1,1],[1,1],[1,-1]].map(([i,j])=>[r.p[0]+i*r.h[0]*r.a[0]+j*r.h[1]*r.b[0],r.p[1]+i*r.h[0]*r.a[1]+j*r.h[1]*r.b[1]])}
function pdist(p,a,b){let x=b[0]-a[0],y=b[1]-a[1],t=Math.max(0,Math.min(1,((p[0]-a[0])*x+(p[1]-a[1])*y)/(x*x+y*y)));return Math.hypot(p[0]-a[0]-t*x,p[1]-a[1]-t*y)}
function gap(r,s){if(overlap(r,s))return 0;let a=vertices(r),b=vertices(s),d=Infinity;for(let i=0;i<4;i++)for(let j=0;j<4;j++){d=Math.min(d,pdist(a[i],b[j],b[(j+1)%4]),pdist(b[i],a[j],a[(j+1)%4]))}return d}
function capfind(x,y,a,front){let k=kt(x,y,a),p=pin(x,y,a),best=null;for(let ix=-40;ix<=40;ix++)for(let iy=-40;iy<=40;iy++){let cx=x+ix/10,cy=y+iy/10;if(Math.hypot(cx-p[0],cy-p[1])>3.4)continue;for(const ca of [0,90]){let cr=cap(cx,cy,ca);if(overlap(cr,k)||holes.some(h=>overlap(cr,h))||(front&&overlap(cr,drv)))continue;for(const sign of [-1,1]){let cp=[cx+sign*.775*Math.cos(ang(ca)),cy+sign*.775*Math.sin(ang(ca))],dist=Math.hypot(cp[0]-p[0],cp[1]-p[1]); // pad-centre distance, conservative
let g=gap(rect(p[0],p[1],.3,.7375,a),rect(cp[0],cp[1],.45,.475,ca));if(g<=1.5&&(!best||g<best.gap)){best={dx:+cx.toFixed(2),dy:+cy.toFixed(2),aci_derece:ca,vdd_pad_merkez_mesafesi_mm:+dist.toFixed(3),gap:+g.toFixed(3)}}}}}return best}
const orig=[[-.8,-4.4,30],[-.6,-4.4,26],[1.4,-4,172]];
let layouts=[];
for(let i=0;i<3;i++){let [x,y,originalAngle]=orig[i],a=i===2?166.4:originalAngle,cands=[];for(let ix=-65;ix<=65;ix++)for(let iy=-75;iy<=-20;iy++){let X=ix/10,Y=iy/10,k=kt(X,Y,a);if(!holes.some(h=>overlap(k,h))&&!overlap(k,drv))cands.push([X,Y,Math.hypot(X-x,Y-y)])}cands.sort((a,b)=>a[2]-b[2]);let chosen;for(let c of cands){let cp=capfind(c[0],c[1],a,true);if(cp){chosen={sira:'S'+(i+1),yuz:'F',dx:c[0],dy:c[1],aci_derece:a,dekuplaj:cp,aday_uzakligi_mm:+c[2].toFixed(4),orijinal_ktm_cakisiyor:holes.some(h=>overlap(kt(x,y,originalAngle),h))||overlap(kt(x,y,originalAngle),drv)};break}}layouts.push(chosen)}
let back={sira:'S4',yuz:'B',dx:0,dy:3,aci_derece:90,dekuplaj:capfind(0,3,90,false),delik_cakismasi:holes.some(h=>overlap(kt(0,3,90),h))};layouts.push(back);
function fld(dx,dy,d,z,a,sgn=1){let r=Math.hypot(dx,dy);return Math.abs(silindir(r,q.c-d+3.37/2-z,1.4,3.37/2,q.Br)[0])*(dx*Math.cos(ang(a))+dy*Math.sin(ang(a)))/r*sgn}
function cross(v,t){if(v[0]>=t)return 0;for(let i=1;i<v.length;i++)if(v[i]>=t)return T*(i-1+(t-v[i-1])/(v[i]-v[i-1]))/n;return null}
const travel=Array.from({length:n+1},(_,i)=>T*i/n), rows=[];
for(let row=0;row<4;row++)for(let col=0;col<4;col++){let p=layouts[row],z=p.yuz==='F'?q.e:-1.6-q.e,sgn=Math.sign(p.dx*Math.cos(ang(p.aci_derece))+p.dy*Math.sin(ang(p.aci_derece))),own=travel.map(d=>fld(p.dx,p.dy,d,z,p.aci_derece,sgn)), neighbors=[];
for(let dr=-1;dr<=1;dr++)for(let dc=-1;dc<=1;dc++){if(!(dr||dc)||row+dr<0||row+dr>3||col+dc<0||col+dc>3)continue;let vals=travel.map(d=>fld(p.dx-dc*pitch,p.dy-dr*pitch,d,z,p.aci_derece,sgn));neighbors.push({tus:`K${row+dr+1}${col+dc+1}`,bos:vals[0],min:Math.min(...vals),max:Math.max(...vals)})}
let idle=neighbors.reduce((s,v)=>s+v.bos,0),lo=neighbors.reduce((s,v)=>s+v.min,0),hi=neighbors.reduce((s,v)=>s+v.max,0), maxOne=neighbors.length?Math.max(...neighbors.map(v=>v.max-v.bos)):0;
let calc=(v,offset,mul,t)=>cross(v.map(x=>(x+offset)*mul),t), tot=own[0]+idle, worst=own[0]+hi;
rows.push({tus:`K${row+1}${col+1}`,komsu_sayisi:neighbors.length,bos_tek_mT:own[0],bos_komsulu_mT:tot,bos_komsulu_ust_mT:worst, tetik_tek_tip_mm:calc(own,0,1,4.5), tetik_komsulu_tip_mm:calc(own,idle,1,4.5),tetik_en_gec_mm:calc(own,lo,.946,5), tetik_en_erken_mm:calc(own,hi,1.054,4),birakma_tek_tip_mm:calc(own,0,1,3.6),birakma_komsulu_tip_mm:calc(own,idle,1,3.6),birakma_en_erken_mm:calc(own,lo,.946,3.1),birakma_en_gec_mm:calc(own,hi,1.054,4.1),takili_bos_min:tot>=3.1,takili_bos_min_artmis_alan:tot*1.054>=3.1,takili_bos_tip:tot>=3.6,takili_komsu_hareket_min:worst*1.054>=3.1,tek_komsu_en_yuksek_mT:tot+maxOne,yanlis_tetik_tip:tot+maxOne>=4.5,yanlis_tetik_en_kotu:(tot+maxOne)*1.054>=4,komsular:neighbors})}
const out=__dirname;fs.writeFileSync(path.join(out,'yerlesim.json'),JSON.stringify({durum:'model; doğrulanmadı; Ø4 merkez delik ve merkez DRV birlikte imkansız',birim:'mm',aci_tanimi:'+X yönünden +Y yönüne hassas eksen; KiCad footprint açısı değildir',sira:layouts},null,2));fs.writeFileSync(path.join(out,'tus_tahmin.json'),JSON.stringify({durum:'model, doğrulanmadı',hesap:'8 komşu en fazla; +/−%5.4 tüm alan için; komşular bağımsız tüm strokta',tuslar:rows},null,2));
console.log(JSON.stringify(layouts,null,2));
