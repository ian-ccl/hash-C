#ifndef MODULES_HPP
#define MODULES_HPP

#include "types.hpp"
#include "fs.hpp"
#include "embed.hpp"

#include <string>
#include <string_view>
#include <vector>
#include <cstddef>
#include <cctype>
#include <unordered_set>
#include <iostream>

namespace hc {

    // ============================================================
    // module api { ... }
    // ============================================================

    static ModuleSource extract_module_api(
        const std::string& code,
        const std::string& name
    )
    {
        constexpr std::string_view marker =
            "module api";

        const size_t marker_begin =
            code.find(marker);
        size_t pos = marker_begin;

        // Un archivo también puede no tener API.
        if (pos == std::string::npos)
            return {"", code};

        pos += marker.size();

        while (
            pos < code.size() &&
            std::isspace(
                static_cast<unsigned char>(
                    code[pos]
                )
            )
        ) {
            ++pos;
        }

        if (
            pos >= code.size() ||
            code[pos] != '{'
        ) {
            std::cerr
                << "expected '{' after 'module api'\n"
                << "on file " << name;
            throw 1;
        }

        const size_t block_begin = pos;
        ++pos;

        size_t begin = pos;
        size_t depth = 1;

        for (; pos < code.size(); ++pos) {
            if (code[pos] == '{') {
                ++depth;
            }
            else if (code[pos] == '}') {
                --depth;

                if (depth == 0) {
                    tc::String api_code = code.substr(
                            begin,
                            pos - begin
                        );
                    if constexpr (DEBUG)
                        std::cout
                            << "Extracted module API <" << name << ">:\n"
                            << api_code
                            << "\n";

                    std::string implementation = code;
                    for (
                        size_t index = marker_begin;
                        index <= block_begin;
                        ++index
                    ) {
                        if (implementation[index] != '\n')
                            implementation[index] = ' ';
                    }
                    if (implementation[pos] != '\n')
                        implementation[pos] = ' ';

                    return ModuleSource{
                        api_code,
                        std::move(implementation)
                    };
                }
            }
        }

        std::cerr
            << "module api: '{' was not closed\n"
            << "on file " << name;

        throw 1;
    }

    // ============================================================
    // @import foo
    // ============================================================

    static std::string parse_import_name(
        const std::string& code,
        size_t& pos
    )
    {
        while (
            pos < code.size() &&
            (
                code[pos] == ' ' ||
                code[pos] == '\t'
            )
        ) {
            ++pos;
        }

        size_t begin = pos;

        while (pos < code.size()) {
            char c = code[pos];

            if (
                c == ' ' ||
                c == '\t' ||
                c == '\n' ||
                c == '\r' ||
                c == ';'
            ) {
                break;
            }

            ++pos;
        }

        if (begin == pos) {
            std::cerr
                << "expected module name after @import\n";

            throw 1;
        }

        return code.substr(
            begin,
            pos - begin
        );
    }

    static std::vector<std::string> get_imports(
        const std::string& code
    )
    {
        std::vector<std::string> imports;

        size_t pos = 0;
        
        while (
            (pos = code.find("@import", pos))
            != std::string::npos && ! tc::is_commented(code, pos)
        ) {
            pos += 7;

            imports.push_back(
                parse_import_name(
                    code,
                    pos
                )
            );
        }

        return imports;
    }

    

    // ============================================================
    // Elimina @import del código.
    // ============================================================

    static std::string remove_imports(
        const std::string& code
    )
    {
        std::string result = code;
        size_t search = 0;

        while (
            (search = result.find("@import", search))
            != std::string::npos
        ) {
            if (tc::is_commented(result, search)) {
                search += 7;
                continue;
            }

            size_t end = search + 7;
            parse_import_name(result, end);
            if (end < result.size() && result[end] == ';')
                ++end;

            for (size_t index = search; index < end; ++index) {
                if (result[index] != '\n')
                    result[index] = ' ';
            }

            search = end;
        }
        return result;
    }

    // ============================================================
    // Limpia la indentación de la API.
    // ============================================================

    static std::string clean_api(
        const std::string& api
    )
    {
        std::string result;

        size_t pos = 0;

        while (pos < api.size()) {
            size_t line_end =
                api.find('\n', pos);

            if (line_end == std::string::npos)
                line_end = api.size();

            size_t begin = pos;

            while (
                begin < line_end &&
                std::isspace(
                    static_cast<unsigned char>(
                        api[begin]
                    )
                )
            ) {
                ++begin;
            }

            result += api.substr(
                begin,
                line_end - begin
            );

            if (line_end < api.size())
                result += ' ';

            pos =
                line_end < api.size()
                    ? line_end + 1
                    : line_end;
        }

        return result;
    }

