#include "hall_core.h"
#include <string.h>

static bool valid_usage(unsigned u) { return (u>=4 && u<=0x65) || (u>=0xe0 && u<=0xe7) || (u>=0xf0 && u<=0xfa); }
static uint16_t pct(unsigned p) { return (uint16_t)((p * 65535u + 99u) / 100u); }
static unsigned get16(const uint8_t *p) { return p[0] | ((unsigned)p[1]<<8); }

bool hall_core_load_layer(hall_core *s, const uint8_t *profile, unsigned layer) {
 hall_core t; unsigned i; bool pair=false;
 if (!s || !profile || layer>=HALL_LAYERS) return false;
 memset(&t,0,sizeof t); t.socd_last=-1;
 for(i=0;i<HALL_KEYS;i++) {
  const uint8_t *p=profile+(layer*HALL_KEYS+i)*HALL_RECORD_SIZE;
  hall_key *k=&t.key[i]; unsigned a=get16(p), b=get16(p+2), d=a>b?a-b:b-a, j;
  if(!p[4]) { for(j=0;j<16;j++) if(p[j]) return false; continue; }
  if(a>4095 || b>4095 || d<30 || !valid_usage(p[4]) || (p[4]>=0xf0 && p[5]) || !p[6] || p[6]>100 || p[7]>=p[6]) return false;
  if ((!p[8] && (p[9] || p[10])) || (p[8] && (!valid_usage(p[8]) || (p[8]>=0xf0 && p[9]) || p[10]<=p[6] || p[10]>100))) return false;
  /* Bit 4 selects axis mode; usage 4..7 selects the axis. */
  if(p[11]&0x20) return false;
  if((p[11]&0x80) ? ((p[11]&15)>=HALL_KEYS || (p[11]&15)==i) : ((p[11]&15)!=0)) return false;
  if(p[11]&0x10) { if(p[8] || p[9] || p[10] || p[4]<4 || p[4]>7) return false; k->axis=(uint8_t)(p[4]-3); }
  k->released=(uint16_t)a; k->pressed=(uint16_t)b; k->reciprocal=(uint32_t)((((uint64_t)65535u<<16)+d-1)/d);
  k->usage=p[4]; k->modifiers=p[5]; k->usage2=p[8]; k->modifiers2=p[9];
  k->point=pct(p[6]); k->release=pct(p[6]-p[7]); k->point2=pct(p[10]); k->release2=pct(p[10] >= p[7] ? p[10]-p[7] : 0);
  k->configured=true;
  if(p[11]&0x40) { if(!p[12] || !p[13] || p[12]>100 || p[13]>100 || p[14]>=p[15] || p[15]>100) return false;
   k->rapid=true; k->rt_press=pct(p[12]); k->rt_release=pct(p[13]); k->rt_min=pct(p[14]); k->rt_max=pct(p[15]);
  } else if(p[12] || p[13] || p[14] || p[15]) return false;
 }
 for(i=0;i<HALL_KEYS;i++) { const uint8_t *p=profile+(layer*HALL_KEYS+i)*16;
  if(p[11]&0x80) { unsigned o=p[11]&15; const uint8_t *q=profile+(layer*HALL_KEYS+o)*16;
   if(!p[4] || !q[4] || (q[11]&0x8f)!=(0x80|i)) return false;
   if(!pair) { t.socd_a=(uint8_t)i; t.socd_b=(uint8_t)o; pair=true; }
   else if(t.socd_a!=o || t.socd_b!=i) return false;
  }
 }
 t.socd_enabled=pair; *s=t; return true;
}
bool hall_core_validate_profile(const uint8_t *p) { hall_core s; unsigned i; if(!p)return false; for(i=0;i<HALL_LAYERS;i++) if(!hall_core_load_layer(&s,p,i)) return false; return true; }
static void update_key(hall_key *k, uint16_t adc) {
 int32_t delta; uint32_t p, span;
 if(!k->configured)return;
 delta=k->pressed>k->released?(int32_t)adc-k->released:(int32_t)k->released-adc;
 span=k->pressed>k->released?k->pressed-k->released:k->released-k->pressed;
 if(delta<=0)p=0; else if((uint32_t)delta>=span)p=65535; else p=(uint32_t)(((uint64_t)(uint32_t)delta*k->reciprocal+32768u)>>16);
 k->position=(uint16_t)p;
 if(k->rapid) {
  if(p<=k->rt_min) { k->active=false; k->high=k->low=(uint16_t)p; }
  else if(p>=k->rt_max) { k->active=true; k->high=k->low=(uint16_t)p; }
  else if(k->active) { if(p>k->high)k->high=(uint16_t)p; if(p+k->rt_release<k->high) { k->active=false; k->low=(uint16_t)p; } }
  else { if(p<k->low)k->low=(uint16_t)p; if(p>(uint32_t)k->low+k->rt_press) { k->active=true; k->high=(uint16_t)p; } }
 } else if(!k->active && p>=k->point) k->active=true; else if(k->active && p<k->release) k->active=false;
 if(k->usage2) { if(!k->active2 && p>=k->point2) k->active2=true; else if(k->active2 && p<k->release2) k->active2=false; }
}
void hall_core_update(hall_core *s,const uint16_t adc[HALL_KEYS],uint32_t now_us) {
 bool a=false,b=false;
 if(s->socd_enabled) { a=s->key[s->socd_a].active; b=s->key[s->socd_b].active; }
#define UPDATE(i) update_key(&s->key[i],adc[i])
 UPDATE(0); UPDATE(1); UPDATE(2); UPDATE(3); UPDATE(4); UPDATE(5); UPDATE(6); UPDATE(7); UPDATE(8); UPDATE(9); UPDATE(10); UPDATE(11);
#undef UPDATE
 if(s->socd_enabled) { bool na=s->key[s->socd_a].active&&!a, nb=s->key[s->socd_b].active&&!b; if(na&&nb)s->socd_last=-1; else if(na)s->socd_last=(int8_t)s->socd_a; else if(nb)s->socd_last=(int8_t)s->socd_b; }
 s->last_us=now_us;
}
void hall_report_add_usage(hall_report *r,uint8_t u,uint8_t mods) {
 static const uint16_t consumer[11]={0xcd,0xb6,0xb5,0xe9,0xea,0xe2,0x6f,0x70,0xb7,0xb3,0xb4};
 r->modifiers|=mods;
 if(u>=0xf0 && u<=0xfa) { if(!r->consumer)r->consumer=consumer[u-0xf0]; }
 else if(u>=0xe0 && u<=0xe7)r->modifiers|=(uint8_t)(1u<<(u-0xe0));
 else if(u>=4 && u<=0x65) { unsigned bit=u-4; r->nkro[bit>>3]|=(uint8_t)(1u<<(bit&7)); }
}
void hall_core_report(const hall_core *s,hall_report *out) {
 unsigned i; memset(out,0,sizeof *out);
 for(i=0;i<HALL_KEYS;i++) { const hall_key *k=&s->key[i];
  if(!k->configured)continue;
  if(k->axis) { uint8_t v=(uint8_t)(((uint32_t)k->position*255u+32767u)>>16); if(v>out->axes[k->axis-1])out->axes[k->axis-1]=v; continue; }
  if(s->socd_enabled && s->key[s->socd_a].active && s->key[s->socd_b].active && (i==s->socd_a || i==s->socd_b) && s->socd_last!=(int8_t)i)continue;
  if(k->active)hall_report_add_usage(out,k->usage,k->modifiers);
  if(k->active2)hall_report_add_usage(out,k->usage2,k->modifiers2);
 }
}
