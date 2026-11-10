/* Host-only link fixtures: AArch64 register veneers are never executed on x86. */
#include <stdlib.h>
void display_processor_veneer(void) { abort(); }
void display_free_veneer(void) { abort(); }