    // ============================================================
    // Busca un módulo ya cargado.
    // ============================================================

    static LoadedModule* find_loaded_module(
        std::vector<LoadedModule>& modules,
        const std::string& name
    )
    {
        for (
            LoadedModule& module
            : modules
        ) {
            if (module.name == name)
                return &module;
        }

        return nullptr;
    }

    // ============================================================
    // Carga recursivamente un módulo.
    // ============================================================

    static void collect_module(
        const std::string& module_name,
        const std::string& importer,
        std::vector<LoadedModule>& modules,
        std::unordered_set<std::string>& loading
    )
    {
        // Ya fue cargado durante esta resolución.
        if (
            find_loaded_module(
                modules,
                module_name
            ) != nullptr
        ) {
            return;
        }

        // Estamos intentando cargarlo nuevamente
        // mientras todavía está en la pila.
        if (
            loading.find(module_name) !=
            loading.end()
        ) {
            std::cerr
                << "circular module import involving '"
                << module_name
                << "'\n";

            throw 1;
        }

        loading.insert(
            module_name
        );

        std::string filename;

        try {
            filename =
                hc::module_path(
                    module_name,
                    importer
                );

            std::string source =
                hc::read_file(filename);
            source = expand_embeds(std::move(source), filename);

            ModuleSource source_parts =
                extract_module_api(
                    source,
                    filename
                );

            std::vector<std::string> imports =
                get_imports(
                    source_parts.implementation
                );

            std::string code =
                remove_imports(
                    source_parts.implementation
                );

            /*
             * Guardamos el módulo antes de recorrer
             * sus dependencias.
             */
            modules.push_back(
                LoadedModule{
                    module_name,
                    source_parts.api,
                    imports,
                    filename,
                    code
                }
            );

            for (
                const std::string& dependency
                : imports
            ) {
                collect_module(
                    dependency,
                    filename,
                    modules,
                    loading
                );
            }

            loading.erase(
                module_name
            );
        }
        catch (...) {
            loading.erase(
                module_name
            );

            throw;
        }
    }

    // ============================================================
    // Carga todos los módulos necesarios a partir de uno.
    // ============================================================

    static std::vector<LoadedModule> load_modules(
        const std::string& module_name,
        const std::string& importer = ""
    )
    {
        std::vector<LoadedModule> modules;

        std::unordered_set<std::string> loading;

        collect_module(
            module_name,
            importer,
            modules,
            loading
        );

        return modules;
    }

    // ============================================================
    // Procesa el archivo raíz.
    //
    // IMPORTANTE:
    // `filename` es el archivo real que se está compilando.
    // ============================================================

    static std::string inject_apis(
        const LoadedModule& module,
        const std::vector<LoadedModule>& modules
    )
    {
        std::string result;

        for (const std::string& imported : module.imports) {
            for (const LoadedModule& dependency : modules) {
                if (dependency.name == imported) {
                    result += clean_api(dependency.api);
                    result += ' ';
                    break;
                }
            }
        }

        result += module.code;
        return result;
    }

    static std::vector<LoadedModule> process_modules(
        const std::string& filename
    )
    {
        std::string source =
            hc::read_file(filename);
        source = expand_embeds(std::move(source), filename);

        ModuleSource source_parts =
            extract_module_api(source, filename);

        std::vector<std::string> imports =
            get_imports(
                source_parts.implementation
            );

        std::vector<LoadedModule> modules;

        std::unordered_set<std::string> loading;

        // El archivo raíz también es un LoadedModule.
        modules.push_back(
            LoadedModule{
                filename,
                source_parts.api,
                imports,
                filename,
                remove_imports(
                    source_parts.implementation
                )
            }
        );

        loading.insert(filename);

        for (
            const std::string& dependency
            : imports
        ) {
            collect_module(
                dependency,
                filename,
                modules,
                loading
            );
        }

        loading.erase(filename);

        // ------------------------------------------------------------
        // Ahora que todos los módulos están cargados,
        // inyectamos las APIs en cada .code.
        // ------------------------------------------------------------

        for (LoadedModule& module : modules) {
            module.code =
                inject_apis(
                    module,
                    modules
                );
        }

        return modules;
    }

}

#endif