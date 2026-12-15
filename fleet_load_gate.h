#ifndef AETHER_FLEET_LOAD_GATE_H
#define AETHER_FLEET_LOAD_GATE_H
#include <stdint.h>
#include <stdio.h>
#include <inttypes.h>
#include <string.h>

static inline int fleet_mem_low(FILE *input){
 /* MemAvailable includes reclaimable cache. Treat absent, duplicated or
  * malformed values as unknown; keep the existing count/pace limits. */
 uint64_t available=0,total=0;
 unsigned seen=0;
 char line[128],unit[8],trailing;
 for(unsigned i=0;i<64&&fgets(line,sizeof line,input);i++){
  const char *field=line;
  uint64_t *out;
  unsigned flag;
  if(!strncmp(field,"MemTotal:",9)){out=&total;flag=1;field+=9;}
  else if(!strncmp(field,"MemAvailable:",13)){out=&available;flag=2;field+=13;}
  else continue;
  field+=strspn(field," \t");
  if((seen&flag)||*field<'0'||*field>'9'||
     sscanf(field,"%" SCNu64 " %7s %c",out,unit,&trailing)!=2||strcmp(unit,"kB"))return 0;
  seen|=flag;
 }
 if(seen!=3||!total||available>total)return 0;
 uint64_t floor=total/8;
 if(floor<256u*1024)floor=256u*1024;
 /* Prefer headroom over another start when renderers are still growing. */
 if(floor>1536u*1024)floor=1536u*1024;
 return available<floor;
}

static inline int fleet_system_mem_low(void){
#ifdef __linux__
 FILE *input=fopen("/proc/meminfo","r");
 if(input){int low=fleet_mem_low(input);fclose(input);return low;}
#endif
 return 0;
}

enum FleetLoadDecision { FLEET_LOAD_START, FLEET_LOAD_WAIT, FLEET_LOAD_DEFER };
enum { FLEET_LOAD_PARALLEL=2, FLEET_LOAD_LIMIT_MS=15000 };

typedef struct {
 int waiting;
 int64_t since_ms;
} FleetLoadGate;

/* No stored deadlines survive the explicit Load chats command. */
static inline enum FleetLoadDecision
fleet_load_decide(FleetLoadGate *gate,unsigned in_flight,int64_t now_ms){
 if(in_flight<FLEET_LOAD_PARALLEL){gate->waiting=0;return FLEET_LOAD_START;}
 if(!gate->waiting){gate->waiting=1;gate->since_ms=now_ms;}
 return now_ms-gate->since_ms>=FLEET_LOAD_LIMIT_MS?FLEET_LOAD_DEFER:FLEET_LOAD_WAIT;
}
#endif
