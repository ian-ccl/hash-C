#ifndef PARSE_HPP
#define PARSE_HPP

#include "../libs/transcode/transcode.hpp"
#include "types.hpp"
#include "diagnostics.hpp"
#include "config.h"
#include <cctype>
#include <cstddef>
#include <iostream>
#include <string>
#include <unordered_set>
#include <utility>
#include <vector>

namespace hc {

    // ============================================================
    // PARSER
    // ============================================================

    class Parser {
        const std::vector<Token>& tokens;
        std::unordered_set<tc::String>& types;
        Diagnostics& diagnostics;

        ParsedProgram program;
        size_t pos = 0;
        bool invalid_type_request = false;

    public:

        Parser(
            const std::vector<Token>& tokens,
            std::unordered_set<tc::String>& types,
            Diagnostics& diagnostics
        )
            : tokens(tokens),
              types(types),
              diagnostics(diagnostics) {
        }


        tc::Opt<ParsedProgram> parse() {
            while (!check(TokenKind::End)) {
                if (!declaration() || invalid_type_request)
                    return tc::NullOpt;
            }
            if (diagnostics.has_errors())
                return tc::NullOpt;
            if constexpr (DEBUG)
                std::cout << "Parsed " << program.declarations.size() << " declarations.\n";
            return std::move(program);
        }


    private:

        // ========================================================
        // BASIC TOKEN HELPERS
        // ========================================================

        const Token& current() const {
            return tokens[pos];
        }


        const Token& previous() const {
            return tokens[pos - 1];
        }


        bool check(TokenKind kind) const {
            return current().kind == kind;
        }


        bool check_next(TokenKind kind) const {
            if (pos + 1 >= tokens.size())
                return false;

            return tokens[pos + 1].kind == kind;
        }


        const Token& advance() {
            if (pos < tokens.size())
                ++pos;

            if (pos > 0)
                program.current_position = previous().position;

            return previous();
        }


        bool match(TokenKind kind) {
            if (!check(kind))
                return false;

            advance();
            return true;
        }


        bool expect(
            TokenKind kind,
            const char* message
        ) {
            if (check(kind)) {
                advance();
                return true;
            }

            error(message);
            return false;
        }


        void error(const char* message) const {
            diagnostics.error(
                "syntax",
                std::string(message) + ", got `" + current().text + "`",
                current().position
            );
        }


        void error(const std::string& message) const {
            error(message.c_str());
        }


        bool failed() const {
            return check(TokenKind::End);
        }


        // ========================================================
        // IDENTIFIERS
        // ========================================================

        bool is_identifier() const {
            return check(TokenKind::Identifier);
        }


        tc::String identifier() {
            if (!is_identifier()) {
                error("expected identifier");
                return {};
            }

            tc::String result = current().text;
            advance();

            return result;
        }


        tc::String expect_identifier(
            const char* message
        ) {
            if (!is_identifier()) {
                error(message);
                return {};
            }

            tc::String result = current().text;
            advance();

            return result;
        }


        // ========================================================
        // QUALIFIED NAMES
        //
        // foo
        // foo:bar
        // foo:bar:baz
        // ========================================================

        tc::String qualified_name() {
            if (!is_identifier()) {
                error("expected identifier");
                return {};
            }

            tc::String result = current().text;
            advance();

            while (match(TokenKind::Colon)) {
                if (!is_identifier()) {
                    error("expected identifier after `:`");
                    return {};
                }

                result += ":";
                result += current().text;

                advance();
            }

            return result;
        }


        // ========================================================
        // DECLARATIONS
        // ========================================================

        bool declaration() {
            switch (current().kind) {

                case TokenKind::Fn: {
                    FunctionDecl fn = function();

                    if (fn.name.empty() && failed())
                        return false;

                    program.declarations.push_back(
                        std::move(fn)
                    );

                    return true;
                }


                case TokenKind::Struct:
                    program.declarations.push_back(
                        structure(false)
                    );
                    return true;


                case TokenKind::CStruct:
                    program.declarations.push_back(
                        structure(true)
                    );
                    return true;


                case TokenKind::Typedef:
                    program.declarations.push_back(
                        typedef_decl()
                    );
                    return true;

                case TokenKind::ExternType:
                    program.declarations.push_back(
                        extern_type_decl()
                    );
                    return true;


                case TokenKind::Enum:
                    program.declarations.push_back(
                        enumeration()
                    );
                    return true;


                case TokenKind::Cpp:
                    program.declarations.push_back(
                        cpp_block()
                    );
                    return true;


                default:
                    error("expected declaration");
                    return false;
            }
        }


        // ========================================================
        // FUNCTION
        //
        // fn foo(int x) int;
        //
        // fn foo(int x) int {
        //     return x;
        // }
        // ========================================================

