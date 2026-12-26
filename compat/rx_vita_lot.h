/* rx_vita_lot.c */
#pragma once
#include <stdint.h>
typedef struct { uint32_t bytes; int runs, unlike; } lot_facts; /* memory of its own, in how many runs; pieces that should have been the same and were not */
void lot_borrow(uint8_t* at, uint8_t* (*theirs)(uint32_t) /* rx_vita_range of the first core */, void* (*take)(uint32_t), void (*drop)(void*));
int lot_settle(lot_facts* f); /* 0: no memory */
