#pragma once
#include <string>
#include <vector>

// Small helpers for the append-only CSV files kept beside the exe.
std::string Utf8FromWide(const std::wstring& wide);
std::wstring WideFromUtf8(const std::string& utf8);

// Quotes a field only when it needs it.
std::string CsvField(const std::string& text);
std::vector<std::string> SplitCsvLine(const std::string& line);

// Reads a whole file with shared access, so another program may keep it open. False when it
// can't be opened or is bigger than maxBytes.
bool ReadWholeFile(const std::wstring& path, std::string& out, size_t maxBytes);
std::vector<std::string> SplitLines(const std::string& text);

// Adds one line, creating the folder and writing header first when the file is new.
bool AppendCsvLine(const std::wstring& path, const std::string& header, const std::string& line);
