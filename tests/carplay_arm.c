/* Compile-only C99 and C++98 consumers for the 32-bit ARM EABI. */
#include "f15_carplay_host.h"
#include "f15_card.h"
#include "f15_banner_provider.h"

#define CHECK_LAYOUT(name, test) typedef char check_##name[(test) ? 1 : -1]
CHECK_LAYOUT(target, sizeof(void*)==4 && sizeof(size_t)==4 && F15_CP_ABI==1);
CHECK_LAYOUT(storage, offsetof(f15_cp_host,storage)==8 && sizeof(f15_cp_host)==425992);
CHECK_LAYOUT(config, sizeof(f15_cp_config)==96 && offsetof(f15_cp_config,decoder)==76);
CHECK_LAYOUT(observation, sizeof(f15_cp_plan)==56 && sizeof(f15_cp_receipt)==64);
CHECK_LAYOUT(samples, sizeof(f15_cp_frame)==72 && offsetof(f15_cp_frame,picture)==28);
CHECK_LAYOUT(packet, sizeof(f15_cp_packet)==32 && offsetof(f15_cp_packet,bytes)==28);
CHECK_LAYOUT(card_frame, sizeof(f15_card_frame)==48 && offsetof(f15_card_frame,width)==36);
CHECK_LAYOUT(card, sizeof(f15_card)==171664 && offsetof(f15_card,surface)==56);
CHECK_LAYOUT(maneuver_status, sizeof(f15_maneuver_status)==48 && offsetof(f15_maneuver_status,priority)==40);
CHECK_LAYOUT(maneuver_sample, sizeof(f15_maneuver_sample)==72 && offsetof(f15_maneuver_sample,step)==56);
CHECK_LAYOUT(maneuver_session, sizeof(f15_maneuver_session)==171712 && offsetof(f15_maneuver_session,opened_ms)==171664);
CHECK_LAYOUT(display_status, sizeof(f15_display_status)==64 && offsetof(f15_display_status,destination)==48);
CHECK_LAYOUT(display_ticket, sizeof(f15_display_ticket)==32 && offsetof(f15_display_ticket,session)==16 &&
                           offsetof(f15_display_ticket,generation)==24);
CHECK_LAYOUT(display, sizeof(f15_display)==171696 && offsetof(f15_display,surface)==96);
CHECK_LAYOUT(owner, sizeof(f15_owner)==343408 && offsetof(f15_owner,consumer)==171712);
CHECK_LAYOUT(owner_ticket, sizeof(f15_owner_ticket)==32 && offsetof(f15_owner_ticket,display)==16);
CHECK_LAYOUT(banner_storage, sizeof(f15_banner_provider) < 4u*1024*1024);

static f15_cp_host host=F15_CP_INIT;

int arm_check_open(const f15_cp_config* config) {
  return f15_cp_open(&host,config);
}

uint32_t arm_check_step(uint64_t now,uint32_t route,const f15_cp_frame* frame,
                        const f15_cp_packet* packet) {
  return packet ? f15_cp_unit(&host,now,route,packet) : f15_cp_step(&host,now,route,frame);
}

int arm_check_close(void) {
  return f15_cp_close(&host);
}
