#include "platform.h"

#include <stdio.h>

#if defined(__APPLE__)
#include <TargetConditionals.h>
#endif

static const char *system_name(void) {
#if defined(_WIN32)
    return "windows";
#elif defined(__ANDROID__)            /* before __linux__: Android defines both */
    return "android";
#elif defined(__APPLE__) && TARGET_OS_IPHONE
    return "ios";
#elif defined(__APPLE__)
    return "macos";
#elif defined(__linux__)
    return "linux";
#else
    return "unknown";
#endif
}

static const char *processor_name(void) {
#if defined(__aarch64__) || defined(_M_ARM64)
    return "arm64";
#elif defined(__x86_64__) || defined(_M_X64)
    return "x86_64";
#elif defined(__arm__)
    return "armv7";
#else
    return "unknown";
#endif
}

size_t platform_describe(char *buf, size_t size) {
    const int n = snprintf(buf, size, "hello from %s %s", system_name(), processor_name());
    return n > 0 && (size_t)n < size ? (size_t)n : 0;
}
