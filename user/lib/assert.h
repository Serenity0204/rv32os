#ifndef ASSERT_H
#define ASSERT_H

#include "stdlib.h"

#define assert(x) ((x) ? (void)0 : abort())

#endif
