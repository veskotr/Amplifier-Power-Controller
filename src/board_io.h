#pragma once

#include "hss_result.h"
#include "sequencer.h"

void board_amp_init(void);
void board_amp_apply(AmpOutputs outputs);
hss_result_t board_ac_init(void);
bool board_ac_present(uint32_t *now_ms);
void board_ac_reset(void);
