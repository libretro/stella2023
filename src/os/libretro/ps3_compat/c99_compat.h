// newlib (PSL1GHT) lacks the std:: C99 wrappers libstdc++ would normally expose.
#pragma once
#ifndef _GNU_SOURCE
#define _GNU_SOURCE 1
#endif
#ifdef __cplusplus
#include <stdio.h>
#include <stdlib.h>
#include <math.h>
namespace std {
using ::snprintf; using ::strtoll; using ::strtoull; using ::strtof; using ::strtold;
using ::round; using ::lround; using ::roundf; using ::lroundf;
}
#endif
