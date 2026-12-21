#ifndef WINNAMES_H
#define WINNAMES_H

typedef unsigned char BYTE;
typedef unsigned short WORD;
#ifdef _WIN32
typedef unsigned long DWORD;
#else
typedef unsigned int DWORD;
#endif
static_assert(sizeof(DWORD) == 4, "FATX requires 32-bit DWORDs");
typedef int INT32;
typedef long long INT64;
typedef unsigned long long UINT64;

typedef struct _WINFILETIME {
    DWORD dwHighDateTime;
    DWORD dwLowDateTime;
} WINFILETIME;

typedef short INT16;
typedef signed int INT24;

#endif // WINNAMES_H