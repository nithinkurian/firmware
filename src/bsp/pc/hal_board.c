#include "hal_board.h"

//Shown in the boot banner
const char * hal_board_name(void)
{
	return "pc";
}

//The PC build has no build ID note in a known place, so the boot line shows build=00000000.
//Fault decoding (./build.sh decode) is board only.
uint32_t hal_build_id(void)
{
	return 0;
}

const char * hal_reset_cause(void)
{
	return "process start";
}