        FunctionDecl function() {
            FunctionDecl result;
            result.position = current().position;

            expect(
                TokenKind::Fn,
                "expected `fn`"
            );

            result.name = qualified_name();

            if (!expect(
                TokenKind::LParen,
                "expected `(` after function name"
            )) {
                return result;
            }


            // ----------------------------------------------------
            // Parameters
            // ----------------------------------------------------

            if (!check(TokenKind::RParen)) {
                while (true) {

                    Type parameter_type = parse_type();

                    if (parameter_type.name.empty() &&
                        parameter_type.kind == Type::Kind::Named) {
                        return result;
                    }

                    tc::String parameter_name =
                        expect_identifier(
                            "expected parameter name"
                        );

                    result.parameters.push_back({
                        std::move(parameter_type),
                        std::move(parameter_name)
                    });


                    if (!match(TokenKind::Comma))
                        break;

                    if (match(TokenKind::Ellipsis)) {
                        result.variadic = true;
                        break;
                    }
                }
            }


            if (!expect(
                TokenKind::RParen,
                "expected `)` after parameters"
            )) {
                return result;
            }

            if (result.variadic && result.parameters.empty()) {
                error("a variadic function needs at least one named parameter");
            }


            // ----------------------------------------------------
            // Return type
            // ----------------------------------------------------

            result.return_type = parse_type();


            // ----------------------------------------------------
            // Declaration without body
            //
            // fn foo(...) int;
            // ----------------------------------------------------

            if (match(TokenKind::Semicolon)) {
                result.has_body = false;
                result.body = 0;

                return result;
            }


            // ----------------------------------------------------
            // Function definition
            //
            // fn foo(...) int {
            //     ...
            // }
            // ----------------------------------------------------

            if (!check(TokenKind::LBrace)) {
                error(
                    "expected `;` or `{` after return type"
                );

                return result;
            }

            result.body = block();
            result.has_body = true;

            return result;
        }


        // ========================================================
        // STRUCT / CSTRUCT
        //
        // struct Foo {
        //     int x;
        // };
        //
        // cstruct Foo {
        //     int x;
        // };
        // ========================================================

        StructDecl structure(bool copyable) {
            StructDecl result;
            result.position = current().position;

            if (copyable)
                expect(
                    TokenKind::CStruct,
                    "expected `cstruct`"
                );
            else
                expect(
                    TokenKind::Struct,
                    "expected `struct`"
                );


            result.copyable = copyable;

            result.name = qualified_name();


            // Make the type visible while parsing its fields.
            if (!result.name.empty())
                types.insert(result.name);


            if (!expect(
                TokenKind::LBrace,
                "expected `{` after struct name"
            )) {
                return result;
            }


            while (
                !check(TokenKind::RBrace) &&
                !check(TokenKind::End)
            ) {
                Type field_type = parse_type();

                tc::String field_name =
                    expect_identifier(
                        "expected field name"
                    );

                result.fields.push_back({
                    std::move(field_type),
                    std::move(field_name)
                });


                if (!expect(
                    TokenKind::Semicolon,
                    "expected `;` after field"
                )) {
                    return result;
                }
            }


            expect(
                TokenKind::RBrace,
                "expected `}` after struct"
            );


            // Struct declarations themselves end in `;`.
            match(TokenKind::Semicolon);

            return result;
        }


        // ========================================================
        // TYPEDEF
        //
        // typedef Nuevo Viejo;
        //
        // #C's syntax is:
        //
        // typedef NewName ExistingType;
        // ========================================================

        TypedefDecl typedef_decl() {
            TypedefDecl result;
            result.position = current().position;

            expect(
                TokenKind::Typedef,
                "expected `typedef`"
            );


            tc::String new_name =
                expect_identifier(
                    "expected typedef name"
                );


            result.type = parse_type();
            result.name = std::move(new_name);


            if (!result.name.empty())
                types.insert(result.name);


            expect(
                TokenKind::Semicolon,
                "expected `;` after typedef"
            );

            return result;
        }

        ExternTypeDecl extern_type_decl() {
            ExternTypeDecl result;
            result.position = current().position;

            expect(
                TokenKind::ExternType,
                "expected `extern_type`"
            );

            result.name = expect_identifier(
                "expected external type name"
            );

            if (!result.name.empty())
                types.insert(result.name);

            if (!check(TokenKind::Semicolon)) {
                while (
                    !check(TokenKind::Semicolon) &&
                    !check(TokenKind::End)
                ) {
                    const tc::String& spelling = current().text;
                    const auto is_word_character = [](char character) {
                        const unsigned char value =
                            static_cast<unsigned char>(character);
                        return std::isalnum(value) || character == '_';
                    };
                    if (
                        !result.cpp_type.empty() &&
                        !spelling.empty() &&
                        is_word_character(result.cpp_type.back()) &&
                        is_word_character(spelling.front())
                    ) {
                        result.cpp_type += ' ';
                    }
                    result.cpp_type += spelling;
                    advance();
                }
            }

            if (result.cpp_type.empty())
                result.cpp_type = result.name;

            expect(
                TokenKind::Semicolon,
                "expected `;` after extern_type declaration"
            );

            return result;
        }


        // ========================================================
        // ENUM
        //
        // enum Foo {
        //     A;
        //     B;
        // };
        //
        // Also accepts comma-separated values.
        // ========================================================

