#ifndef LEX_HPP
#define LEX_HPP

#include "../libs/transcode/transcode.hpp"
#include "config.h"
#include "diagnostics.hpp"
#include <cctype>
#include <iostream>
#include <vector>

#include "types.hpp"

namespace hc {

    // ============================================================
    // LEXER
    // ============================================================

    class Lexer {
        const tc::Source& source;
        Diagnostics& diagnostics;
        size_t pos = 0;

    public:

        explicit Lexer(
            const tc::Source& source,
            Diagnostics& diagnostics
        )
            : source(source),
              diagnostics(diagnostics) {
        }


        tc::Opt<std::vector<Token>> lex() {
            std::vector<Token> result;
            while (pos < source.source.size()) {
                skip_whitespace_and_comments();

                if (pos >= source.source.size())
                    break;

                tc::Opt<Token> token = next_token();

                if (!token)
                    return tc::NullOpt;

                result.push_back(std::move(*token));
            }
            result.push_back({
                TokenKind::End,
                "",
                pos
            });
            return result;
        }


    private:

        // ========================================================
        // ERROR
        // ========================================================

        void error(const tc::String& message) const {
            diagnostics.error("lex", message, pos);
        }


        // ========================================================
        // WHITESPACE / COMMENTS
        // ========================================================

        void skip_whitespace_and_comments() {
            while (pos < source.source.size()) {
                char c = source.source[pos];

                if (std::isspace(
                    static_cast<unsigned char>(c)
                )) {
                    ++pos;
                    continue;
                }


                // ------------------------------------------------
                // Line comment
                // ------------------------------------------------

                if (
                    c == '/' &&
                    pos + 1 < source.source.size() &&
                    source.source[pos + 1] == '/'
                ) {
                    pos += 2;

                    while (
                        pos < source.source.size() &&
                        source.source[pos] != '\n'
                    ) {
                        ++pos;
                    }

                    continue;
                }


                // ------------------------------------------------
                // Block comment
                // ------------------------------------------------

                if (
                    c == '/' &&
                    pos + 1 < source.source.size() &&
                    source.source[pos + 1] == '*'
                ) {
                    pos += 2;

                    bool closed = false;

                    while (pos + 1 < source.source.size()) {
                        if (
                            source.source[pos] == '*' &&
                            source.source[pos + 1] == '/'
                        ) {
                            pos += 2;
                            closed = true;
                            break;
                        }

                        ++pos;
                    }

                    if (!closed) {
                        error("non closed comment");
                        return;
                    }

                    continue;
                }

                break;
            }
        }


        // ========================================================
        // NEXT TOKEN
        // ========================================================

        tc::Opt<Token> next_token() {
            const char c = source.source[pos];

            if (c == '@')
                return at_sign();

            if (is_identifier_start(c))
                return identifier();

            if (std::isdigit(
                static_cast<unsigned char>(c)
            ))
                return number();

            if (c == '"')
                return quoted(
                    TokenKind::String,
                    '"'
                );

            if (c == '\'')
                return quoted(
                    TokenKind::Character,
                    '\''
                );

            return punctuation();
        }


        // ========================================================
        // @ DIRECTIVES
        // ========================================================

        tc::Opt<Token> at_sign() {
            if (
                source.source.compare(
                    pos,
                    4,
                    "@c++"
                ) == 0
            ) {
                return cpp_code();
            }

            error("invalid sign");
            return tc::NullOpt;
        }


        tc::Opt<Token> cpp_code() {
            tc::Opt<size_t> optposition =
                source.find(
                    "@c++end",
                    pos,
                    tc::MatchOptions::StrSafe
                ).to_idx(source);

            if (!optposition) {
                error("non closed @c++");
                return tc::NullOpt;
            }

            const size_t begin = pos + 4;

            const size_t end = *optposition;

            pos = end + 7;

            return Token{
                TokenKind::Cpp,

                source.source.substr(
                    begin,
                    end - begin
                ),

                begin - 4
            };
        }


        // ========================================================
        // IDENTIFIERS
        // ========================================================

        static bool is_identifier_start(char c) {
            const unsigned char x =
                static_cast<unsigned char>(c);

            return std::isalpha(x) || c == '_';
        }


        static bool is_identifier_char(char c) {
            const unsigned char x =
                static_cast<unsigned char>(c);

            return std::isalnum(x) || c == '_';
        }


        tc::Opt<Token> identifier() {
            const size_t begin = pos;

            ++pos;

            while (
                pos < source.source.size() &&
                is_identifier_char(source.source[pos])
            ) {
                ++pos;
            }

            tc::String text =
                source.source.substr(
                    begin,
                    pos - begin
                );

            TokenKind kind = keyword(text);

            return Token{
                kind,
                std::move(text),
                begin
            };
        }


