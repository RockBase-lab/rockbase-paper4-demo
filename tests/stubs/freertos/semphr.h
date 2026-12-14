#pragma once
using SemaphoreHandle_t=void*;
inline void* xSemaphoreCreateMutex() { return reinterpret_cast<void*>(1); }
inline int xSemaphoreTake(void*,int) { return 1; }
inline void xSemaphoreGive(void*) {}
inline void vSemaphoreDelete(void*) {}
