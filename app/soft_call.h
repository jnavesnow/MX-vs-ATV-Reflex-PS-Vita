#pragma once
extern int soft_on; void soft_begin(void); unsigned soft_end(int* pieces, int* files); void soft_gone(void* p); void* soft_had(void* p); /* what the heap gave: noted while soft_deep */ void soft_too(int thread);
