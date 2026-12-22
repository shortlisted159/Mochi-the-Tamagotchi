// Loads the voice picked by MOCHI_VOICE at the top of mochi.ino. Every voice has the same lines, in the same order.
#pragma once
#if MOCHI_VOICE == 1
#include "src/voices/toddler.h"
#elif MOCHI_VOICE == 2
#include "src/voices/soft.h"
#elif MOCHI_VOICE == 3
#include "src/voices/bouncy.h"
#else
#include "src/voices/classic.h"
#endif
