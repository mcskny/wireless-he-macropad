#include "../packet.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>
int main(void) {
    uint8_t b[7], out[12]; proto_fast p = {0, 0x3fff, {1,2,3,4}}, q;
    proto_telemetry_rx rx; unsigned i;
    const proto_slot_type slots[8] = {PROTO_JOYSTICK, PROTO_TELEMETRY_0, PROTO_TELEMETRY_1, PROTO_TELEMETRY_2, PROTO_JOYSTICK, PROTO_STATUS, PROTO_ENCODER, PROTO_JOYSTICK};
    for (i=0; i<256; ++i) {
        p.seq=(uint8_t)i; assert(proto_slot_for_seq(p.seq)==slots[i%8]);
        assert(proto_fast_encode(b,sizeof b,&p)); assert(proto_fast_decode(&q,b,sizeof b));
        assert(q.seq==p.seq && q.keys==p.keys && !memcmp(q.slot,p.slot,4));
    }
    p.keys=0x4000; assert(!proto_fast_encode(b,sizeof b,&p)); b[2]=0x80; assert(!proto_fast_decode(&q,b,sizeof b));
    assert(!proto_fast_decode(&q,b,6)); assert(!proto_fast_encode(NULL,7,&p));
    proto_telemetry_reset(&rx); p.keys=0;
    for (i=249; i<=251; ++i) { p.seq=(uint8_t)i; memset(p.slot,(int)i,4); assert(proto_telemetry_feed(&rx,&p,out)==(i==251)); }
    assert(out[0]==249 && out[4]==250 && out[8]==251);
    p.seq=1; memset(p.slot,1,4); assert(!proto_telemetry_feed(&rx,&p,out));
    p.seq=3; assert(!proto_telemetry_feed(&rx,&p,out));
    p.seq=2; assert(!proto_telemetry_feed(&rx,&p,out));
    p.seq=3; assert(!proto_telemetry_feed(&rx,&p,out));
    p.seq=255; assert(!proto_telemetry_feed(&rx,&p,out)); p.seq=0; assert(!proto_telemetry_feed(&rx,&p,out));
    for(i=1;i<=3;i++) {p.seq=(uint8_t)i; memset(p.slot,(int)i,4); assert(proto_telemetry_feed(&rx,&p,out)==(i==3));}
    assert(out[0]==1 && out[4]==2 && out[8]==3);
    {
        uint8_t frame[251], src[246], dst[246], type, n; uint16_t id; size_t size;
        for (i=0;i<sizeof src;i++) src[i]=(uint8_t)i;
        assert(proto_control_encode(frame,sizeof frame,&size,4,0xabcd,src,246));
        assert(size==251 && proto_control_decode(frame,size,&type,&id,dst,sizeof dst,&n));
        assert(type==4 && id==0xabcd && n==246 && !memcmp(src,dst,246));
        assert(!proto_control_decode(frame,size-1,&type,&id,dst,sizeof dst,&n));
        assert(!proto_control_decode(frame,size,&type,&id,dst,245,&n));
        assert(!proto_control_encode(frame,250,&size,4,1,src,246));
        frame[0]=2; assert(!proto_control_decode(frame,251,&type,&id,dst,sizeof dst,&n));
        assert(proto_control_encode(frame,sizeof frame,&size,1,0,NULL,0));
        assert(proto_control_decode(frame,size,&type,&id,NULL,0,&n) && n==0);
    }
    puts("packet tests passed"); return 0;
}
