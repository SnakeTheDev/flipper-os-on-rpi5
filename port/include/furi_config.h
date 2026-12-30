#pragma once
#define FURI_CFG_LOG_LEVEL 4
#define FURI_CONFIG_THREAD_MAX_PRIORITIES 32
#ifndef _ATTRIBUTE
#define _ATTRIBUTE(attrs) __attribute__(attrs)
#endif
#ifndef _PARAMS
#define _PARAMS(paramlist) paramlist
#endif
#define FURI_HAS_NO_REGS
