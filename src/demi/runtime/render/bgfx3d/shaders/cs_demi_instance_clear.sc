#include "bgfx_compute.sh"

// Single counter buffer, write-only at compute stage 0.
BUFFER_WO(instanceCounter, uint, 0);

NUM_THREADS(1, 1, 1)
void main()
{
	instanceCounter[0] = 0u;
}