        static TokenKind keyword(
            const tc::StrView& text
        ) {
            // ----------------------------------------------------
            // Declarations
            // ----------------------------------------------------

            if (text == "fn")
                return TokenKind::Fn;

            if (text == "struct")
                return TokenKind::Struct;

            if (text == "cstruct")
                return TokenKind::CStruct;

            if (text == "typedef")
                return TokenKind::Typedef;

            if (text == "extern_type")
                return TokenKind::ExternType;

            if (text == "enum")
                return TokenKind::Enum;


            // ----------------------------------------------------
            // Control flow
            // ----------------------------------------------------

            if (text == "if")
                return TokenKind::If;

            if (text == "else")
                return TokenKind::Else;

            if (text == "while")
                return TokenKind::While;

            if (text == "do")
                return TokenKind::Do;

            if (text == "for")
                return TokenKind::For;

            if (text == "switch")
                return TokenKind::Switch;

            if (text == "case")
                return TokenKind::Case;

            if (text == "default")
                return TokenKind::Default;

            if (text == "break")
                return TokenKind::Break;

            if (text == "continue")
                return TokenKind::Continue;

            if (text == "return")
                return TokenKind::Return;

            if (text == "defer")
                return TokenKind::Defer;
            if (text == "iter")
                return TokenKind::Iter;
            if (text == "on")
                return TokenKind::On;

            // ----------------------------------------------------
            // Literals / special
            // ----------------------------------------------------

            if (text == "true")
                return TokenKind::True;

            if (text == "false")
                return TokenKind::False;

            if (text == "nullptr")
                return TokenKind::Nullptr;

            if (text == "make")
                return TokenKind::Make;
            if (text == "array")
                return TokenKind::ArrayLiteral;
            if (text == "is")
                return TokenKind::EqualEqual;
            if (text == "isnt")
                return TokenKind::NotEqual;
            if (text == "isnot")
                return TokenKind::NotEqual;

            if (text == "and")
                return TokenKind::LogicalAnd;
            if (text == "or")
                return TokenKind::LogicalOr;
            if (text == "not")
                return TokenKind::LogicalNot;
            
            if (text == "xor")
                return TokenKind::BitXor;
            
            if (text == "send")
                return TokenKind::Send;
            if (text == "cast")
                return TokenKind::Cast;
            if (text == "sizeof")
                return TokenKind::Sizeof;
            if (text == "alignof")
                return TokenKind::Alignof;
            if (text == "typeof")
                return TokenKind::Typeof;

            return TokenKind::Identifier;
        }


        // ========================================================
        // NUMBERS
        // ========================================================

        tc::Opt<Token> number() {
            const size_t begin = pos;


            // ----------------------------------------------------
            // Hexadecimal / binary / octal
            // ----------------------------------------------------

            if (
                source.source[pos] == '0' &&
                pos + 1 < source.source.size()
            ) {
                const char next =
                    source.source[pos + 1];


                // 0x123
                if (
                    next == 'x' ||
                    next == 'X'
                ) {
                    pos += 2;

                    while (
                        pos < source.source.size() &&
                        std::isxdigit(
                            static_cast<unsigned char>(
                                source.source[pos]
                            )
                        )
                    ) {
                        ++pos;
                    }

                    return Token{
                        TokenKind::Integer,

                        source.source.substr(
                            begin,
                            pos - begin
                        ),

                        begin
                    };
                }


                // 0b101
                if (
                    next == 'b' ||
                    next == 'B'
                ) {
                    pos += 2;

                    while (
                        pos < source.source.size() &&
                        (
                            source.source[pos] == '0' ||
                            source.source[pos] == '1'
                        )
                    ) {
                        ++pos;
                    }

                    return Token{
                        TokenKind::Integer,

                        source.source.substr(
                            begin,
                            pos - begin
                        ),

                        begin
                    };
                }


                // 0o777
                if (
                    next == 'o' ||
                    next == 'O'
                ) {
                    pos += 2;

                    while (
                        pos < source.source.size() &&
                        source.source[pos] >= '0' &&
                        source.source[pos] <= '7'
                    ) {
                        ++pos;
                    }

                    return Token{
                        TokenKind::Integer,

                        "0" + source.source.substr(
                            begin + 2,
                            pos - begin - 2
                        ),

                        begin
                    };
                }
            }


            // ----------------------------------------------------
            // Decimal
            // ----------------------------------------------------

            while (
                pos < source.source.size() &&
                std::isdigit(
                    static_cast<unsigned char>(
                        source.source[pos]
                    )
                )
            ) {
                ++pos;
            }


            TokenKind kind = TokenKind::Integer;


            // ----------------------------------------------------
            // Decimal floating point
            // ----------------------------------------------------

            if (
                pos < source.source.size() &&
                source.source[pos] == '.'
            ) {
                kind = TokenKind::Float;

                ++pos;

                while (
                    pos < source.source.size() &&
                    std::isdigit(
                        static_cast<unsigned char>(
                            source.source[pos]
                        )
                    )
                ) {
                    ++pos;
                }
            }


            // ----------------------------------------------------
            // Remove unnecessary leading zeroes
            // ----------------------------------------------------

            tc::String num =
                source.source.substr(
                    begin,
                    pos - begin
                );

            size_t zeroes = 0;

            while (
                zeroes < num.size() &&
                num[zeroes] == '0'
            ) {
                ++zeroes;
            }

            if (zeroes == num.size()) {
                num = "0";
            }
            else if (zeroes != 0) {
                num = num.substr(zeroes);
            }


            return Token{
                kind,
                std::move(num),
                begin
            };
        }