        EnumDecl enumeration() {
            EnumDecl result;
            result.position = current().position;

            expect(
                TokenKind::Enum,
                "expected `enum`"
            );

            result.name = qualified_name();


            if (!result.name.empty())
                types.insert(result.name);


            if (!expect(
                TokenKind::LBrace,
                "expected `{` after enum name"
            )) {
                return result;
            }


            while (
                !check(TokenKind::RBrace) &&
                !check(TokenKind::End)
            ) {
                tc::String value =
                    qualified_name();

                if (!value.empty())
                    result.values.push_back(
                        std::move(value)
                    );


                if (match(TokenKind::Comma))
                    continue;

                if (match(TokenKind::Semicolon))
                    continue;

                if (!check(TokenKind::RBrace)) {
                    error(
                        "expected `,`, `;`, or `}` after enum value"
                    );

                    return result;
                }
            }


            expect(
                TokenKind::RBrace,
                "expected `}` after enum"
            );

            match(TokenKind::Semicolon);

            return result;
        }


        // ========================================================
        // C++
        // ========================================================

        Cpp cpp_block() {
            Cpp result;

            if (!check(TokenKind::Cpp)) {
                error("expected C++ block");
                return result;
            }

            result.code = current().text;
            advance();

            return result;
        }


        // ========================================================
        // TYPES
        //
        // int
        // uint
        // Point
        // math:Point
        //
        // int*
        // int[]
        // int[10]
        // int!
        // ========================================================

        Type parse_type() {
            if (match(TokenKind::Typeof)) {
                Type result;
                result.kind = Type::Kind::Typeof;

                expect(
                    TokenKind::LParen,
                    "expected `(` after `typeof`"
                );

                result.expression = expression_parse();

                expect(
                    TokenKind::RParen,
                    "expected `)` after `typeof` expression"
                );

                return result;
            }
            if (! looks_like_type()) {
                error("a type was requested, but that is not it");
                invalid_type_request = true;
                return Type{};
            }

            tc::String name = qualified_name();

            if (name.empty()) {
                error("a type was requested, but that is not it");
                invalid_type_request = true;
                return Type{};
            }


            Type result = Type::named(
                std::move(name)
            );

            if (
                result.name == "fn_value" &&
                match(TokenKind::LParen)
            ) {
                std::vector<Type> parameters;
                if (!check(TokenKind::RParen)) {
                    do {
                        parameters.push_back(parse_type());
                    } while (match(TokenKind::Comma));
                }
                expect(
                    TokenKind::RParen,
                    "expected `)` after function value parameter types"
                );
                Type return_type = parse_type();
                return Type::function(
                    std::move(parameters),
                    std::move(return_type)
                );
            }


            while (true) {

                // ------------------------------------------------
                // Pointer
                // ------------------------------------------------

                if (match(TokenKind::Star)) {
                    result = Type::pointer(
                        std::move(result)
                    );

                    continue;
                }


                // ------------------------------------------------
                // Slice
                //
                // int[]
                // char[][]
                // ------------------------------------------------

                if (match(TokenKind::LBracket)) {

                    if (match(TokenKind::RBracket)) {
                        result = Type::slice(
                            std::move(result)
                        );

                        continue;
                    }

                    // ------------------------------------------------
                    // Cursor
                    //
                    // int[*]
                    // ------------------------------------------------

                    if (check(TokenKind::Star)) {
                        advance();

                        if (!expect(
                            TokenKind::RBracket,
                            "expected `]` after `*`"
                        )) {
                            return result;
                        }

                        result = Type::cursor(
                            std::move(result)
                        );

                        continue;
                    }

                    // ------------------------------------------------
                    // Array
                    //
                    // int[10]
                    // ------------------------------------------------

                    if (!check(TokenKind::Integer)) {
                        error(
                            "expected array size or `]`"
                        );

                        return result;
                    }

                    const Token& size_token = current();

                    size_t size = 0;

                    try {
                        size = std::stoull(
                            std::string(size_token.text)
                        );
                    }
                    catch (...) {
                        error("invalid array size");
                        return result;
                    }

                    advance();


                    if (!expect(
                        TokenKind::RBracket,
                        "expected `]` after array size"
                    )) {
                        return result;
                    }


                    result = Type::array(
                        std::move(result),
                        size
                    );

                    continue;
                }


                // ------------------------------------------------
                // Constant
                //
                // T!
                // ------------------------------------------------

                if (match(TokenKind::LogicalNot)) {
                    result = Type::constant(
                        std::move(result)
                    );

                    continue;
                }

                if (match(TokenKind::At)) {
                    result = Type::atomic(
                        std::move(result)
                    );
                    continue;
                }


                break;
            }


            return result;
        }


        // ========================================================
        // STATEMENTS
        // ========================================================

