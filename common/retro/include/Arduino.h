#pragma once

// The few Arduino calls the activities make. millis() counts the waits of the
// main loop: a reader app sleeps between inputs. GPL-3.0-or-later.
#include <stdint.h>

#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <cstring>

unsigned long millis();
void delay(unsigned long ms);
inline void yield() {}
