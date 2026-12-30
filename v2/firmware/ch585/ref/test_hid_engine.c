#include <assert.h>
#include <stdio.h>
#include <string.h>
#include "hid_engine.h"
static bool empty(whe_hid_report_t r){whe_hid_report_t zero={0};return memcmp(&r,&zero,sizeof(r))==0;}
int main(void){
    whe_hid_engine_t e;whe_hid_reset(&e);uint16_t v[12];for(int i=0;i<12;i++)v[i]=1900;
    assert(!whe_hid_enable(&e,true));assert(!whe_hid_set(&e,1,1900,1890,4,74,5));
    assert(whe_hid_set(&e,1,1900,0,4,74,5));assert(whe_hid_enable(&e,true));
    assert(empty(whe_hid_report(&e,100,true)));whe_hid_sample(&e,v,1000);assert(empty(whe_hid_report(&e,1000,true)));
    v[1]=400;whe_hid_sample(&e,v,2000);assert(whe_hid_report(&e,2000,true).keys[0]==4);
    v[1]=500;whe_hid_sample(&e,v,3000);assert(whe_hid_report(&e,3000,true).keys[0]==4);
    v[1]=1000;whe_hid_sample(&e,v,4000);assert(empty(whe_hid_report(&e,4000,true)));
    v[1]=0;whe_hid_sample(&e,v,5000);assert(empty(whe_hid_report(&e,155001,true)));
    whe_hid_sample(&e,v,160000);assert(empty(whe_hid_report(&e,160000,false)));
    assert(!whe_hid_set(&e,2,1900,0,5,74,5));assert(whe_hid_enable(&e,false));
    for(unsigned i=0;i<7;i++)assert(whe_hid_set(&e,i,1900,0,4+i,50,5));
    assert(whe_hid_enable(&e,true));for(int i=0;i<7;i++)v[i]=0;whe_hid_sample(&e,v,200000);
    whe_hid_report_t r=whe_hid_report(&e,200000,true);for(int i=0;i<6;i++)assert(r.keys[i]==1);
    for(unsigned u=4;u<=10;u++)assert(whe_hid_nkro_pressed(&r,u));
    for(unsigned u=11;u<=0x65;u++)assert(!whe_hid_nkro_pressed(&r,u));
    assert(empty(whe_hid_report(&e,199999,true)));

    /* Duplicate usages across keys/stages do not trigger false 6KRO overflow and set one NKRO bit. */
    whe_hid_reset(&e);for(int i=0;i<12;i++)v[i]=1900;
    for(unsigned i=0;i<6;i++)assert(whe_hid_set_full(&e,i,1900,0,4+i,0,40,5,4,0,80));
    assert(whe_hid_set(&e,6,1900,0,4,40,5));
    assert(whe_hid_enable(&e,true));
    for(int i=0;i<7;i++)v[i]=0;
    whe_hid_sample(&e,v,300000);
    r=whe_hid_report(&e,300000,true);
    for(unsigned i=0;i<6;i++){assert(r.keys[i]==4+i);assert(whe_hid_nkro_pressed(&r,4+i));}
    assert(!whe_hid_nkro_pressed(&r,10));

    /* All 12 keys with two-stage usages (including 0x04..0x65 boundaries), modifiers, and media unaffected by >6 keys. */
    whe_hid_reset(&e);
    for(unsigned i=0;i<10;i++)assert(whe_hid_set_full(&e,i,1900,0,0x04+i,1u<<(i&3u),40,5,0x20+i,1u<<((i+4u)&7u),80));
    assert(whe_hid_set_full(&e,10,1900,0,0xe0,0,40,5,0x65,0,80));
    assert(whe_hid_set_full(&e,11,1900,0,0xf3,0,40,5,0x64,0,80));
    assert(whe_hid_enable(&e,true));
    for(int i=0;i<12;i++)v[i]=0;
    whe_hid_sample(&e,v,400000);
    r=whe_hid_report(&e,400000,true);
    for(int i=0;i<6;i++)assert(r.keys[i]==1);
    assert(r.modifier==0xff && r.consumer==0x00e9);
    for(unsigned i=0;i<10;i++){assert(whe_hid_nkro_pressed(&r,0x04+i));assert(whe_hid_nkro_pressed(&r,0x20+i));}
    assert(whe_hid_nkro_pressed(&r,0x64) && whe_hid_nkro_pressed(&r,0x65));
    assert((r.nkro[WHE_HID_NKRO_BYTES-1]&0xfcu)==0);

    /* Timeout and not-ready clear NKRO, 6KRO, modifiers, and consumer to neutral. */
    assert(empty(whe_hid_report(&e,400000+WHE_HID_TIMEOUT_US+1,true)));
    whe_hid_sample(&e,v,500000);
    assert(empty(whe_hid_report(&e,500000,false)));

    static const uint8_t desc[]={WHE_HID_REPORT_DESC_NKRO_KEYBOARD(1)};
    assert(sizeof(desc)==47 && desc[7]==1 && desc[27]==0x04 && desc[29]==0x65 && desc[37]==0x62);
    puts("HID engine: ok");
}
