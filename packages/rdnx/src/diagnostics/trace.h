#pragma once

// A trace expression must have no game-side effects. Disabled builds never
// evaluate its arguments or require the corresponding diagnostic objects.
#ifdef RDNX_DIAGNOSTICS
#define RDNX_TRACE(expression) (expression)
#else
#define RDNX_TRACE(expression) ((void)0)
#endif
