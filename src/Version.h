#pragma once

// Single source for the Hub, log, Windows version resource and release tooling.
#define WMP_MAJOR 1
#define WMP_MINOR 1
#define WMP_PATCH 4

#define WMP_STR_IMPL(n) #n
#define WMP_STR(n) WMP_STR_IMPL(n)
#define WMP_VERSION_EXPAND(a,b,c) WMP_STR(a.b.c)
#define WMP_VERSION WMP_VERSION_EXPAND(WMP_MAJOR,WMP_MINOR,WMP_PATCH)
#define WMP_WIDE_IMPL(s) L##s
#define WMP_WIDE(s) WMP_WIDE_IMPL(s)
#define WMP_VERSION_W WMP_WIDE(WMP_VERSION)
#define WMP_VERSION_TUPLE WMP_MAJOR,WMP_MINOR,WMP_PATCH,0
#define WMP_DISPLAY_NAME L"外观管理器"
