#ifndef AETHER_FLEET_LOAD_GATE_H
#define AETHER_FLEET_LOAD_GATE_H
#include <stdint.h>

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
