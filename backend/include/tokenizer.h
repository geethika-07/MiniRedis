#pragma once

#include <string>
#include <vector>

// Splits whitespace-delimited tokens while preserving quoted spaces.
bool tokenize(const std::string& line, std::vector<std::string>& tokens, std::string& error);