        NodeId statement() {

            switch (current().kind) {

                case TokenKind::LBrace:
                    return block();


                case TokenKind::Return:
                    return return_statement();


                case TokenKind::Break:
                    return break_statement();


                case TokenKind::Continue:
                    return continue_statement();


                case TokenKind::If:
                    return if_statement();


                case TokenKind::While:
                    return while_statement();


                case TokenKind::Do:
                    return do_statement();


                case TokenKind::For:
                    return for_statement();


                case TokenKind::Defer:
                    return defer_statement();
                case TokenKind::Send:
                    return send_statement();
                case TokenKind::Iter:
                    return iter_statement();

                default:
                    break;
            }




            // ----------------------------------------------------
            // Variable declaration
            // ----------------------------------------------------

            if (looks_like_type()) {
                return variable_declaration();
            }


            // ----------------------------------------------------
            // Expression statement
            // ----------------------------------------------------

            NodeId expression =
                expression_parse();

            if (!expect(
                TokenKind::Semicolon,
                "expected `;` after expression"
            )) {
                return 0;
            }


            return program.add_stmt(
                ExprStmt{
                    expression
                }
            );
        }


        // ========================================================
        // BLOCK
        // ========================================================

        NodeId block() {
            expect(
                TokenKind::LBrace,
                "expected `{`"
            );

            BlockStmt result;


            while (
                !check(TokenKind::RBrace) &&
                !check(TokenKind::End)
            ) {
                NodeId statement_id = statement();

                result.statements.push_back(
                    statement_id
                );
            }


            expect(
                TokenKind::RBrace,
                "expected `}`"
            );


            return program.add_stmt(
                std::move(result)
            );
        }


        // ========================================================
        // RETURN
        // ========================================================

        NodeId return_statement() {
            expect(
                TokenKind::Return,
                "expected `return`"
            );


            if (match(TokenKind::Semicolon)) {
                return program.add_stmt(
                    ReturnStmt{}
                );
            }


            NodeId value =
                expression_parse();


            expect(
                TokenKind::Semicolon,
                "expected `;` after return"
            );


            ReturnStmt result;

            result.value = value;
            result.has_value = true;

            return program.add_stmt(
                std::move(result)
            );
        }


        // ========================================================
        // BREAK
        // ========================================================

        NodeId break_statement() {
            expect(
                TokenKind::Break,
                "expected `break`"
            );

            expect(
                TokenKind::Semicolon,
                "expected `;` after break"
            );

            return program.add_stmt(
                BreakStmt{}
            );
        }


        // ========================================================
        // CONTINUE
        // ========================================================

        NodeId continue_statement() {
            expect(
                TokenKind::Continue,
                "expected `continue`"
            );

            expect(
                TokenKind::Semicolon,
                "expected `;` after continue"
            );

            return program.add_stmt(
                ContinueStmt{}
            );
        }


        // ========================================================
        // IF
        //
        // if (condition) {
        // }
        //
        // if (condition) {
        // } else {
        // }
        // ========================================================

        NodeId if_statement() {
            expect(
                TokenKind::If,
                "expected `if`"
            );


            expect(
                TokenKind::LParen,
                "expected `(` after if"
            );


            NodeId condition =
                expression_parse();


            expect(
                TokenKind::RParen,
                "expected `)` after condition"
            );


            NodeId then_branch =
                statement();


            IfStmt result;

            result.condition = condition;
            result.then_branch = then_branch;


            if (match(TokenKind::Else)) {
                result.else_branch =
                    statement();

                result.has_else = true;
            }


            return program.add_stmt(
                std::move(result)
            );
        }


        // ========================================================
        // WHILE
        // ========================================================

        NodeId while_statement() {
            expect(
                TokenKind::While,
                "expected `while`"
            );


            expect(
                TokenKind::LParen,
                "expected `(` after while"
            );


            NodeId condition =
                expression_parse();


            expect(
                TokenKind::RParen,
                "expected `)` after condition"
            );


            NodeId body =
                statement();


            return program.add_stmt(
                WhileStmt{
                    condition,
                    body
                }
            );
        }


        // ========================================================
        // DO WHILE
        // ========================================================

        NodeId do_statement() {
            expect(
                TokenKind::Do,
                "expected `do`"
            );


            NodeId body =
                statement();


            expect(
                TokenKind::While,
                "expected `while` after do body"
            );


            expect(
                TokenKind::LParen,
                "expected `(` after while"
            );


            NodeId condition =
                expression_parse();


            expect(
                TokenKind::RParen,
                "expected `)` after condition"
            );


            expect(
                TokenKind::Semicolon,
                "expected `;` after do while"
            );


            return program.add_stmt(
                DoStmt{
                    body,
                    condition
                }
            );
        }

