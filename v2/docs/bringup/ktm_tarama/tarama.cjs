/* Çalıştırma: node tarama.cjs [model kaynak klasörü] */
const fs = require('node:fs'), path = require('node:path');
const defaultDir = path.resolve(__dirname, '../../../hardware/ktm_deney_4x4/model/kaynak');
const argDir = process.argv[2];
const alanPath = argDir ? path.join(argDir, 'deney_karti/simulasyon/alan.js') : path.join(defaultDir, 'alan.js');
const paramPath = argDir ? path.join(argDir, 'deney_karti/model/birlesik_sonuc.json') : path.join(defaultDir, 'birlesik_sonuc.json');
const {silindir} = require(alanPath);
const q = require(paramPath).param;
const {keys,half,obstacles} = require('./geometri.json');
const angle = a => a*Math.PI/180;
const field = (r,d,z=q.e) => Math.abs(silindir(r,q.c-d+3.37/2-z,1.4,3.37/2,q.Br)[0]);
const travel = Array.from({length:81},(_,i)=>q.T*i/80);
function crossing(curve, threshold) {
    const i=curve.findIndex(v=>v>=threshold);
    if(i<0) return Infinity;
    if(i===0) return 0;
    return travel[i-1]+(travel[i]-travel[i-1])*(threshold-curve[i-1])/(curve[i]-curve[i-1]);
}
// SAT: çevrilmiş KTM avlusu ile ön yüzdeki engellerin eksenel kutuları.
function fits(x,y,c,s,near) {
    const along=half[1], across=half[0]; // hassas eksen yerel Y
    const w=along*Math.abs(c)+across*Math.abs(s), h=along*Math.abs(s)+across*Math.abs(c);
    for(const [kx,ky] of Object.values(keys))
        if(kx+x-w<68.604||kx+x+w>133.604||ky+y-h<63.03||ky+y+h>163.03)return false;
    return near.every(([l,t,r,b])=>{
        const X=(l+r)/2-x,Y=(t+b)/2-y, a=(r-l)/2, e=(b-t)/2;
        return Math.abs(X)>w+a || Math.abs(Y)>h+e ||
          Math.abs(X*c+Y*s)>along+a*Math.abs(c)+e*Math.abs(s) ||
          Math.abs(Y*c-X*s)>across+a*Math.abs(s)+e*Math.abs(c);
    });
}
const candidates=[], best={}, cache=new Map();
const angles=Array.from({length:90},(_,i)=>[i*2,Math.cos(angle(i*2)),Math.sin(angle(i*2))]);
for(let ix=-47;ix<=47;ix++)for(let iy=-47;iy<=47;iy++){
    const x=ix/5,y=iy/5,r=Math.hypot(x,y);
    if(!r)continue;
    const key=ix*ix+iy*iy;
    if(!cache.has(key))cache.set(key,travel.map(d=>field(r,d)));
    const radial=cache.get(key),near=obstacles.filter(([l,t,R,b])=>x+3>=l&&x-3<=R&&y+3>=t&&y-3<=b);
    for(const [deg,c,s] of angles){
        const proj=Math.abs((x*c+y*s)/r), idle=radial[0]*proj;
        if(idle>=3.6||radial.at(-1)*proj<3.6||!fits(x,y,c,s,near))continue;
        const trip=crossing(radial,4.5/proj);
        if(!Number.isFinite(trip))continue;
        if(idle*1.054<3.1)candidates.push({x,y,deg,trip,idle,err:Math.abs(trip-.5)});
        for(const [name,limit] of [['tipik',3.6],['birakma_min',3.1],['payli',2.8]]){
            if(idle>=limit)continue;
            const err=Math.abs(trip-0.5);
            if(!best[name]||err<best[name].err)best[name]={x,y,deg,trip,idle,err};
        }
    }
}
// 11 komşu mıknatıs: her biri bağımsız 81 konumda. İzdüşümleri işaretli topla.
const farRange=new Map();
function extrema(dx,dy) {
    const dist=Math.hypot(dx,dy), key=dist.toFixed(6);
    if(!farRange.has(key)){
        const v=travel.map(d=>field(dist,d));
        farRange.set(key,[Math.min(...v),Math.max(...v)]);
    }
    return farRange.get(key);
}
function assess(p){
    const {x,y,deg}=p,c=Math.cos(angle(deg)),s=Math.sin(angle(deg)),r=Math.hypot(x,y);
    const factor=(x*c+y*s)/r;
    let low=Infinity,high=-Infinity,releaseWorst=0;
    for(const [id,[kx,ky]] of Object.entries(keys)){
        let lo=0,hi=0;
        for(const [other,[ox,oy]] of Object.entries(keys)){
            if(other===id)continue;
            const dx=kx+x-ox,dy=ky+y-oy,dist=Math.hypot(dx,dy);
            const v=extrema(dx,dy).map(b=>b*(dx*c+dy*s)/dist*Math.sign(factor));
            lo+=Math.min(...v); hi+=Math.max(...v);
        }
        low=Math.min(low,crossing(travel.map(d=>field(r,d)*Math.abs(factor)+hi),4));
        high=Math.max(high,crossing(travel.map(d=>field(r,d)*Math.abs(factor)+lo),5));
        releaseWorst=Math.max(releaseWorst,Math.abs(p.idle+hi),Math.abs(p.idle+lo));
    }
    return {...p,threshold_neighbor_min:low,threshold_neighbor_max:high,idleWorst:releaseWorst,
        release:crossing(travel.map(d=>field(r,d)*Math.abs(factor)),3.6)};
}
const report=Object.fromEntries(Object.entries(best).map(([k,v])=>[k,assess(v)]));
for(const p of candidates.sort((a,b)=>a.err-b.err)){
    const a=assess(p);
    if(a.idleWorst*1.054<3.1 && Number.isFinite(a.threshold_neighbor_max)){
        report.komsu_payli=a; break;
    }
}
report.backReference=crossing(travel.map(d=>field(3,d,-1.6-q.e)),4.5);
// Serbest açı ve engelsiz radyal tarama: B(0)<BRP şartında 0,50 mm alanının üst sınırı.
report.ideal={};
for(const reset of [3.6,3.1]){
    let bestField=0,bestRadius=0;
    for(let i=1;i<=1400;i++){
        const r=i/100, projection=Math.min(1,reset/field(r,0));
        const b=field(r,.5)*projection;
        if(b>bestField){bestField=b;bestRadius=r;}
    }
    report.ideal[reset]={bestField,bestRadius};
}
console.log(JSON.stringify(report,null,2));
