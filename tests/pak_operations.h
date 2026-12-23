#ifndef PAK_OPERATIONS_H
#define PAK_OPERATIONS_H

#include "recomp.h"

typedef struct {
    recomp_func_t *open, *create, *find, *transfer, *remove, *count, *free_bytes, *describe, *refresh, *mount;
} PakOperations;

extern const PakOperations rom_pak_operations;
extern const PakOperations native_pak_operations;

recomp_func_t* pak_dependency(uint32_t address);

#endif