        NodeId send_statement() {
            expect(
                TokenKind::Send,
                "expected `send`"
            );

            SendStmt result;

            // ----------------------------------------------------
            // Function
            //
            // send foo ...
            // send math:foo ...
            // ----------------------------------------------------

            result.message_function.name =
                qualified_name();


            if (result.message_function.name.empty())
                return 0;


            // ----------------------------------------------------
            // Result
            //
            // send foo[result] ...
            // ----------------------------------------------------

            if (match(TokenKind::LBracket)) {

                tc::String result_name =
                    expect_identifier(
                        "expected result variable name"
                    );

                result.result =
                    NameExpr{
                        std::move(result_name)
                    };


                if (!expect(
                    TokenKind::RBracket,
                    "expected `]` after result"
                )) {
                    return 0;
                }
            }


            // ----------------------------------------------------
            // Arguments
            //
            // send foo a, b, c;
            // ----------------------------------------------------

            if (check(TokenKind::Semicolon)) {
                error(
                    "expected argument after message function"
                );

                return 0;
            }


            while (true) {

                result.args.push_back(
                    expression_parse()
                );


                if (!match(TokenKind::Comma))
                    break;
            }


            // ----------------------------------------------------
            // End of statement
            // ----------------------------------------------------

            if (!expect(
                TokenKind::Semicolon,
                "expected `;` after send"
            )) {
                return 0;
            }


            return program.add_stmt(
                std::move(result)
            );
        }

        // ========================================================
        // Iter
        //
        // iter (myslice on T[*] var) {
        // }
        // ========================================================

        NodeId iter_statement() {
            expect(
                TokenKind::Iter,
                "expected `iter`"
            );

            expect(
                TokenKind::LParen,
                "expected `(` after iter"
            );

            IterStmt result;
            
            result.iterable = expression_parse();

            if (!expect(
                TokenKind::On,
                "expected `on` after iterable expression"
            )) {
                return 0;
            }

            Type var_type = parse_type();
            if (!var_type.name.empty() && var_type.kind != Type::Kind::Cursor) {
                error("expected valid cursor type after `on`");
                return 0;
            }

            tc::String var_name = expect_identifier(
                "expected variable name after cursor type"
            );

            VariableDeclStmt slice_variable;
            slice_variable.type = std::move(var_type);
            slice_variable.name = std::move(var_name);
            NodeId slice_variable_id = program.add_stmt(
                std::move(slice_variable)
            );

            result.cursor_variable = slice_variable_id;

            expect(
                TokenKind::RParen,
                "expected `)` after iter"
            );

            result.body =
                statement();

            return program.add_stmt(
                std::move(result)
            );
        }

        // ========================================================
        // FOR
        //
        // for (int i = 0; i < 10; i++) {
        // }
        // ========================================================

        NodeId for_statement() {
            expect(
                TokenKind::For,
                "expected `for`"
            );


            expect(
                TokenKind::LParen,
                "expected `(` after for"
            );


            ForStmt result;


            // ----------------------------------------------------
            // Initialization
            // ----------------------------------------------------

            if (!check(TokenKind::Semicolon)) {

                if (looks_like_type()) {
                    result.initialization =
                        variable_declaration();

                    result.has_initialization = true;
                }
                else {
                    NodeId init_expr =
                        expression_parse();

                    expect(
                        TokenKind::Semicolon,
                        "expected `;` after for initialization"
                    );

                    result.initialization =
                        program.add_stmt(
                            ExprStmt{
                                init_expr
                            }
                        );

                    result.has_initialization = true;
                }
            }
            else {
                advance();
            }


            // ----------------------------------------------------
            // Condition
            // ----------------------------------------------------

            if (!check(TokenKind::Semicolon)) {
                result.condition =
                    expression_parse();

                result.has_condition = true;
            }


            expect(
                TokenKind::Semicolon,
                "expected `;` after for condition"
            );


            // ----------------------------------------------------
            // Increment
            // ----------------------------------------------------

            if (!check(TokenKind::RParen)) {
                result.increment =
                    expression_parse();

                result.has_increment = true;
            }


            expect(
                TokenKind::RParen,
                "expected `)` after for"
            );


            // ----------------------------------------------------
            // Body
            // ----------------------------------------------------

            result.body =
                statement();


            return program.add_stmt(
                std::move(result)
            );
        }


        // ========================================================
        // DEFER
        //
        // defer {
        //     ...
        // }
        // ========================================================

        NodeId defer_statement() {
            expect(
                TokenKind::Defer,
                "expected `defer`"
            );


            NodeId body =
                block();


            return program.add_stmt(
                DeferStmt{
                    body
                }
            );
        }


        // ========================================================
        // VARIABLE DECLARATION
        //
        // int x;
        // int x = 10;
        // ========================================================

        NodeId variable_declaration() {
            Type type = parse_type();

            tc::String name =
                expect_identifier(
                    "expected variable name"
                );


            VariableDeclStmt result;

            result.type = std::move(type);
            result.name = std::move(name);


            if (match(TokenKind::Equal)) {
                result.initializer =
                    expression_parse();

                result.has_initializer = true;
            }


            expect(
                TokenKind::Semicolon,
                "expected `;` after variable declaration"
            );


            return program.add_stmt(
                std::move(result)
            );
        }


        // ========================================================
        // TYPE DETECTION
        //
        // This is deliberately conservative.
        // ========================================================

        bool looks_like_type() {
            if (check(TokenKind::Typeof))
                return true;

            if (!is_identifier())
                return false;

            size_t p = pos;

            tc::String name = qualified_name();

            pos = p;


            // Built-in types
            if (
                name == "int" ||
                name == "uint" ||
                name == "float" ||
                name == "bool" ||
                name == "char" ||
                name == "ubyte" ||
                name == "ibyte" ||
                name == "range" ||
                name == "void"
                || name == "va_list"
            ) {
                return true;
            }

            if (
                name == "fn_value" &&
                check_next(TokenKind::LParen)
            ) {
                return true;
            }


            // User-defined types
            if (types.find(name) != types.end())
                return true;


            return false;
        }


