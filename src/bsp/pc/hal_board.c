#include "hal_board.h"

const char * hal_board_name(void)
{
	return "pc";
}

uint32_t hal_build_id(void)
{
	return 0;
}

const char * hal_reset_cause(void)
{
	return "process start";
}
