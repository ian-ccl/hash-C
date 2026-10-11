#ifndef COMPILE_HPP
#define COMPILE_HPP

#include "../libs/transcode/transcode.hpp"
#include "types.hpp"
#include "lex.hpp"
#include "parse.hpp"
#include "codegen.hpp"
#include "semantic.hpp"
#include "config.h"

#if DEBUG == 1
#include <iostream>
#endif

namespace hc {

    // ============================================================
    // COMPILER
    // ============================================================

    tc::Opt<std::string> compile(
        const tc::Source& source,
        std::unordered_set<tc::String>& types
    ) {
        Diagnostics diagnostics(source);
        Lexer lexer(source, diagnostics);
        if constexpr (DEBUG)
            std::cout << "Lexing " << source.name << "...\n";
        tc::Opt<std::vector<Token>> tokens = lexer.lex();

        if (!tokens || diagnostics.has_errors()) {
            diagnostics.print();
            return tc::NullOpt;
        }

        Parser parser(*tokens, types, diagnostics);

        if constexpr (DEBUG)
            std::cout << "Parsing " << source.name << "...\n";

        tc::Opt<ParsedProgram> program = parser.parse();

        if (!program || diagnostics.has_errors()) {
            diagnostics.print();
            return tc::NullOpt;
        }

        SemanticAnalyzer semantic(*program, types, diagnostics);
        if (!semantic.analyze()) {
            diagnostics.print();
            return tc::NullOpt;
        }

        Codegen codegen;

        if constexpr (DEBUG)
            std::cout << "Generating code for " << program->declarations.size() << " declarations...\n";

        return codegen.generate(*program);
    }

}

#endif