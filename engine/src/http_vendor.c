/* Adaptação de compilação, sem alterar as fontes oficiais do CivetWeb 1.16.
 * MinGW.org 6.3 declara timespec com um identificador diferente de MinGW-w64.
 * Estas são inclusões da biblioteca padrão, não dependências adicionais. */
#include <ctype.h>
#include <limits.h>
#include <wchar.h>
#include <time.h>
#if defined(__MINGW32__) && defined(__struct_timespec_defined)
#ifndef _TIMESPEC_DEFINED
#define _TIMESPEC_DEFINED
#endif
#endif
#include "../vendor/civetweb/src/civetweb.c"