        // ========================================================
        // STRING / CHARACTER
        // ========================================================

        tc::Opt<Token> quoted(
            TokenKind kind,
            char quote
        ) {
            const size_t begin = pos;

            ++pos;

            while (pos < source.source.size()) {

                if (source.source[pos] == '\\') {

                    if (
                        pos + 1 >=
                        source.source.size()
                    ) {
                        error(
                            tc::String("non closed quote ") +
                            quote
                        );

                        return tc::NullOpt;
                    }

                    pos += 2;
                    continue;
                }


                if (source.source[pos] == quote) {
                    ++pos;

                    return Token{
                        kind,

                        source.source.substr(
                            begin,
                            pos - begin
                        ),

                        begin
                    };
                }

                ++pos;
            }


            error(
                tc::String("non closed quote ") +
                quote
            );

            return tc::NullOpt;
        }


        // ========================================================
        // PUNCTUATION / OPERATORS
        // ========================================================

        tc::Opt<Token> punctuation() {

            struct Op {
                tc::StrView text;
                TokenKind kind;
            };


            static constexpr Op ops[] = {

                // ------------------------------------------------
                // Two-character operators and her syntax sugar
                // ------------------------------------------------

                {"++", TokenKind::PlusPlus},
                {"--", TokenKind::MinusMinus},

                {"+=", TokenKind::PlusEqual},
                {"-=", TokenKind::MinusEqual},
                {"*=", TokenKind::StarEqual},
                {"/=", TokenKind::SlashEqual},
                {"%=", TokenKind::PercentEqual},

                {"==", TokenKind::EqualEqual},
                {"is", TokenKind::EqualEqual},
                {"!=", TokenKind::NotEqual},

                {"<=", TokenKind::LessEqual},
                {">=", TokenKind::GreaterEqual},

                {"&&", TokenKind::LogicalAnd},
                {"||", TokenKind::LogicalOr},

                {"->", TokenKind::Arrow},
                {"...", TokenKind::Ellipsis},


                // ------------------------------------------------
                // One-character operators and her syntax sugar
                // ------------------------------------------------

                {"+", TokenKind::Plus},
                {"-", TokenKind::Minus},
                {"*", TokenKind::Star},
                {"/", TokenKind::Slash},
                {"%", TokenKind::Percent},

                {"=", TokenKind::Equal},

                {"<", TokenKind::Less},
                {">", TokenKind::Greater},

                {"&", TokenKind::BitAnd},
                {"|", TokenKind::BitOr},
                {"^", TokenKind::BitXor},
                {"~", TokenKind::BitNot},
                {"!", TokenKind::LogicalNot},

                {"?", TokenKind::Question},
                {":", TokenKind::Colon},

                {".", TokenKind::Dot},
                {",", TokenKind::Comma},
                {";", TokenKind::Semicolon},

                {"(", TokenKind::LParen},
                {")", TokenKind::RParen},

                {"{", TokenKind::LBrace},
                {"}", TokenKind::RBrace},

                {"[", TokenKind::LBracket},
                {"]", TokenKind::RBracket},
                {"@", TokenKind::At}
            };
            

            for (const Op& op : ops) {

                if (source.source.size() - pos >= op.text.size()) {
                    if (
                        source.source.compare(
                            pos,
                            op.text.size(),
                            op.text
                        ) == 0
                    ) {
                        const size_t begin = pos;

                        pos += op.text.size();

                        return Token{
                            op.kind,
                            tc::String(op.text),
                            begin
                        };
                    }
                }
            }


            error("invalid operator");

            return tc::NullOpt;
        }
    };

}

#endif