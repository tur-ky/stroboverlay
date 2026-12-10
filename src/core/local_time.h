#pragma once
#include <cstdint>
#include <string>

// Local wall-clock time as whole seconds since 1970-01-01 00:00:00, with no time zone applied.
// KovaaK's file names and our logs are both local, so comparing them needs no conversion.
int64_t LocalSecondsFromParts(int year, int month, int day, int hour, int minute, int second);
int64_t NowLocalSeconds();

// "YYYY-MM-DD HH:MM:SS".
std::string FormatLocalSeconds(int64_t seconds);
bool ParseLocalSeconds(const std::string& text, int64_t& out);