        // ========================================================
        // EXPRESSIONS
        // ========================================================

        NodeId expression_parse() {
            return assignment();
        }


        // ========================================================
        // CONDITIONAL
        //
        // a ? b : c
        // ========================================================

        NodeId conditional() {
            NodeId condition =
                logical_or();


            if (!match(TokenKind::Question))
                return condition;


            NodeId when_true =
                expression_parse();


            expect(
                TokenKind::Colon,
                "expected `:` in conditional expression"
            );


            NodeId when_false =
                expression_parse();


            return program.add_expr(
                ConditionalExpr{
                    condition,
                    when_true,
                    when_false
                }
            );
        }


        // ========================================================
        // LOGICAL OR
        // ========================================================

        NodeId logical_or() {
            NodeId left =
                logical_and();


            while (match(TokenKind::LogicalOr)) {
                TokenKind op = previous().kind;

                NodeId right =
                    logical_and();


                left = program.add_expr(
                    BinaryExpr{
                        left,
                        op,
                        right
                    }
                );
            }


            return left;
        }


        // ========================================================
        // LOGICAL AND
        // ========================================================

        NodeId logical_and() {
            NodeId left =
                bitwise_or();


            while (match(TokenKind::LogicalAnd)) {
                TokenKind op = previous().kind;

                NodeId right =
                    bitwise_or();


                left = program.add_expr(
                    BinaryExpr{
                        left,
                        op,
                        right
                    }
                );
            }


            return left;
        }


        // ========================================================
        // BITWISE OR
        // ========================================================

        NodeId bitwise_or() {
            NodeId left =
                bitwise_xor();


            while (match(TokenKind::BitOr)) {
                TokenKind op = previous().kind;

                NodeId right =
                    bitwise_xor();


                left = program.add_expr(
                    BinaryExpr{
                        left,
                        op,
                        right
                    }
                );
            }


            return left;
        }


        // ========================================================
        // BITWISE XOR
        // ========================================================

        NodeId bitwise_xor() {
            NodeId left =
                bitwise_and();


            while (match(TokenKind::BitXor)) {
                TokenKind op = previous().kind;

                NodeId right =
                    bitwise_and();


                left = program.add_expr(
                    BinaryExpr{
                        left,
                        op,
                        right
                    }
                );
            }


            return left;
        }


        // ========================================================
        // BITWISE AND
        // ========================================================

        NodeId bitwise_and() {
            NodeId left =
                equality();


            while (match(TokenKind::BitAnd)) {
                TokenKind op = previous().kind;

                NodeId right =
                    equality();


                left = program.add_expr(
                    BinaryExpr{
                        left,
                        op,
                        right
                    }
                );
            }


            return left;
        }


        // ========================================================
        // EQUALITY
        // ========================================================

        NodeId equality() {
            NodeId left =
                comparison();


            while (
                check(TokenKind::EqualEqual) ||
                check(TokenKind::NotEqual)
            ) {
                TokenKind op = current().kind;

                advance();

                NodeId right =
                    comparison();


                left = program.add_expr(
                    BinaryExpr{
                        left,
                        op,
                        right
                    }
                );
            }


            return left;
        }


        // ========================================================
        // COMPARISON
        // ========================================================

        NodeId comparison() {
            NodeId left =
                additive();


            while (
                check(TokenKind::Less) ||
                check(TokenKind::LessEqual) ||
                check(TokenKind::Greater) ||
                check(TokenKind::GreaterEqual)
            ) {
                TokenKind op = current().kind;

                advance();

                NodeId right =
                    additive();


                left = program.add_expr(
                    BinaryExpr{
                        left,
                        op,
                        right
                    }
                );
            }


            return left;
        }


        // ========================================================
        // ADDITION
        // ========================================================

        NodeId additive() {
            NodeId left =
                multiplicative();


            while (
                check(TokenKind::Plus) ||
                check(TokenKind::Minus)
            ) {
                TokenKind op = current().kind;

                advance();

                NodeId right =
                    multiplicative();


                left = program.add_expr(
                    BinaryExpr{
                        left,
                        op,
                        right
                    }
                );
            }


            return left;
        }


        // ========================================================
        // MULTIPLICATION
        // ========================================================

        NodeId multiplicative() {
            NodeId left =
                unary();


            while (
                check(TokenKind::Star) ||
                check(TokenKind::Slash) ||
                check(TokenKind::Percent)
            ) {
                TokenKind op = current().kind;

                advance();

                NodeId right =
                    unary();


                left = program.add_expr(
                    BinaryExpr{
                        left,
                        op,
                        right
                    }
                );
            }


            return left;
        }


        // ========================================================
        // UNARY
        // ========================================================

