#include "string_processor.h"

#include <algorithm>
#include <cctype>
#include <cstring>
#include <string>

void process_string(char* str, std::size_t buffer_size)
{
    if (str == nullptr || buffer_size == 0) {
        return;
    }

    const std::size_t length = std::strlen(str);

    if (length + 1 > buffer_size) {
        str[0] = '\0';
        return;
    }

    std::string digits(str, length);

    std::sort(digits.begin(), digits.end(), std::greater<char>());

    std::string result;
    result.reserve(length * 2 + 1);

    for (char ch : digits) {
        if ((ch - '0') % 2 == 0) {
            result += "KB";
        } else {
            result += ch;
        }
    }

    if (result.size() + 1 > buffer_size) {
        str[0] = '\0';
        return;
    }

    std::memcpy(str, result.c_str(), result.size() + 1);
}

int calculate_sum(const char* str)
{
    if (str == nullptr) {
        return 0;
    }

    int sum = 0;

    for (const char* p = str; *p != '\0'; ++p) {
        if (std::isdigit(static_cast<unsigned char>(*p))) {
            sum += *p - '0';
        }
    }

    return sum;
}

bool analyze_sum(int sum)
{
    return sum > 2 && sum % 32 == 0;
}
