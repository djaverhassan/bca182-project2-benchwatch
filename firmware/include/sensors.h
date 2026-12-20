#pragma once
#include "model.h"
#ifndef AHT_MODEL
#define AHT_MODEL 21
#endif
void aht_init(void);
bool aht_measure(Sample *sample);
void sensors_read(Sample *sample);