        NodeId unary() {
            if (
                check(TokenKind::Plus) ||
                check(TokenKind::Minus) ||
                check(TokenKind::LogicalNot) ||
                check(TokenKind::BitNot) ||
                check(TokenKind::BitAnd) ||
                check(TokenKind::Star)
            ) {
                TokenKind op = current().kind;

                advance();

                NodeId operand =
                    unary();


                return program.add_expr(
                    UnaryExpr{
                        op,
                        operand
                    }
                );
            }


            return postfix();
        }


        // ========================================================
        // POSTFIX
        // ========================================================

        NodeId postfix() {
            NodeId result =
                primary();


            while (true) {

                // ------------------------------------------------
                // Function call
                // ------------------------------------------------

                if (match(TokenKind::LParen)) {

                    const auto* callee_name =
                        std::get_if<NameExpr>(&program.expr(result));

                    if (
                        callee_name != nullptr &&
                        callee_name->name == "va_arg"
                    ) {
                        NodeId args =
                            expression_parse();

                        expect(
                            TokenKind::Comma,
                            "expected `,` before `va_arg` type"
                        );

                        Type type =
                            parse_type();

                        expect(
                            TokenKind::RParen,
                            "expected `)` after `va_arg` type"
                        );

                        result = program.add_expr(
                            VaArgExpr{
                                args,
                                std::move(type)
                            }
                        );

                        continue;
                    }

                    std::vector<NodeId> args;


                    if (!check(TokenKind::RParen)) {
                        while (true) {

                            args.push_back(
                                expression_parse()
                            );


                            if (!match(TokenKind::Comma))
                                break;
                        }
                    }


                    expect(
                        TokenKind::RParen,
                        "expected `)` after arguments"
                    );


                    result = program.add_expr(
                        CallExpr{
                            result,
                            std::move(args)
                        }
                    );

                    continue;
                }


                // ------------------------------------------------
                // Index
                // ------------------------------------------------

                if (match(TokenKind::LBracket)) {
                    NodeId index =
                        expression_parse();


                    expect(
                        TokenKind::RBracket,
                        "expected `]` after index"
                    );


                    result = program.add_expr(
                        IndexExpr{
                            result,
                            index
                        }
                    );

                    continue;
                }


                // ------------------------------------------------
                // Member
                // ------------------------------------------------

                if (
                    check(TokenKind::Dot) ||
                    check(TokenKind::Arrow)
                ) {
                    const bool arrow =
                        check(TokenKind::Arrow);

                    advance();


                    tc::String member =
                        expect_identifier(
                            "expected member name"
                        );


                    result = program.add_expr(
                        MemberExpr{
                            result,
                            std::move(member),
                            arrow
                        }
                    );

                    continue;
                }


                // ------------------------------------------------
                // Postfix ++ / --
                // ------------------------------------------------

                if (
                    check(TokenKind::PlusPlus) ||
                    check(TokenKind::MinusMinus)
                ) {
                    TokenKind op =
                        current().kind;

                    advance();


                    result = program.add_expr(
                        UnaryExpr{
                            op,
                            result
                        }
                    );

                    continue;
                }


                break;
            }


            return result;
        }


        // ========================================================
        // PRIMARY
        // ========================================================

        NodeId primary() {

            // ----------------------------------------------------
            // sizeof(Type) / alignof(Type)
            // ----------------------------------------------------

            if (
                check(TokenKind::Sizeof) ||
                check(TokenKind::Alignof)
            ) {
                const bool is_size =
                    check(TokenKind::Sizeof);
                bool have_parents = false;
                advance();

                if (check(TokenKind::LParen)) {
                    advance();
                    have_parents = true;
                }

                Type type =
                    parse_type();
                if (have_parents)
                    expect(
                        TokenKind::RParen,
                        is_size
                                ? "expected `)` after `sizeof`(type"
                                : "expected `)` after `alignof`(type"
                    );

                return program.add_expr(
                    InfoExpr{
                        is_size,
                        std::move(type)
                    }
                );
            }

            // ----------------------------------------------------
            // Integer / float / string / character
            // ----------------------------------------------------

            if (
                check(TokenKind::Integer) ||
                check(TokenKind::Float) ||
                check(TokenKind::Character) ||
                check(TokenKind::True) ||
                check(TokenKind::False) ||
                check(TokenKind::Nullptr)
            ) {
                tc::String value =
                    current().text;

                advance();


                return program.add_expr(
                    LiteralExpr{
                        std::move(value)
                    }
                );
            }

            if (check(TokenKind::String)) {
                tc::String value =
                    current().text;

                advance();

                size_t length = 0;
                // Remove scape sequences from the string literal to get the actual length
                for (size_t i = 1; i < value.size() - 1; ++i) {
                    if (value[i] == '\\' && i + 1 < value.size() - 1) {
                        // Skip the escape character and the next character
                        ++i;
                    }
                    ++length;
                }

                return program.add_expr(
                    StringLiteralExpr{
                        std::move(value),
                        length // Use the calculated length
                    }
                );
            }


            // ----------------------------------------------------
            // Parentheses
            // ----------------------------------------------------

            if (match(TokenKind::LParen)) {
                NodeId result =
                    expression_parse();


                expect(
                    TokenKind::RParen,
                    "expected `)`"
                );


                return result;
            }


            // ----------------------------------------------------
            // make Type{...}
            // ----------------------------------------------------

            if (match(TokenKind::Make))
                return make_expression();

            if (match(TokenKind::ArrayLiteral))
                return array_literal_expression();

            // ----------------------------------------------------
            // cast Type{expression}
            // ----------------------------------------------------
            if (match(TokenKind::Cast)) {
                Type type = parse_type();

                expect(
                    TokenKind::LBrace,
                    "expected `{` after cast type"
                );

                NodeId expression =
                    expression_parse();

                expect(
                    TokenKind::RBrace,
                    "expected `}` after cast expression"
                );

                return program.add_expr(
                    CastExpr{
                        std::move(type),
                        expression
                    }
                );
            }

            // ----------------------------------------------------
            // Identifier / qualified name
            // ----------------------------------------------------

            if (is_identifier()) {
                tc::String name =
                    qualified_name();


                return program.add_expr(
                    NameExpr{
                        std::move(name)
                    }
                );
            }


            error("expected expression");

            // Keep the parser moving enough for error reporting.
            advance();

            return program.add_expr(
                LiteralExpr{
                    "0"
                }
            );
        }

