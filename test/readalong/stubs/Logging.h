#pragma once
inline int logErrors = 0;
#define LOG_ERR(...) (++logErrors)
