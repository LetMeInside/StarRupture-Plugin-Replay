#pragma once

// Replaces logging only so the production lifecycle translation unit can be
// compiled without ModLoader headers. No lifecycle behavior is substituted.
#define LOG_INFO(...) ((void)0)
#define LOG_WARN(...) ((void)0)
#define LOG_ERROR(...) ((void)0)
