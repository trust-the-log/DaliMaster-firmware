#pragma once
#include <stdint.h>
#include <stdbool.h>
#include "esp_err.h"

#define DALI_CMD_OFF                 0x00
#define DALI_CMD_UP                  0x01
#define DALI_CMD_DOWN                0x02
#define DALI_CMD_STEP_UP             0x03
#define DALI_CMD_STEP_DOWN           0x04
#define DALI_CMD_RECALL_MAX          0x05   
#define DALI_CMD_RECALL_MIN          0x06   
#define DALI_CMD_GOTO_LAST_LEVEL     0x0A   

#define DALI_CMD_QUERY_STATUS        0x90
#define DALI_CMD_QUERY_GEAR_PRESENT  0x91
#define DALI_CMD_QUERY_MISSING_SHORT 0x96   
#define DALI_CMD_QUERY_ACTUAL_LEVEL  0xA0

#define DALI_CMD_ADD_TO_GROUP        0x60
#define DALI_CMD_REMOVE_FROM_GROUP   0x70

#define DALI_SP_TERMINATE            0xA1
#define DALI_SP_DTR0                 0xA3
#define DALI_SP_INITIALISE           0xA5
#define DALI_SP_RANDOMISE            0xA7
#define DALI_SP_COMPARE              0xA9
#define DALI_SP_WITHDRAW             0xAB
#define DALI_SP_SEARCHADDRH          0xB1
#define DALI_SP_SEARCHADDRM          0xB3
#define DALI_SP_SEARCHADDRL          0xB5
#define DALI_SP_PROGRAM_SHORT        0xB7
#define DALI_SP_VERIFY_SHORT         0xB9
#define DALI_SP_QUERY_SHORT          0xBB

#define DALI_ADDR_BROADCAST_DAPC     0xFE   
#define DALI_ADDR_BROADCAST_CMD      0xFF   

#define DALI_NO_RESPONSE             0xFFFF
#define DALI_YES                     0xFF

esp_err_t dali_init(void);

void      dali_bus_lock(void);
void      dali_bus_unlock(void);

void      dali_send(uint8_t addr_byte, uint8_t cmd_byte);
void      dali_send_twice(uint8_t addr_byte, uint8_t cmd_byte);
uint16_t  dali_send_query(uint8_t addr_byte, uint8_t cmd_byte);

bool dali_send_raw(uint8_t bits, const uint8_t *bytes, bool wait_for_answer, uint16_t *answer);

void     dali_set_level(uint8_t short_addr, uint8_t level); 
void     dali_set_level_group(uint8_t group, uint8_t level);
void     dali_on(uint8_t short_addr);
void     dali_off(uint8_t short_addr);
void     dali_on_group(uint8_t group);
void     dali_off_group(uint8_t group);
void     dali_broadcast_off(void);

uint16_t dali_query_status(uint8_t short_addr);
int      dali_query_level(uint8_t short_addr); 

void     dali_identify(uint8_t short_addr);
void     dali_identify_stop(uint8_t short_addr);

void     dali_initialise(void);                       
void     dali_terminate(void);                        
void     dali_randomise(void);                        
bool     dali_compare(uint32_t search_addr);         
void     dali_set_search_addr(uint32_t addr);
void     dali_program_short_addr(uint8_t new_short);  
void     dali_withdraw(void);                          
uint8_t  dali_query_short_addr(void);                 
int      dali_count_unaddressed(void);               

typedef void (*dali_trace_cb_t)(uint8_t dir, const uint8_t *bytes, uint8_t nbytes, void *user);
void dali_set_trace_cb(dali_trace_cb_t cb, void *user);
