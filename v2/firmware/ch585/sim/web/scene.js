import * as THREE from 'three';
import {GLTFLoader} from 'three/addons/loaders/GLTFLoader.js';
import {OrbitControls} from 'three/addons/controls/OrbitControls.js';
import {groupFaces} from './glb.js';
import {silindir} from './manyetik.js';

const $=id=>document.getElementById(id);
const surface=1.595;
const material=(color,extra={})=>new THREE.MeshStandardMaterial({color,roughness:0.68,...extra});
function mesh(parent,geometry,mat,x,y,z) {
    const obj=new THREE.Mesh(geometry,mat);
    obj.position.set(x,y,z);parent.add(obj);return obj;
}
function box(parent,w,h,d,mat,x,y,z) {return mesh(parent,new THREE.BoxGeometry(w,h,d),mat,x,y,z);}
function texture(draw) {
    const c=document.createElement('canvas');c.width=c.height=128;
    draw(c.getContext('2d'));
    const t=new THREE.CanvasTexture(c);t.colorSpace=THREE.SRGBColorSpace;t.anisotropy=4;return t;
}
export async function initScene(data,input,fileModel=null) {
    const host=$('canvas-host'),status=$('model-state');
    const renderer=new THREE.WebGLRenderer({alpha:true,antialias:true,powerPreference:'low-power'});
    renderer.setPixelRatio(Math.min(devicePixelRatio||1,1.7));
    renderer.setClearColor(0,0);host.append(renderer.domElement);
    const canvas=renderer.domElement, scene=new THREE.Scene();
    const camera=new THREE.PerspectiveCamera(33,1,.5,1400);
    const controls=new OrbitControls(camera,canvas);
    controls.minDistance=20;controls.maxDistance=650;controls.enableDamping=true;
    scene.add(new THREE.HemisphereLight(0xffffee,0xb9cfc5,2.35));
    const sun=new THREE.DirectionalLight(0xfff7dd,2.3);sun.position.set(-80,170,50);scene.add(sun);
    const fill=new THREE.DirectionalLight(0xd5e5ff,1.1);fill.position.set(90,-75,-20);scene.add(fill);
    const caps=new THREE.Group(), switches=new THREE.Group(), enclosure=new THREE.Group();
    scene.add(caps,switches,enclosure);
    const loader=new GLTFLoader();
    const mechanism=fileModel
        ? await loader.parseAsync(Uint8Array.from(atob(window.mekanikGlb),c=>c.charCodeAt(0)).buffer,'')
        : await loader.loadAsync('./studio/assets/mekanik.glb');
    const assembly=mechanism.scene;
    // Studio PCB üst düzlemi 4,710 mm. İki model aynı 65 × 100 mm kart sınırına oturur.
    assembly.scale.setScalar(1000);
    assembly.position.set(101.070,surface-4.710,114.283);
    scene.add(assembly);assembly.updateMatrixWorld(true);
    const assemblyBounds=new THREE.Box3().setFromObject(assembly);
    const stems=[],lights=[],indicators=[],pickables=[];
    let dirty=true,frame=0;
    function invalidate(){dirty=true;if(!frame && !document.hidden) frame=requestAnimationFrame(draw);}
    controls.addEventListener('change',invalidate);
    function carrier(parent,x,z){
        const node=new THREE.Group();parent.add(node);node.position.set(x,0,z);
        node.updateMatrixWorld(true);return node;
    }
    function installKey(i,x,z,mx){
        const n=Number(mx?.slice(2));
        const slot=i===12?'':String(4*((n%3===0)?0:(n%3===2)?1:2)+Math.floor((n-1)/3)).padStart(2,'0');
        const moving=carrier(caps,x,z),shaft=carrier(switches,x,z);
        const cap=assembly.getObjectByName(i===12?'Node1_001':'HE_KEY_'+slot);
        const stem=assembly.getObjectByName(i===12?'LayerStem':'HallStem_'+slot);
        moving.attach(cap);shaft.attach(stem);
        cap.traverse(m=>{if(m.isMesh){m.userData.i=i;pickables.push(m);}});
        const top=new THREE.Box3().setFromObject(cap).max.y;
        if(i<12){
            const bar=box(moving,5,.12,.45,material(0xc49c61),0,top+.08,1);
            const ktm=mesh(moving,new THREE.CylinderGeometry(.38,.38,.16,16),material(0x687969),3.4,top+.1,1);
            indicators.push({bar,ktm});
        }
        stems.push({moving,shaft,top,goal:0});
    }
    data.keys.forEach((k,i)=>{const p=data.parts[k.mx];installKey(i,p.x,p.z,k.mx);});
    installKey(12,...data.sw2Center);
    for(const node of [...assembly.children]){
        (['MX12','SW2'].includes(node.name)?switches:enclosure).attach(node);
    }
    scene.remove(assembly);
    const layerWindows=[];
    for(let i=0;i<4;i++){
        const diffuser=enclosure.getObjectByName('Layer_LED_Diffuser_'+i);
        const position=diffuser.getWorldPosition(new THREE.Vector3());
        const face=mesh(enclosure,new THREE.PlaneGeometry(3.6,1),new THREE.MeshBasicMaterial({color:0x424641,toneMapped:false}),position.x,position.y+.9,position.z);
        face.rotation.x=-Math.PI/2;
        layerWindows.push(face);
    }
    const halo=texture(ctx=>{
        const grad=ctx.createRadialGradient(64,64,0,64,64,64);
        grad.addColorStop(0,'#fff');grad.addColorStop(.2,'rgba(255,255,255,.75)');grad.addColorStop(1,'rgba(255,255,255,0)');
        ctx.fillStyle=grad;ctx.fillRect(0,0,128,128);
    });
    function addLed(ref,rgb) {
        const p=data.parts[ref];
        const m=material(0x696f60,{emissive:0,roughness:.48});
        const body=box(scene,rgb?3.45:1.35,rgb?1.05:.22,rgb?3.45:.72,m,p.x,surface+(rgb ? .55 : .95),p.z);
        const glow=new THREE.Sprite(new THREE.SpriteMaterial({map:halo,transparent:true,depthWrite:false,blending:THREE.AdditiveBlending}));
        glow.scale.setScalar(rgb?6:3);glow.position.copy(body.position);glow.position.y+=.7;
        glow.visible=false;scene.add(glow);
        // Kapak kenarındaki ışık penceresi aynı SK6812 verisini gösterir.
        let window=null, spill=null, panel=null;
        if(rgb) {
            const index=data.keys.findIndex(k=>k.neo===ref);
            // Dağınık ışık kapağın dört kenarından görünür; kaynak PCB üzerinde sabit kalır.
            const mx=data.parts[data.keys[index].mx];
            spill=mesh(scene,new THREE.PlaneGeometry(10,10),new THREE.MeshBasicMaterial({
                map:halo,transparent:true,depthWrite:false,blending:THREE.AdditiveBlending,
                toneMapped:false
            }),mx.x,surface+1.9,mx.z);
            spill.rotation.x=-Math.PI/2;
            spill.visible=false;
            panel=mesh(scene,new THREE.PlaneGeometry(19.1,19.1),new THREE.MeshBasicMaterial({
                color:0x000000,transparent:true,opacity:.85,depthWrite:false,toneMapped:false,side:THREE.DoubleSide
            }),mx.x,surface-4.710+14.30,mx.z);
            panel.rotation.x=-Math.PI/2;panel.visible=false;
            window=box(stems[index].moving,6,.4,.75,material(0x394f42,{emissive:0}),0,stems[index].top-.9,6.6);
        }
        lights.push({m,glow,window,spill,panel,color:new THREE.Color(),last:-1});
    }
    data.chain.forEach(ref=>addLed(ref,true));
    for(let i=8;i<=11;i++) addLed('D'+i,false);
    let board=null,request=0,loadedDetail=false;
    function dispose(root) {
        const geom=new Set(), mats=new Set();
        root.traverse(n=>{if(n.geometry)geom.add(n.geometry);if(n.material)for(const m of [].concat(n.material))mats.add(m);});
        geom.forEach(g=>g.dispose());mats.forEach(m=>m.dispose());
    }
    async function load(detail) {
        const ticket=++request;
        status.hidden=false;status.textContent=detail?'İzler ve pedler yükleniyor…':'PCB yükleniyor…';
        try {
            let buf;
            if (fileModel) buf=fileModel;
            else {
                let res=await fetch('./model/'+(detail?'kart.glb':'kart_hafif.glb'));
                if(!res.ok && detail) {
                    $('detail').checked=false;$('detail').disabled=true;
                    status.textContent='Ayrıntılı model yok · Hafif görünüm açık';
                    if(board) return;
                    res=await fetch('./model/kart_hafif.glb');
                    detail=false;
                }
                if(!res.ok)throw Error('GLB '+res.status);
                buf=await res.arrayBuffer();
            }
            if(ticket!==request)return;
            const gltf=await loader.parseAsync(groupFaces(buf),'');
            if(ticket!==request){dispose(gltf.scene);return;}
            if(board){scene.remove(board);dispose(board);}
            board=gltf.scene;board.scale.setScalar(1000);scene.add(board);
            loadedDetail=detail;$('preview').hidden=true;status.hidden=true;invalidate();
        } catch(err) {
            if(ticket!==request)return;
            if(!board)throw err;
            $('detail').checked=loadedDetail;status.textContent='Model yüklenemedi · Önceki görünüm açık';
        }
    }
    // Klavye PCB sınırları iki ihracatta aynıdır. Hazır kamera açıları dar ekranı da kapsar.
    const center=new THREE.Vector3(101.104,2,113.03);
    const views={orbit:[.35,1,.46],top:[0,1,.0001],bottom:[0,-1,.0001],side:[1,.07,.01]};
    let current='orbit';
    function view(id) {
        current=id;
        const direction=new THREE.Vector3(...views[id]).normalize();
        controls.target.copy(center);camera.position.copy(center).addScaledVector(direction,180);
        camera.lookAt(center);camera.updateMatrixWorld();
        const inv=camera.quaternion.clone().invert(),tan=Math.tan(THREE.MathUtils.degToRad(camera.fov/2));
        let distance=0;
        for(const x of [assemblyBounds.min.x,assemblyBounds.max.x])for(const y of [assemblyBounds.min.y,assemblyBounds.max.y])for(const z of [assemblyBounds.min.z,assemblyBounds.max.z]){
            const v=new THREE.Vector3(x,y,z).sub(center).applyQuaternion(inv);
            distance=Math.max(distance,v.z+Math.max(Math.abs(v.x)/(tan*camera.aspect),Math.abs(v.y)/tan));
        }
        camera.position.copy(center).addScaledVector(direction,distance*1.18);
        controls.update();invalidate();
        document.querySelectorAll('#views button').forEach(b=>b.setAttribute('aria-pressed',b.dataset.view===id));
    }
    function resize(){
        if(!host.clientWidth || !host.clientHeight)return;
        renderer.setSize(host.clientWidth,host.clientHeight,false);
        camera.aspect=host.clientWidth/host.clientHeight;camera.updateProjectionMatrix();
        if(current)view(current);else invalidate();
    }
    controls.addEventListener('start',()=>{current=null;document.querySelectorAll('#views button').forEach(b=>b.setAttribute('aria-pressed','false'));});
    const ray=new THREE.Raycaster();
    function hit(e) {
        if(!caps.visible || camera.position.y<surface)return;
        const r=canvas.getBoundingClientRect();
        ray.setFromCamera({x:2*(e.clientX-r.left)/r.width-1,y:1-2*(e.clientY-r.top)/r.height},camera);
        return ray.intersectObjects(pickables,false)[0]?.object.userData.i;
    }
    const pointers=new Map();
    canvas.addEventListener('pointerdown',e=>{
        const i=hit(e);if(i===undefined || e.button!==0 || !input.online())return;
        e.stopImmediatePropagation();e.preventDefault();
        pointers.set(e.pointerId,i);canvas.setPointerCapture(e.pointerId);
        if(i===12)input.layer(true,'pointer-'+e.pointerId);else input.press(i);
    },true);
    function lift(e) {
        if(e.pointerId===undefined){
            for(const [id,i] of pointers){if(i===12)input.layer(false,'pointer-'+id);else input.release(i);}
            pointers.clear();return;
        }
        const i=pointers.get(e.pointerId);if(i===undefined)return;
        pointers.delete(e.pointerId);
        if(i===12)input.layer(false,'pointer-'+e.pointerId);else input.release(i);
    }
    for(const ev of ['pointerup','pointercancel','lostpointercapture'])canvas.addEventListener(ev,lift,true);
    window.addEventListener('blur',lift);
    canvas.addEventListener('wheel',e=>{
        const i=hit(e);if(i===undefined || i===12 || !input.online())return;
        e.preventDefault();e.stopImmediatePropagation();input.selectWheel(i,-Math.sign(e.deltaY));
    },{capture:true,passive:false});
    const sensorMap=new Map(data.keys.flatMap(k=>[[k.drv,k],[k.ktm,k]]));
    let sensorNodes=[];
    canvas.addEventListener('pointermove',e=>{
        const i=hit(e),tag=$('part-label');
        canvas.style.cursor=i===undefined?'grab':'pointer';
        let label='';
        if(i!==undefined){
            const k=data.keys[i];
            label=k?[k.mx,k.drv,k.ktm,k.neo].join(' · '):'SW2 · Katman düğmesi';
        } else if(board && (!caps.visible || camera.position.y<surface)){
            // Kartın ters tarafından üst yüzdeki bir sensörü seçme.
            const r=canvas.getBoundingClientRect();
            ray.setFromCamera({x:2*(e.clientX-r.left)/r.width-1,y:1-2*(e.clientY-r.top)/r.height},camera);
            const side=camera.position.y<surface?'bottom':'top';
            const found=ray.intersectObjects(sensorNodes.filter(n=>data.parts[n.name].side===side),true)[0];
            let obj=found?.object;while(obj && !sensorMap.has(obj.name))obj=obj.parent;
            if(obj){const k=sensorMap.get(obj.name);label=obj.name+' · '+data.parts[obj.name].value+' · '+k.mx;}
        }
        tag.textContent=label;tag.hidden=!label;
    });
    canvas.addEventListener('pointerleave',()=>{$('part-label').hidden=true;});
    function indexSensors(){sensorNodes=[];board.traverse(n=>{if(sensorMap.has(n.name))sensorNodes.push(n);});}
    // Eş alan çizgileri, sensör yüksekliğindeki yatay düzlemde hesaplanır.
    const field=new THREE.Group();scene.add(field);field.visible=false;
    const marker=mesh(scene,new THREE.SphereGeometry(.65,16,12),material(0xb9d6a0,{emissive:0x28421b}),0,0,0);
    marker.material.depthTest=false;marker.renderOrder=13;marker.visible=false;
    let contourTravel=NaN, contourSide='';
    function updateContours(travel,side,axis) {
        const quantized=Math.round(travel*20)/20;
        if(contourTravel===quantized && contourSide===side)return;
        contourTravel=quantized;contourSide=side;
        while(field.children.length){const child=field.children[0];field.remove(child);child.geometry.dispose();child.material.dispose();}
        const step=.4,n=64, grid=[];
        const z=side==='top'?.33555965:-1.93555965;
        const height=5.48843647-quantized+3.37/2-z;
        for(let j=0;j<=n;j++){grid[j]=[];for(let i=0;i<=n;i++){
            const x=(i-n/2)*step,y=(j-n/2)*step,r=Math.hypot(x,y);
            const radial=Math.abs(silindir(r,height,1.4,3.37/2,1289.3650739)[0]);
            grid[j][i]=r>1e-8?radial*Math.abs((x*axis.x+y*axis.y)/r):0;
        }}
        for(const [level,color] of [[3.6,0xffa153],[4.5,0xb3fa57]]){
            const points=[];
            for(let j=0;j<n;j++)for(let i=0;i<n;i++){
                const p=[[i,j],[i+1,j],[i+1,j+1],[i,j+1]],hits=[];
                for(let e=0;e<4;e++){
                    const a=p[e],b=p[(e+1)%4],v=grid[a[1]][a[0]],w=grid[b[1]][b[0]];
                    if((v<level)===(w<level))continue;
                    const t=(level-v)/(w-v);
                    hits.push(new THREE.Vector3((a[0]+(b[0]-a[0])*t-n/2)*step,0,(a[1]+(b[1]-a[1])*t-n/2)*step));
                }
                for(let e=0;e+1<hits.length;e+=2)points.push(hits[e],hits[e+1]);
            }
            const lines=new THREE.LineSegments(new THREE.BufferGeometry().setFromPoints(points),new THREE.LineBasicMaterial({color,transparent:true,opacity:.9,depthTest:false}));
            lines.renderOrder=11;field.add(lines);
        }
    }
    const magnet=new THREE.Group();
    scene.add(magnet);
    const magnetTop=mesh(magnet,new THREE.CylinderGeometry(1.4,1.4,1.685,32),material(0x326cb2),0,.8425,0);
    const magnetBottom=mesh(magnet,new THREE.CylinderGeometry(1.4,1.4,1.685,32),material(0xc54b3f),0,-.8425,0);
    // Kesit görünümü: switch gövdesinin içindeki mıknatıs görülebilir.
    magnet.traverse(obj=>{if(obj.isMesh){obj.material.depthTest=false;obj.material.depthWrite=false;obj.renderOrder=12;}});
    let fieldState=null, fieldPending=null;
    function updateField(){
        field.visible=$('field').checked;
        magnet.visible=field.visible;marker.visible=field.visible;
        $('field-info').hidden=!field.visible;
        if(!field.visible)return;
        const i=input.selected?.()??1,p=data.parts[data.keys[i].ktm];
        const plane=p.side==='top'?surface+.33555965:surface-1.93555965;
        marker.position.set(p.x,plane,p.z);
        marker.material.emissive.setHex(fieldState?.ktm[i]?0x65e13b:0x28421b);
        const key=data.parts[data.keys[i].mx];
        const travel=fieldPending?.get(i)?.mm ?? fieldState?.tus_mm[i] ?? 0;
        magnet.position.set(key.x,surface+5.488+3.37/2-travel,key.z);
        field.position.set(key.x,plane,key.z);
        const angle=p.side==='top'?Math.PI/6:Math.PI/2;
        updateContours(travel,p.side,{x:Math.cos(angle),y:Math.sin(angle)});
        const measured=fieldState?.ktm_alan_mt?.[i];
        $('field-info').textContent=measured==null?'Alan verisi bekleniyor':data.keys[i].ktm+' · '+measured.toFixed(2)+' mT · '+(fieldState.ktm[i]?'Tetikli':'Serbest')+' · Yeşil 4,5 / turuncu 3,6 mT';
        invalidate();
    }
    $('field').onchange=()=>{updateField();invalidate();};
    function update(s, pending) {
        fieldState=s;fieldPending=pending;updateField();
        stems.forEach((k,i)=>{
            const mm=i===12?(s?.layer_btn?3.9:0):(pending?.get(i)?.mm ?? s?.tus_mm[i] ?? 0);
            const goal=-mm;
            if(k.goal!==goal){k.goal=goal;invalidate();}
            if(i===12)return;
            const bar=indicators[i].bar;
            const scale=Math.max(.001,(s?.tus_mm[i]||0)/3.9),on=!!(s?.dig && s.ktm[i]);
            if(bar.scale.x!==scale || indicators[i].ktm.userData.on!==on) {
                bar.scale.x=scale;bar.position.x=-4.9+3.5*scale;
                indicators[i].ktm.userData.on=on;
                indicators[i].ktm.material.color.setHex(on?0x76dc94:0x687969);
                indicators[i].ktm.material.emissive.setHex(on?0x358c53:0);
                invalidate();
            }
        });
        layerWindows.forEach((face,i)=>{
            face.material.color.setHex(s?.led[i]?0xffe5a8:0x424641);
        });
        lights.forEach((l,i)=>{
            const [r,g,b]=i<12?(s?.v5?s.rgb[i]:[0,0,0]):(s?.led[i-12]?(i%2?[89,230,126]:[255,91,64]):[0,0,0]);
            const hex=r*65536+g*256+b;if(l.last===hex)return;l.last=hex;
            l.color.setHex(hex);l.m.emissive.copy(l.color);l.m.emissiveIntensity=i<12 && !caps.visible ? 0 : 1.6;
            l.glow.visible=hex!==0 && (i>=12 || caps.visible);l.glow.material.color.copy(l.color);
            if(l.spill){
                l.spill.visible=hex!==0 && caps.visible;
                l.spill.material.color.copy(l.color).multiplyScalar(.55);
            }
            if(l.panel){
                l.panel.visible=hex!==0 && enclosure.visible && caps.visible;
                const peak=Math.max(r,g,b);
                if(peak)l.panel.material.color.setRGB(r/peak,g/peak,b/peak,THREE.SRGBColorSpace);
                l.panel.material.opacity=peak ? .55 + .4 * Math.min(1,peak/64) : 0;
            }
            if(l.window){l.window.material.emissive.copy(l.color);l.window.material.emissiveIntensity=1.6;}
            invalidate();
        });
    }
    function draw() {
        frame=0;dirty=false;
        let moving=false;
        for(const k of stems) {
            const diff=k.goal-k.moving.position.y;
            if(Math.abs(diff)>.012){k.moving.position.y+=diff*.36;moving=true;}
            else k.moving.position.y=k.goal;
            k.shaft.position.y=k.moving.position.y;
        }
        controls.update();renderer.render(scene,camera);
        if(moving || dirty)invalidate();
    }
    await load(false);indexSensors();
    $('detail').disabled=!!fileModel;
    $('detail').addEventListener('change',async()=>{await load($('detail').checked);indexSensors();});
    $('case').onchange=()=>{enclosure.visible=$('case').checked;for(const light of lights)if(light.panel)light.panel.visible=enclosure.visible && caps.visible && light.last>0;invalidate();};
    $('switches').onchange=()=>{switches.visible=$('switches').checked;invalidate();};
    $('caps').onchange=()=>{caps.visible=$('caps').checked;lights.forEach((l,i)=>{if(i>=12)return;l.m.emissiveIntensity=caps.visible?1.6:0;l.glow.visible=caps.visible && l.last>0;if(l.spill)l.spill.visible=caps.visible && l.last>0;if(l.panel)l.panel.visible=caps.visible && enclosure.visible && l.last>0;});invalidate();};
    document.querySelectorAll('#views button').forEach(b=>b.onclick=()=>view(b.dataset.view));
    resize();new ResizeObserver(resize).observe(host);
    document.addEventListener('visibilitychange',()=>{if(!document.hidden)invalidate();});
    update(null);return {update};
}
