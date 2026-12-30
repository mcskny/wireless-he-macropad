// KiCad bir CAD yüzünü bir glTF primitive olarak verir. Aynı mesh ve malzemedeki
// üçgenleri tek indeks dizisinde topla. Düğümler, koordinatlar ve normaller aynen kalır.
export function groupFaces(buffer) {
    const src = new DataView(buffer);
    const jsonSize = src.getUint32(12,true);
    const model = JSON.parse(new TextDecoder().decode(new Uint8Array(buffer,20,jsonSize)));
    const binaryStart = 28 + jsonSize;
    const binary = new Uint8Array(buffer,binaryStart,src.getUint32(20+jsonSize,true));
    const old = model.accessors;
    const accessors = [], newIndices = [];
    let bytes = Math.ceil(binary.byteLength/4)*4;
    const replace = val => {accessors.push(val);return accessors.length-1;};
    for (const mesh of model.meshes) {
        const groups=new Map();
        for (const p of mesh.primitives) {
            const pos=old[p.attributes.POSITION], norm=old[p.attributes.NORMAL], idx=old[p.indices];
            const pv=model.bufferViews[pos.bufferView], nv=model.bufferViews[norm.bufferView];
            // Başka ihracatçının biçimini doğrudan GLTFLoader'a bırak.
            if (p.mode!==4 || pos.type!=='VEC3' || norm.type!=='VEC3' || pos.componentType!==5126 ||
                norm.componentType!==5126 || pv.byteStride!==12 || nv.byteStride!==12 ||
                ![5123,5125].includes(idx.componentType) || Object.keys(p.attributes).length!==2) return buffer;
            const start=(pos.byteOffset||0)/12, delta=(norm.byteOffset||0)/12-start;
            const key=[p.material,pos.bufferView,norm.bufferView,delta].join('/');
            if (!groups.has(key)) groups.set(key,{items:[],start,end:start,min:[Infinity,Infinity,Infinity],
                max:[-Infinity,-Infinity,-Infinity],count:0,delta,pos,norm,material:p.material});
            const g=groups.get(key);
            g.items.push({idx,start});g.start=Math.min(g.start,start);g.end=Math.max(g.end,start+pos.count);
            g.count+=idx.count;
            for(let a=0;a<3;a++){g.min[a]=Math.min(g.min[a],pos.min[a]);g.max[a]=Math.max(g.max[a],pos.max[a]);}
        }
        mesh.primitives=[];
        for (const g of groups.values()) {
            const indices=new Uint32Array(g.count);let cursor=0;
            for (const {idx,start} of g.items) {
                const view=model.bufferViews[idx.bufferView];
                const byteOffset=binaryStart+(view.byteOffset||0)+(idx.byteOffset||0);
                const input=idx.componentType===5123 ? new Uint16Array(buffer,byteOffset,idx.count) : new Uint32Array(buffer,byteOffset,idx.count);
                for(const v of input) indices[cursor++]=v+start-g.start;
            }
            const view=model.bufferViews.length;
            model.bufferViews.push({buffer:0,byteOffset:bytes,byteLength:indices.byteLength,target:34963});
            bytes+=indices.byteLength;newIndices.push(indices);
            const count=g.end-g.start;
            const pos=replace({...g.pos,byteOffset:g.start*12,count,min:g.min,max:g.max});
            const norm=replace({bufferView:g.norm.bufferView,byteOffset:(g.start+g.delta)*12,componentType:5126,type:'VEC3',count});
            mesh.primitives.push({attributes:{POSITION:pos,NORMAL:norm},indices:replace({bufferView:view,componentType:5125,type:'SCALAR',count:g.count}),material:g.material,mode:4});
        }
    }
    model.accessors=accessors;model.buffers[0].byteLength=bytes;
    const json=new TextEncoder().encode(JSON.stringify(model));
    const padded=Math.ceil(json.length/4)*4, binOffset=28+padded;
    const out=new Uint8Array(binOffset+bytes), header=new DataView(out.buffer);
    out.set(new Uint8Array(buffer,0,20));header.setUint32(8,out.length,true);header.setUint32(12,padded,true);
    out.fill(32,20,20+padded);out.set(json,20);
    header.setUint32(20+padded,bytes,true);header.setUint32(24+padded,0x004e4942,true);
    out.set(binary,binOffset);
    let dest=binOffset+Math.ceil(binary.length/4)*4;
    for(const arr of newIndices){out.set(new Uint8Array(arr.buffer),dest);dest+=arr.byteLength;}
    return out.buffer;
}
