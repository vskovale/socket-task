#pragma once

#include <cstddef>

#ifdef __cplusplus
extern "C" {
#endif

// Sorts digits in descending order and replaces every even digit with "KB".
// The caller must provide a buffer large enough for the result.
void process_string(char* str, std::size_t buffer_size);

// Returns the sum of all numeric characters in the string.
int calculate_sum(const char* str);

// Returns true when the sum is greater than 2 and divisible by 32.
bool analyze_sum(int sum);

#ifdef __cplusplus
}
#endif
