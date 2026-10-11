#pragma once
#include "types.hpp"
#include <cctype>

namespace hc {
    inline size_t concat_call_end(tc::StrView code, size_t open) {
        size_t parentheses = 1;
        char quote = 0;
        bool escaped = false;

        for (size_t index = open + 1; index < code.size(); ++index) {
            const char current = code[index];
            if (quote != 0) {
                if (escaped) {
                    escaped = false;
                } else if (current == '\\') {
                    escaped = true;
                } else if (current == quote) {
                    quote = 0;
                }
                continue;
            }

            if (current == '"' || current == '\'') {
                quote = current;
            } else if (current == '(') {
                ++parentheses;
            } else if (current == ')' && --parentheses == 0) {
                return index;
            }
        }

        return tc::String::npos;
    }

    inline std::vector<tc::StrView> concat_arguments(tc::StrView code) {
        std::vector<tc::StrView> arguments;
        size_t argument_begin = 0;
        size_t parentheses = 0;
        size_t brackets = 0;
        size_t braces = 0;
        char quote = 0;
        bool escaped = false;

        for (size_t index = 0; index <= code.size(); ++index) {
            if (index == code.size() ||
                (code[index] == ',' && quote == 0 && parentheses == 0 && brackets == 0 && braces == 0)) {
                size_t begin = argument_begin;
                size_t end = index;
                while (begin < end && std::isspace(static_cast<unsigned char>(code[begin])))
                    ++begin;
                while (end > begin && std::isspace(static_cast<unsigned char>(code[end - 1])))
                    --end;
                if (begin < end)
                    arguments.push_back(code.substr(begin, end - begin));
                argument_begin = index + 1;
                continue;
            }

            const char current = code[index];
            if (quote != 0) {
                if (escaped) {
                    escaped = false;
                } else if (current == '\\') {
                    escaped = true;
                } else if (current == quote) {
                    quote = 0;
                }
                continue;
            }

            if (current == '"' || current == '\'') {
                quote = current;
            } else if (current == '(') {
                ++parentheses;
            } else if (current == ')' && parentheses > 0) {
                --parentheses;
            } else if (current == '[') {
                ++brackets;
            } else if (current == ']' && brackets > 0) {
                --brackets;
            } else if (current == '{') {
                ++braces;
            } else if (current == '}' && braces > 0) {
                --braces;
            }
        }

        return arguments;
    }

    inline tc::String concat(tc::StrView code) {
        tc::String result;
        size_t index = 0;

        while (index < code.size()) {
            if (code[index] == '"' || code[index] == '\'') {
                const char quote = code[index];
                const size_t begin = index++;
                bool escaped = false;
                while (index < code.size()) {
                    const char current = code[index++];
                    if (escaped) {
                        escaped = false;
                    } else if (current == '\\') {
                        escaped = true;
                    } else if (current == quote) {
                        break;
                    }
                }
                result.append(code.data() + begin, index - begin);
                continue;
            }

            if (std::isalpha(static_cast<unsigned char>(code[index])) || code[index] == '_') {
                const size_t name_begin = index++;
                while (index < code.size() &&
                    (std::isalnum(static_cast<unsigned char>(code[index])) || code[index] == '_'))
                    ++index;

                const tc::StrView name = code.substr(name_begin, index - name_begin);
                size_t open = index;
                while (open < code.size() && std::isspace(static_cast<unsigned char>(code[open])))
                    ++open;

                if ((name == "concat" || name == "concat_with") && open < code.size() && code[open] == '(') {
                    const size_t close = concat_call_end(code, open);
                    if (close != tc::String::npos) {
                        const auto arguments = concat_arguments(code.substr(open + 1, close - open - 1));
                        const size_t first = name == "concat_with" ? 1 : 0;
                        const tc::String separator = name == "concat_with" && !arguments.empty()
                            ? tc::String(arguments.front())
                            : name == "concat" ? ":" : "";

                        for (size_t argument = first; argument < arguments.size(); ++argument) {
                            if (argument > first)
                                result += separator;
                            result += concat(arguments[argument]);
                        }

                        index = close + 1;
                        continue;
                    }
                }

                result.append(code.data() + name_begin, index - name_begin);
                continue;
            }

            result += code[index++];
        }

        return result;
    }
}