        NodeId assignment() {
            NodeId left = logical_or();

            if (match(TokenKind::Equal)) {
                NodeId right = assignment();

                BinaryExpr expr;
                expr.left = left;
                expr.op = TokenKind::Equal;
                expr.right = right;

                return program.add_expr(std::move(expr));
            }

            if (match(TokenKind::PlusEqual)) {
                NodeId right = assignment();

                BinaryExpr expr;
                expr.left = left;
                expr.op = TokenKind::PlusEqual;
                expr.right = right;

                return program.add_expr(std::move(expr));
            }

            if (match(TokenKind::MinusEqual)) {
                NodeId right = assignment();

                BinaryExpr expr;
                expr.left = left;
                expr.op = TokenKind::MinusEqual;
                expr.right = right;

                return program.add_expr(std::move(expr));
            }

            if (match(TokenKind::StarEqual)) {
                NodeId right = assignment();

                BinaryExpr expr;
                expr.left = left;
                expr.op = TokenKind::StarEqual;
                expr.right = right;

                return program.add_expr(std::move(expr));
            }

            if (match(TokenKind::SlashEqual)) {
                NodeId right = assignment();

                BinaryExpr expr;
                expr.left = left;
                expr.op = TokenKind::SlashEqual;
                expr.right = right;

                return program.add_expr(std::move(expr));
            }

            if (match(TokenKind::PercentEqual)) {
                NodeId right = assignment();

                BinaryExpr expr;
                expr.left = left;
                expr.op = TokenKind::PercentEqual;
                expr.right = right;

                return program.add_expr(std::move(expr));
            }

            return left;
        }
    


        // ========================================================
        // MAKE
        //
        // make Point{1, 2}
        // ========================================================

        NodeId make_expression() {
            Type type =
                parse_type();


            expect(
                TokenKind::LBrace,
                "expected `{` after make type"
            );


            std::vector<NodeId> args;


            if (!check(TokenKind::RBrace)) {
                while (true) {

                    args.push_back(
                        expression_parse()
                    );


                    if (!match(TokenKind::Comma))
                        break;
                }
            }


            expect(
                TokenKind::RBrace,
                "expected `}` after make expression"
            );


            return program.add_expr(
                MakeExpr{
                    std::move(type),
                    std::move(args)
                }
            );
        }

        NodeId array_literal_expression() {
            tc::String name = qualified_name();
            if (name.empty())
                return program.add_expr(ArrayLiteralExpr{});

            Type element_type = Type::named(std::move(name));
            while (true) {
                if (match(TokenKind::Star)) {
                    element_type = Type::pointer(std::move(element_type));
                } else if (match(TokenKind::LogicalNot)) {
                    element_type = Type::constant(std::move(element_type));
                } else if (match(TokenKind::At)) {
                    element_type = Type::atomic(std::move(element_type));
                } else if (
                    check(TokenKind::LBracket) &&
                    check_next(TokenKind::RBracket)
                ) {
                    advance();
                    advance();
                    element_type = Type::slice(std::move(element_type));
                } else {
                    break;
                }
            }

            if (!expect(
                TokenKind::LBracket,
                "expected `[` after array element type"
            )) {
                return program.add_expr(ArrayLiteralExpr{});
            }

            std::vector<NodeId> elements;
            if (check(TokenKind::RBracket))
                error("array literal must contain at least one element");
            else {
                while (true) {
                    elements.push_back(expression_parse());
                    if (!match(TokenKind::Comma))
                        break;
                    if (check(TokenKind::RBracket))
                        break;
                }
            }

            expect(
                TokenKind::RBracket,
                "expected `]` after array literal elements"
            );

            return program.add_expr(
                ArrayLiteralExpr{
                    std::move(element_type),
                    std::move(elements)
                }
            );
        }
    };

}

#endif