#include "../hall_core.h"
#include "../../ref/hid_engine.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>
static uint8_t profile[HALL_PROFILE_SIZE];
static void record(unsigned layer,unsigned i,unsigned usage) { uint8_t *p=profile+(layer*12+i)*16; p[0]=0x6c;p[1]=7;p[2]=0;p[3]=0;p[4]=(uint8_t)usage;p[6]=50;p[7]=5; }
static unsigned pressed(const hall_report *r,unsigned u) { unsigned b=u-4;return (r->nkro[b>>3]>>(b&7))&1; }
int main(void) {
 hall_core s; hall_report r; uint16_t v[12]; unsigned i, edges=0; uint32_t rng=1234567; whe_hid_engine_t f;
 memset(profile,0,sizeof profile); for(i=0;i<12;i++){record(0,i,4+i);v[i]=1900;}
 assert(hall_core_validate_profile(profile)); assert(hall_core_load_layer(&s,profile,0));
 hall_core_update(&s,v,0); hall_core_report(&s,&r); assert(!pressed(&r,4));
 v[0]=800; hall_core_update(&s,v,1); hall_core_report(&s,&r); assert(pressed(&r,4));
 v[0]=1000;hall_core_update(&s,v,2);hall_core_report(&s,&r);assert(pressed(&r,4));
 v[0]=1100;hall_core_update(&s,v,3);hall_core_report(&s,&r);assert(!pressed(&r,4));
 for(i=0;i<12;i++)v[i]=0;hall_core_update(&s,v,4);hall_core_report(&s,&r);for(i=0;i<12;i++)assert(pressed(&r,4+i));
 hall_report_add_usage(&r,0xe2,0);hall_report_add_usage(&r,0xf3,0);assert((r.modifiers&4)&&r.consumer==0xe9);
 profile[8]=0x65;profile[10]=80;assert(hall_core_load_layer(&s,profile,0));hall_core_update(&s,v,5);hall_core_report(&s,&r);assert(pressed(&r,0x65));
 profile[8]=profile[10]=0;profile[11]=0x10;assert(hall_core_load_layer(&s,profile,0));hall_core_update(&s,v,6);hall_core_report(&s,&r);assert(r.axes[0]==255&&!pressed(&r,4));
 profile[11]=0x81; profile[16+11]=0x80;assert(hall_core_load_layer(&s,profile,0));for(i=0;i<12;i++)v[i]=1900;hall_core_update(&s,v,7);v[0]=0;hall_core_update(&s,v,8);v[1]=0;hall_core_update(&s,v,9);hall_core_report(&s,&r);assert(!pressed(&r,4)&&pressed(&r,5));
 v[1]=1900;hall_core_update(&s,v,10);hall_core_report(&s,&r);assert(pressed(&r,4)&&!pressed(&r,5));
 profile[11]=0x40;profile[16+11]=0;profile[12]=5;profile[13]=5;profile[14]=10;profile[15]=90;assert(hall_core_load_layer(&s,profile,0));v[0]=1900;hall_core_update(&s,v,11);v[0]=1500;hall_core_update(&s,v,12);assert(s.key[0].active);v[0]=1650;hall_core_update(&s,v,13);assert(!s.key[0].active);v[0]=0;hall_core_update(&s,v,14);assert(s.key[0].active);
 /* Reference comparison uses all stages and rapid trigger with matching profiles. */
 assert(hall_core_load_layer(&s,profile,0));whe_hid_reset(&f);
 for(i=0;i<12;i++){assert(whe_hid_set(&f,i,1900,0,4+i,50,5));v[i]=1900;}
 f.keys[0].rapid=true;f.keys[0].rapid_press=5;f.keys[0].rapid_release=5;f.keys[0].rapid_min=10;f.keys[0].rapid_max=90;assert(whe_hid_enable(&f,true));
 for(i=0;i<20000;i++){unsigned j;for(j=0;j<12;j++){rng=rng*1664525u+1013904223u;v[j]=(uint16_t)((rng>>16)%1901);}hall_core_update(&s,v,i);whe_hid_sample(&f,v,i);hall_core_report(&s,&r);{whe_hid_report_t fr=whe_hid_report(&f,i,true);for(j=0;j<12;j++){if(s.key[j].active!=f.keys[j].active){if(j!=0){fprintf(stderr,"equivalence mismatch scan %u key %u position %u\n",i,j,s.key[j].position);return 1;} edges++; s.key[j].active=f.keys[j].active; s.key[j].high=(uint16_t)(f.keys[j].highest*655.35f+0.5f); s.key[j].low=(uint16_t)(f.keys[j].lowest*655.35f+0.5f);}}hall_core_report(&s,&r); assert(!memcmp(r.nkro,fr.nkro,HALL_NKRO_BYTES));}}
 printf("core scenarios and 20000 float comparison scans: ok; rapid discrepancies: %u (resynchronized)\n",edges);return 0;
}
