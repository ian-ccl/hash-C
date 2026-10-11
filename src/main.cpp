#include "../libs/transcode/transcode.hpp"
#include "types.hpp"
#include "transpile.hpp"
#include "compile.hpp"
#include "templates.hpp"
#include "modules.hpp"
#include "fs.hpp"
#include "std.hpp"
#include "stddef.hpp"
#include "concat.hpp"
#include "hctypes.hpp"
#include <iostream>
#include <filesystem>
#include <cstring>
#include <sstream>
using namespace std::string_literals;

//type modifiers
//T*
//T[]
//T[*]
//T[N]
//T!
bool is_type(const tc::Set<tc::String>& simple_types, tc::String type) {
    if (simple_types.contains(type)) return true;

    if (type.empty()) return false;

    const char modifier = type.back();
    if (modifier == '*' || modifier == '!')
        return is_type(simple_types, type.substr(0, type.size() - 1));

    if (modifier != ']') return false;

    const size_t open_bracket = type.rfind('[');
    if (open_bracket == tc::String::npos || open_bracket == 0) return false;

    const tc::String size = type.substr(open_bracket + 1, type.size() - open_bracket - 2);
    if (!size.empty() && size != "*") {
        for (char digit : size) {
            if (digit < '0' || digit > '9') return false;
        }
    }

    return is_type(simple_types, type.substr(0, open_bracket));
}

int main(int argc, char** argv)
{
    try {
        if (argc < 2) {
            std::cerr
                << "usage: "
                << argv[0]
                << " <file>\n";

            return 1;
        }
        if (argc == 2 && strcmp(argv[1], "--version") == 0) {
            std::cout << "version: " << VERSION << '\n';
            return 0;
        }
        bool is_combrobe_compilation = false;
        bool generate_object_file = false;
        bool generate_cpps_files = false;
        std::vector<const char*> cppargs;
        if (argc >= 3) {
            for (size_t i = 2; i < argc; i++) {
                const char* s = argv[i];
                if (strcmp(s, "--comprobe") == 0) {
                    is_combrobe_compilation = true;
                    continue;
                }
                if (strcmp(s, "--obj") == 0) {
                    generate_object_file = true;
                    continue;
                }
                if (strcmp(s, "--cpp") == 0) {
                    generate_cpps_files = true;
                    continue;
                }
                cppargs.push_back(s);
            }
        }

        std::filesystem::path input_path(
            argv[1]
        );
        
        std::vector<hc::LoadedModule> modules =
            hc::process_modules(
                input_path.string()
            );
        std::vector<std::filesystem::path> files;
        tc::Set<tc::String> types = {
            "int", "uint", "bool", "float", "void", "char", "ubyte", "ibyte", "range"
        };
        for (
            hc::LoadedModule& mod : modules
        ) {
            tc::Source source;

            source.name =
                mod.filename;

            source.source =
                std::move(mod.code);
            hc::get_templates(source);
            hc::remove_templates(source);
            mod.code = std::move(source.source);
        }

        for (
            hc::LoadedModule& mod : modules
        ) {
            tc::Source source;

            source.name =
                mod.filename;

            source.source =
                std::move(mod.code);

            hc::implement_templates(source, types);
            
            mod.code = std::move(source.source);
        }

        for (hc::LoadedModule& mod : modules) {
            mod.code = hc::concat(mod.code);
        }

        for (hc::LoadedModule& mod : modules) {
            hc::get_types({mod.filename, mod.code}, types);
        }

        for (hc::todo& todo : hc::todos()) {
            if (todo.id != hc::todo_id::TYPE_ID) continue;
            if (!todo()) {
                std::cerr << "typeonly error on file: " << todo.args[0] << " argument: " << todo.args[1] << "\n";
                throw 1;
            }
        }
        
        for (
            const hc::LoadedModule& mod
            : modules
        ) {
            if constexpr (DEBUG)
                std::cout << mod.name << "\n---\n" << mod.code << "\n---\n";
            
            tc::Source source;

            source.name =
                std::move(mod.filename);

            source.source =
                std::move(mod.code);
            if constexpr (DEBUG)
                std::cout << "Compiling " << source.name << "...\n";
            tc::Opt<std::string> result =
                hc::compile(source, types);

            if (!result)
                return 1;
            if (is_combrobe_compilation) throw 0;
            if constexpr(DEBUG) {
                std::cout << "=== MODULE ===\n";
                std::cout << "name: " << mod.name << '\n';
                std::cout << "file: " << mod.filename << '\n';
                std::cout << "--- API ---\n";
                std::cout << mod.api << '\n';
                std::cout << "--- CODE ---\n";
                std::cout << mod.code << '\n';
                std::cout << "--- C++  ---\n";
                std::cout << *result << '\n';
                std::cout << "==============\n";
            }
            std::filesystem::path name = std::filesystem::path{mod.filename}.stem();
            name += ".cpp";
            files.push_back(name);
            hc::write_file(name.string(), *result); 
        }
        hc::write_file("std.tmp.cpp", stdcpp); 
        hc::write_file("std.tmp.hpp", stdhpp); 
        if (generate_cpps_files)
            return 0;
        std::string cmd = "g++ std.tmp.cpp -std=c++23";
        for (auto file : files) {
            cmd += " " + file.string();
        }
        for (const auto &arg : cppargs) {
            cmd += " "s + arg;
        }
        if (generate_object_file)
            cmd += " -c";
        hc::ProcessResult proc = hc::shell(cmd);
        if (proc.exit_code != 0) {
            std::cerr
                << "error[native]: generated C++ was rejected by the native compiler\n";
            std::istringstream native_output(proc.stdout);
            std::string diagnostic_line;
            while (std::getline(native_output, diagnostic_line))
                std::cerr << "  | " << diagnostic_line << '\n';
            throw 1;
        }
        
        for (auto file : files) {
            std::filesystem::remove(file);
        } 
        std::filesystem::remove("std.tmp.cpp");
        std::filesystem::remove("std.tmp.hpp");
    } catch (int exit) {
        return exit;
    }

    return 0;
}