#ifndef EMBED_HPP
#define EMBED_HPP

#include "../libs/transcode/transcode.hpp"

#include <cctype>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <sstream>
#include <string>
#include <string_view>

namespace hc {

    static std::string expand_embeds(
        std::string code,
        const std::string& filename
    )
    {
        constexpr std::string_view directive = "@embed";
        size_t search = 0;

        while (
            (search = code.find(directive, search))
            != std::string::npos
        ) {
            if (
                tc::is_commented(code, search) ||
                (
                    search + directive.size() < code.size() &&
                    (
                        std::isalnum(static_cast<unsigned char>(code[search + directive.size()])) ||
                        code[search + directive.size()] == '_'
                    )
                )
            ) {
                search += directive.size();
                continue;
            }

            const size_t directive_begin = search;
            size_t pos = search + directive.size();
            const auto skip_whitespace = [&] {
                while (
                    pos < code.size() &&
                    std::isspace(static_cast<unsigned char>(code[pos]))
                ) {
                    ++pos;
                }
            };
            const auto fail = [&](const std::string& message) -> void {
                std::cerr
                    << "error: " << message
                    << " in @embed directive at "
                    << filename << ':' << directive_begin
                    << '\n';
                throw 1;
            };

            skip_whitespace();

            std::string embedded_filename;
            if (pos < code.size() && code[pos] == '"') {
                const size_t path_begin = ++pos;
                while (pos < code.size() && code[pos] != '"')
                    ++pos;
                if (pos == code.size())
                    fail("unterminated embedded file path");
                embedded_filename = code.substr(path_begin, pos - path_begin);
                ++pos;
            }
            else {
                const size_t path_begin = pos;
                while (
                    pos < code.size() &&
                    !std::isspace(static_cast<unsigned char>(code[pos])) &&
                    code[pos] != ';'
                ) {
                    ++pos;
                }
                embedded_filename = code.substr(path_begin, pos - path_begin);
            }

            if (embedded_filename.empty())
                fail("expected file path");

            skip_whitespace();
            if (code.compare(pos, 2, "on") != 0)
                fail("expected `on` after embedded file path");
            pos += 2;
            if (
                pos < code.size() &&
                (
                    std::isalnum(static_cast<unsigned char>(code[pos])) ||
                    code[pos] == '_'
                )
            ) {
                fail("expected variable name after `on`");
            }
            skip_whitespace();

            const size_t variable_begin = pos;
            if (
                pos == code.size() ||
                !(
                    std::isalpha(static_cast<unsigned char>(code[pos])) ||
                    code[pos] == '_'
                )
            ) {
                fail("expected variable name after `on`");
            }
            ++pos;
            while (
                pos < code.size() &&
                (
                    std::isalnum(static_cast<unsigned char>(code[pos])) ||
                    code[pos] == '_'
                )
            ) {
                ++pos;
            }
            const std::string variable = code.substr(variable_begin, pos - variable_begin);

            skip_whitespace();
            if (pos < code.size() && code[pos] == ';')
                ++pos;
            const size_t directive_end = pos;

            const std::filesystem::path path =
                std::filesystem::path(filename).parent_path() / embedded_filename;
            std::ifstream file(path, std::ios::binary);
            if (!file.is_open())
                fail("cannot open embedded file `" + path.string() + "`");

            std::ostringstream contents;
            contents << file.rdbuf();
            if (file.bad())
                fail("failed reading embedded file `" + path.string() + "`");

            const std::string bytes = contents.str();
            if (bytes.empty())
                fail("cannot embed an empty file");

            std::ostringstream generated;
            generated
                << "@c++\nstatic constexpr hc::array<hc::ubyte, "
                << bytes.size() << "> " << variable << " = {";
            for (size_t i = 0; i < bytes.size(); ++i) {
                if (i != 0)
                    generated << ", ";
                generated
                    << "hc::ubyte{static_cast<unsigned char>(0x"
                    << std::hex << std::uppercase
                    << static_cast<unsigned int>(
                        static_cast<unsigned char>(bytes[i])
                    )
                    << std::dec << ")}";
            }
            generated << "};\n@c++end";

            code.replace(
                directive_begin,
                directive_end - directive_begin,
                generated.str()
            );
            search = directive_begin + generated.str().size();
        }

        return code;
    }

}

#endif
