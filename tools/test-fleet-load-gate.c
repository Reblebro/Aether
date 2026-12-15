#include "../fleet_load_gate.h"
#include <assert.h>
#include <stdio.h>

enum { TARGETS=6, TICK_MS=100, FIXTURE_LOAD_MS=2000 };

static unsigned run(int lite){
 FleetLoadGate gate={0};
 int done[TARGETS]={0};
 unsigned sent=0,peak=0;
 for(int ms=TICK_MS;ms<20000&&sent<TARGETS;ms+=TICK_MS){
  unsigned pending=0;
  for(unsigned i=0;i<sent;i++)pending+=(done[i]>ms);
  if(lite){
   enum FleetLoadDecision d=fleet_load_decide(&gate,pending,ms);
   assert(d!=FLEET_LOAD_DEFER);
   if(d==FLEET_LOAD_WAIT)continue;
  }
  done[sent++]=ms+FIXTURE_LOAD_MS;
  if(++pending>peak)peak=pending;
 }
 assert(sent==TARGETS);
 return peak;
}

static int mem_low(const char *text){
 FILE *f=tmpfile();assert(f);
 fputs(text,f);rewind(f);
 int low=fleet_mem_low(f);fclose(f);return low;
}

int main(void){
 assert(mem_low("MemTotal: 16108012 kB\nMemAvailable: 65372 kB\n"));
 assert(mem_low("MemTotal: 16108012 kB\nMemAvailable: 786432 kB\n"));
 assert(mem_low("MemTotal: 16108012 kB\nMemAvailable: 1433600 kB\n"));
 assert(!mem_low("MemTotal: 16108012 kB\nMemAvailable: 1572864 kB\n"));
 assert(mem_low("MemTotal: 8388608 kB\nMemAvailable: 1000000 kB\n"));
 assert(!mem_low("MemTotal: 8388608 kB\nMemAvailable: 1048576 kB\n"));
 assert(mem_low("MemTotal: 4194304 kB\nMemAvailable: 500000 kB\n"));
 assert(!mem_low("MemTotal: 4194304 kB\nMemAvailable: 600000 kB\n"));
 assert(!mem_low("MemTotal: 16108012 kB\n"));
 assert(!mem_low("MemTotal: 16108012 kB\nMemAvailable: 1 MB\n"));
 assert(!mem_low("MemAvailable: 1 kB\nMemAvailable: 2 kB\nMemTotal: 16108012 kB\n"));
 assert(!mem_low("MemAvailable: -1 kB\nMemTotal: 16108012 kB\n"));
 assert(!mem_low("MemAvailable: 20000000 kB\nMemTotal: 16108012 kB\n"));
 puts("PASS Linux RAM floor for low, sufficient and invalid samples");
 unsigned baseline=run(0),lite=run(1);
 assert(baseline==6&&lite==2);
 printf("Simulated peak overlapping starts for six two-second offline loads: %u -> %u\n",baseline,lite);
 FleetLoadGate gate={0};
 assert(fleet_load_decide(&gate,2,0)==FLEET_LOAD_WAIT);
 assert(fleet_load_decide(&gate,2,14999)==FLEET_LOAD_WAIT);
 assert(fleet_load_decide(&gate,2,15000)==FLEET_LOAD_DEFER);
 assert(fleet_load_decide(&gate,1,15000)==FLEET_LOAD_START);
 assert(fleet_load_decide(&gate,2,15100)==FLEET_LOAD_WAIT);
 assert(fleet_load_decide(&gate,2,30099)==FLEET_LOAD_WAIT);
 assert(fleet_load_decide(&gate,1,30100)==FLEET_LOAD_START);
 puts("PASS slow loads defer untouched slots; completion starts a fresh wait window");
}
