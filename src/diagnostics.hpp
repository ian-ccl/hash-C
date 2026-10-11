#ifndef DIAGNOSTICS_HPP
#define DIAGNOSTICS_HPP

#include "../libs/transcode/transcode.hpp"

#include <algorithm>
#include <cstddef>
#include <iostream>
#include <string>
#include <vector>

namespace hc {

    struct Diagnostic {
        std::string phase;
        std::string message;
        size_t offset;
    };

    class Diagnostics {
        const tc::Source& source;
        std::vector<Diagnostic> entries;

    public:
        explicit Diagnostics(const tc::Source& source)
            : source(source) {
        }

        void error(
            const char* phase,
            const std::string& message,
            size_t offset
        ) {
            const size_t safe_offset =
                std::min(offset, source.source.size());
            for (const Diagnostic& entry : entries) {
                if (
                    entry.phase == phase &&
                    entry.message == message &&
                    entry.offset == safe_offset
                ) {
                    return;
                }
            }

            entries.push_back({
                phase,
                message,
                safe_offset
            });
        }

        bool has_errors() const {
            return !entries.empty();
        }

        void print(std::ostream& out = std::cerr) const {
            for (const Diagnostic& diagnostic : entries) {
                const tc::Position position =
                    source.position(diagnostic.offset);

                size_t line_start = diagnostic.offset;
                while (
                    line_start > 0 &&
                    source.source[line_start - 1] != '\n'
                ) {
                    --line_start;
                }

                size_t line_end = diagnostic.offset;
                while (
                    line_end < source.source.size() &&
                    source.source[line_end] != '\n'
                ) {
                    ++line_end;
                }

                const size_t line_number =
                    position.line == 0
                        ? 1
                        : position.line;
                const size_t column =
                    position.column == 0
                        ? 1
                        : position.column;
                const size_t gutter_width =
                    std::to_string(line_number).size();

                out
                    << "error[" << diagnostic.phase << "]: "
                    << diagnostic.message << '\n'
                    << " --> " << source.name << ':'
                    << line_number << ':' << column << '\n'
                    << std::string(gutter_width + 1, ' ')
                    << "|\n"
                    << ' ' << line_number << " | ";

                size_t visual_column = 1;
                for (
                    size_t i = line_start;
                    i < std::min(diagnostic.offset, line_end);
                    ++i
                ) {
                    visual_column +=
                        source.source[i] == '\t' ? 4 : 1;
                }

                for (size_t i = line_start; i < line_end; ++i) {
                    if (source.source[i] == '\t') {
                        out << "    ";
                    } else {
                        out << source.source[i];
                    }
                }

                out << '\n'
                    << std::string(gutter_width + 1, ' ')
                    << "| "
                    << std::string(
                        visual_column > 1 ? visual_column - 2 : 0,
                        ' '
                    )
                    << "^\n";
            }
        }
    };

}

#endif
