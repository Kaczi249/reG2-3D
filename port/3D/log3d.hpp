#pragma once
// A line of the 3D renderers to stderr and to reG23D.log (turn 1193). What went wrong with a shader, a frame buffer or Vulkan used
// to go to stderr alone, which nobody has who starts the game with a double click.
#include <cstdarg>
#include <cstdio>
#include <cstring>

void port_LogText(const char* text); // compat/src/log.cpp

#if defined(__GNUC__) || defined(__clang__)
__attribute__((format(printf, 1, 2)))
#endif
inline void PortLog3D(const char* pFormat, ...)
{
    constexpr int kMost = 400; // a failure that comes back every frame must not fill the disk
    static int sLines;
    char text[3072];
    va_list args;
    va_start(args, pFormat);
    vsnprintf(text, sizeof(text), pFormat, args);
    va_end(args);
    fprintf(stderr, "%s", text);
    if (sLines >= kMost)
    {
        return;
    }
    // A driver's message has lines of its own: each of them under the tag of the first.
    char tag[40] = "";
    const char* pEnd = strchr(text, ']');
    if (text[0] == '[' && pEnd && pEnd - text < 32)
    {
        memcpy(tag, text, static_cast<size_t>(pEnd - text) + 1);
        tag[pEnd - text + 1] = 0;
    }
    bool first = true;
    for (char* pLine = text; *pLine && sLines < kMost;)
    {
        char* pEol = strchr(pLine, '\n');
        if (pEol)
        {
            *pEol = 0;
        }
        if (*pLine)
        {
            char line[3100];
            snprintf(line, sizeof(line), "%s%s%s\n", first ? "" : tag, first ? "" : " | ", pLine);
            port_LogText(line);
            first = false;
            if (++sLines == kMost)
            {
                port_LogText("[render3d] no more lines of the renderers from here on\n");
            }
        }
        if (!pEol)
        {
            break;
        }
        pLine = pEol + 1;
    }
}
