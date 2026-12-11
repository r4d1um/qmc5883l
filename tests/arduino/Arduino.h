// SPDX-License-Identifier: MIT
// The few Arduino pieces Qmc5883l.cpp uses, for the host adapter test (tests/test_adapter.cpp).
#pragma once
#ifndef ARDUINO
#define ARDUINO 10819
#endif
#include <cmath>
#include <cstddef>
#include <cstdint>

extern uint32_t fakeMillis;
inline void delay(unsigned long ms) { fakeMillis += static_cast<uint32_t>(ms); }
inline uint32_t millis() { return fakeMillis; }
