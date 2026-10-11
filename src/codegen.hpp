#ifndef CODEGEN_HPP
#define CODEGEN_HPP

#include <sstream>
#include <string>
#include <unordered_map>
#include <utility>
#include <variant>
#include <vector>

#include "../libs/transcode/transcode.hpp"

#include "types.hpp"
#include "mangle.hpp"

namespace hc
{
    // ============================================================
    // CODE GENERATOR
    // ============================================================

    static inline bool first_file = true;
    static inline size_t iter_count = 0;

    class Codegen
    {
        std::ostringstream out;
        const ParsedProgram* program = nullptr;
        std::unordered_map<tc::String, tc::String> external_types;

    public:
        std::string generate(const ParsedProgram& parsed)
        {
            program = &parsed;
            external_types.clear();

            for (const Decl& decl : parsed.declarations) {
                if (const auto* external = std::get_if<ExternTypeDecl>(&decl))
                    external_types.emplace(external->name, external->cpp_type);
            }

            if constexpr (DEBUG)
                std::cout << "Generating code for " << parsed.declarations.size() << " declarations...\n";

            for (const Decl& decl : parsed.declarations)
                declaration(decl);

            tc::String code = out.str();

            code = "#include \"std.tmp.hpp\"\n" + code;

            if (first_file)
            {
                code += R"(
int main(int argc, char** argv) {
    hc::slice<char> args[argc];
    try {
        for (int i = 0; i < argc; ++i) {
            std::size_t len = 0;

            while (argv[i][len] != '\0')
                ++len;

            args[i] = {
                argv[i],
                len
            };
        }

        _I4main(
            hc::slice<hc::slice<char>>{
                args,
                static_cast<std::size_t>(argc)
            }
        );
    } catch(int x) {
        return x;
    }
    return 0;
}
)";

                first_file = false;
            }

            return code;
        }

    private:

        // ========================================================
        // HELPERS
        // ========================================================

        void line(const std::string& text = "")
        {
            out << text << ' ';
        }

        const ExprNode& expr_node(NodeId id) const
        {
            return program->expr(id);
        }

        const StmtNode& stmt_node(NodeId id) const
        {
            return program->stmt(id);
        }

        // ========================================================
        // TYPE
        // ========================================================

        std::string type(const Type& value)
        {
            switch (value.kind)
            {
                case Type::Kind::Named:
                    return named_type(value.name);

                case Type::Kind::Pointer:
                    return "hc::ptr<" +
                        (value.subtype.get() ? type(*value.subtype) : named_type(value.name)) +
                        ">";

                case Type::Kind::Slice:
                    return "hc::slice<" +
                            (value.subtype.get() ? type(*value.subtype) : named_type(value.name)) +
                            ">";

                case Type::Kind::Array:
                    return "hc::array<" +
                            (value.subtype.get() ? type(*value.subtype) : named_type(value.name)) +
                            ", " +
                            std::to_string(value.size) +
                            ">";

                case Type::Kind::Constant:
                    return "hc::constant<" +
                            (value.subtype.get() ? type(*value.subtype) : named_type(value.name)) +
                            ">";
                case Type::Kind::Cursor:
                    return "hc::cursor<" +
                            (value.subtype.get() ? type(*value.subtype) : named_type(value.name)) +
                            ">";
                case Type::Kind::Atomic:
                    return "hc::atomic<" +
                            (value.subtype.get() ? type(*value.subtype) : named_type(value.name)) +
                            ">";

                case Type::Kind::Typeof:
                    return "decltype(" +
                        expression(expr_node(value.expression)) +
                        ")";

                case Type::Kind::Function: {
                    std::string result =
                        "hc::function<" +
                        (value.subtype ? type(*value.subtype) : "void") +
                        "(";
                    for (size_t i = 0; i < value.parameters.size(); ++i) {
                        if (i != 0)
                            result += ", ";
                        result += type(value.parameters[i]);
                    }
                    return result + ")>";
                }
            }

            return "void";
        }

        std::string named_type(const tc::String& name)
        {
            const auto external = external_types.find(name);
            if (external != external_types.end())
                return external->second;

            if (name == "int")
                return "hc::ptrdiff_t";

            if (name == "uint")
                return "hc::size_t";

            if (name == "float")
                return "double";

            if (name == "bool")
                return "bool";

            if (name == "char")
                return "char";

            if (name == "void")
                return "void";

            if (name == "ubyte")
                return "hc::ubyte";

            if (name == "ibyte")
                return "hc::ibyte";

            if (name == "range")
                return "hc::range";

            Mangler mangler;

            tc::Opt<tc::String> mangled =
                mangler.mangle(name);

            if (mangled)
                return *mangled;

            return name;
        }

        // ========================================================
        // DECLARATIONS
        // ========================================================

        void declaration(const Decl& decl)
        {
            std::visit(
                [this](const auto& value)
                {
                    declaration_node(value);
                },
                decl
            );
        }

        void declaration_node(const FunctionDecl& fn)
        {
            function(fn);
        }

        void declaration_node(const StructDecl& st)
        {
            structure(st);
        }

        void declaration_node(const TypedefDecl& td)
        {
            typedef_decl(td);
        }

        void declaration_node(const ExternTypeDecl&)
        {
        }

        void declaration_node(const EnumDecl& en)
        {
            enumeration(en);
        }

        void declaration_node(const Cpp& cpp_block)
        {
            cpp(cpp_block);
        }

        // ========================================================
        // FUNCTION
        // ========================================================

        void function(const FunctionDecl& fn)
        {
            Mangler mangler;

            tc::Opt<tc::String> name =
                mangler.mangle(fn.name);

            if (!name)
                return;

            out << "extern \"C\" auto ";

            if (*name == "main")
                out << "_I4main";
            else
                out << *name;

            out << "(";

            for (size_t i = 0;
                 i < fn.parameters.size();
                 ++i)
            {
                if (i != 0)
                    out << ", ";

                const Variable& parameter =
                    fn.parameters[i];

                tc::Opt<tc::String> parameter_name =
                    mangler.mangle(parameter.name);

                if (!parameter_name)
                    continue;

                out << type(parameter.type)
                    << " "
                    << *parameter_name;
            }

            if (fn.variadic)
            {
                if (!fn.parameters.empty())
                    out << ", ";

                out << "...";
            }

            out << ") -> "
                << type(fn.return_type);

            if (!fn.has_body)
            {
                line(";");
                return;
            }

            line(" {");

            const StmtNode& body =
                stmt_node(fn.body);

            std::visit(
                [this](const auto& body_node)
                {
                    function_body(body_node);
                },
                body
            );

            line("}");
        }

        void function_body(const BlockStmt& block)
        {
            for (NodeId id : block.statements)
                statement_node(stmt_node(id));
        }

        template <typename T>
        void function_body(const T&)
        {
            /*
             * Una FunctionDecl debería tener un BlockStmt como body.
             * Este overload evita errores de compilación si el árbol
             * está corrupto.
             */
        }

        // ========================================================
        // STRUCT
        // ========================================================

        void  structure(const StructDecl& st)
        {
            Mangler mangler;

            tc::String stname;

            tc::Opt<tc::String> mangled =
                mangler.mangle(st.name);

            if (mangled)
            {
                stname = *mangled;

                out << "struct "
                    << stname;

                if (!st.copyable)
                    out << " : hc::NonCopyable";

                out << " {";
            }
            else
            {
                line("struct {");
            }

            for (const Variable& field : st.fields)
            {
                out
                    << "    "
                    << type(field.type)
                    << " "
                    << field.name
                    << ";";
            }

            /*
             * Constructor solamente si tiene nombre.
             *
             * También evitamos fields.back() si no hay campos.
             */

            if (mangled && !st.fields.empty())
            {
                out << "    "
                    << stname
                    << "(";

                for (size_t i = 0;
                     i < st.fields.size();
                     ++i)
                {
                    if (i != 0)
                        out << ", ";

                    const Variable& field =
                        st.fields[i];

                    out
                        << type(field.type)
                        << " "
                        << field.name;
                }

                out << ") : ";

                for (size_t i = 0;
                     i < st.fields.size();
                     ++i)
                {
                    if (i != 0)
                        out << ", ";

                    const Variable& field =
                        st.fields[i];

                    out
                        << field.name
                        << "("
                        << field.name
                        << ")";
                }

                out << " {}";
            }

            if (mangled)
            {
                out << "    "
                    << stname
                    << "() = default;";
            }

            line("};");
        }

        // ========================================================
        // TYPEDEF
        // ========================================================

        void typedef_decl(const TypedefDecl& decl)
        {
            Mangler mangler;

            tc::Opt<tc::String> name =
                mangler.mangle(decl.name);

            if (!name)
                return;

            line(
                "using " +
                *name +
                " = " +
                type(decl.type) +
                ";"
            );
        }

        // ========================================================
        // ENUM
        // ========================================================

        void enumeration(const EnumDecl& decl)
        {
            Mangler mangler;

            tc::Opt<tc::String> name =
                mangler.mangle(decl.name);

            if (!name)
                return;

            out << "typedef enum "
                << *name
                << " {";

            for (size_t i = 0;
                 i < decl.values.size();
                 ++i)
            {
                tc::Opt<tc::String> value =
                    mangler.mangle(decl.values[i]);

                if (!value)
                    continue;

                out
                    << "    "
                    << *value;

                if (i + 1 < decl.values.size())
                    out << ",";

                out << ' ';
            }

            out << "} "
                << *name
                << ";";
        }

        // ========================================================
        // C++
        // ========================================================

        void cpp(const Cpp& cpp_block)
        {
            out << cpp_block.code;
        }

        // ========================================================
        // STATEMENTS
        // ========================================================

        void statement_node(const StmtNode& stmt)
        {
            std::visit(
                [this](const auto& value)
                {
                    statement(value);
                },
                stmt
            );
        }

        // --------------------------------------------------------
        // Block
        // --------------------------------------------------------

        void statement(const BlockStmt& block)
        {
            line("{");

            for (NodeId id : block.statements)
                statement_node(stmt_node(id));

            line("}");
        }

        // --------------------------------------------------------
        // Expression statement
        // --------------------------------------------------------

        void statement(const ExprStmt& stmt)
        {
            line(
                expression(expr_node(stmt.expression)) +
                ";"
            );
        }

        // --------------------------------------------------------
        // Return
        // --------------------------------------------------------

        void statement(const ReturnStmt& stmt)
        {
            if (stmt.has_value)
            {
                line(
                    "return " +
                    expression(expr_node(stmt.value)) +
                    ";"
                );
            }
            else
            {
                line("return;");
            }
        }

        // --------------------------------------------------------
        // Defer
        // --------------------------------------------------------

        void statement(const DeferStmt& stmt)
        {
            defer(stmt);
        }

        // --------------------------------------------------------
        // Break
        // --------------------------------------------------------

        void statement(const BreakStmt&)
        {
            line("break;");
        }

        // --------------------------------------------------------
        // Continue
        // --------------------------------------------------------

        void statement(const ContinueStmt&)
        {
            line("continue;");
        }

        // --------------------------------------------------------
        // Variable declaration
        // --------------------------------------------------------

        void statement(const VariableDeclStmt& stmt)
        {
            std::string result =
                type(stmt.type) +
                " " +
                stmt.name;

            if (stmt.has_initializer)
            {
                result +=
                    " = " +
                    expression(
                        expr_node(stmt.initializer)
                    );
            }

            result += ";";

            line(result);
        }

        // --------------------------------------------------------
        // If
        // --------------------------------------------------------

        void statement(const IfStmt& stmt)
        {
            line(
                "if (" +
                expression(expr_node(stmt.condition)) +
                ")"
            );

            statement_node(
                stmt_node(stmt.then_branch)
            );

            if (stmt.has_else)
            {
                line("else");

                statement_node(
                    stmt_node(stmt.else_branch)
                );
            }
        }

        // --------------------------------------------------------
        // While
        // --------------------------------------------------------

        void statement(const WhileStmt& stmt)
        {
            line(
                "while (" +
                expression(expr_node(stmt.condition)) +
                ")"
            );

            statement_node(
                stmt_node(stmt.body)
            );
        }

        // --------------------------------------------------------
        // Do
        // --------------------------------------------------------

        void statement(const DoStmt& stmt)
        {
            line("do");

            statement_node(
                stmt_node(stmt.body)
            );

            line(
                "while (" +
                expression(expr_node(stmt.condition)) +
                ");"
            );
        }

        // --------------------------------------------------------
        // Iter
        // --------------------------------------------------------
        void statement(const IterStmt& stmt)
        {
            auto& cursor_variable = std::get<VariableDeclStmt>(stmt_node(stmt.cursor_variable));
            const size_t iter_number = iter_count++;
            const auto* iterable_name =
                std::get_if<NameExpr>(&expr_node(stmt.iterable));
            std::string iterable;
            if (iterable_name == nullptr) {
                iterable = "_4temp4iter_" + std::to_string(iter_number);
                out << "{ auto " << iterable << " = "
                    << expression(expr_node(stmt.iterable)) << "; ";
            } else {
                iterable = expression(expr_node(stmt.iterable));
            }
            out << "for (size_t _I4idx = 0; _I4idx < " << iterable << ".size; ++_I4idx) {"
                << type(cursor_variable.type) << " " << cursor_variable.name << " (&(" << iterable << ".ptr[_I4idx]), _I4idx);";

            statement_node(stmt_node(stmt.body));
            
            out << "}";
            if (iterable_name == nullptr)
                out << "}";
        }

        // --------------------------------------------------------
        // For
        // --------------------------------------------------------

        void statement(const ForStmt& stmt)
        {
            out << "for (";

            if (stmt.has_initialization)
            {
                out << for_initialization(
                    stmt.initialization
                );
            }

            out << "; ";

            if (stmt.has_condition)
            {
                out << expression(
                    expr_node(stmt.condition)
                );
            }

            out << "; ";

            if (stmt.has_increment)
            {
                out << expression(
                    expr_node(stmt.increment)
                );
            }

            out << ")";

            statement_node(
                stmt_node(stmt.body)
            );
        }

        void statement(const SendStmt& stmt)
        {
            Mangler mangler;
            if (stmt.result)
            {
                out << "auto " << stmt.result->name << " = ";
            }
            tc::Opt<tc::String> mangled = mangler.mangle(stmt.message_function.name);
            if (mangled)
                out << *mangled;
            else
                out << stmt.message_function.name;
            out << "(";
            for (size_t i = 0; i < stmt.args.size(); ++i) {
                if (i != 0)
                    out << ", ";
                out << expression(expr_node(stmt.args[i]));
            }
            out << ");";
        }

        // ========================================================
        // FOR INITIALIZATION
        // ========================================================

        std::string for_initialization(NodeId id)
        {
            const StmtNode& stmt =
                stmt_node(id);

            return std::visit(
                [this](const auto& value) -> std::string
                {
                    return for_initialization_node(value);
                },
                stmt
            );
        }

        std::string for_initialization_node(
            const ExprStmt& stmt)
        {
            return expression(
                expr_node(stmt.expression)
            );
        }

        std::string for_initialization_node(
            const VariableDeclStmt& stmt)
        {
            std::string result =
                type(stmt.type) +
                " " +
                stmt.name;

            if (stmt.has_initializer)
            {
                result +=
                    " = " +
                    expression(
                        expr_node(stmt.initializer)
                    );
            }

            return result;
        }

        template <typename T>
        std::string for_initialization_node(const T&)
        {
            return "";
        }

        // ========================================================
        // DEFER
        // ========================================================

        void defer(const DeferStmt& stmt)
        {
            static size_t defer_no = 0;

            tc::String no =
                std::to_string(defer_no);

            out
                << "hc::Defer _I5defer"
                << std::to_string(no.size())
                << no
                << "4impl6detail2hc = [&](){\n";

            const StmtNode& body =
                stmt_node(stmt.body);

            std::visit(
                [this](const auto& value)
                {
                    defer_body(value);
                },
                body
            );

            line("};");

            ++defer_no;
        }

        void defer_body(const BlockStmt& block)
        {
            for (NodeId id : block.statements)
                statement_node(stmt_node(id));
        }

        template <typename T>
        void defer_body(const T&)
        {
        }

        // ========================================================
        // EXPRESSIONS
        // ========================================================

        std::string expression(const ExprNode& expr)
        {
            return std::visit(
                [this](const auto& value) -> std::string
                {
                    return expression_node(value);
                },
                expr
            );
        }

        std::string expression_node(const CastExpr& cast) {
            return "(" + type(cast.type) + ")(" + expression(expr_node(cast.expression)) + ")";
        }

        std::string expression_node(const InfoExpr& info) {
            return std::string(info.is_size ? "sizeof(" : "alignof(") +
                type(info.type) +
                ")";
        }

        // --------------------------------------------------------
        // Literal
        // --------------------------------------------------------

        std::string expression_node(const LiteralExpr& literal) {
            return literal.value;
        }

        std::string expression_node(const StringLiteralExpr& literal) {
            tc::String value = "hc::slice<const char>{" + literal.value + ", " + std::to_string(literal.length) + "}";
            return value;
        }

        // --------------------------------------------------------
        // Name
        // --------------------------------------------------------

        std::string expression_node(
            const NameExpr& name)
        {
            Mangler mangler;

            tc::Opt<tc::String> mangled =
                mangler.mangle(name.name);

            if (mangled)
                return *mangled;

            return name.name;
        }

        // --------------------------------------------------------
        // Unary
        // --------------------------------------------------------

        std::string expression_node(
            const UnaryExpr& unary)
        {
            return unary_operator(unary.op) +
                   expression(
                       expr_node(unary.operand)
                   );
        }

        // --------------------------------------------------------
        // Binary
        // --------------------------------------------------------

        std::string expression_node(
            const BinaryExpr& binary)
        {
            return "(" +
                   expression(
                       expr_node(binary.left)
                   ) +
                   " " +
                   binary_operator(binary.op) +
                   " " +
                   expression(
                       expr_node(binary.right)
                   ) +
                   ")";
        }

        // --------------------------------------------------------
        // Conditional
        // --------------------------------------------------------

        std::string expression_node(
            const ConditionalExpr& conditional)
        {
            return "(" +
                   expression(
                       expr_node(conditional.condition)
                   ) +
                   " ? " +
                   expression(
                       expr_node(conditional.when_true)
                   ) +
                   " : " +
                   expression(
                       expr_node(conditional.when_false)
                   ) +
                   ")";
        }

        // --------------------------------------------------------
        // Call
        // --------------------------------------------------------

        std::string expression_node(
            const CallExpr& call)
        {
            std::string result =
                expression(
                    expr_node(call.callee)
                );

            result += "(";

            for (size_t i = 0;
                 i < call.args.size();
                 ++i)
            {
                if (i != 0)
                    result += ", ";

                result += expression(
                    expr_node(call.args[i])
                );
            }

            result += ")";

            return result;
        }

        std::string expression_node(
            const VaArgExpr& va_arg)
        {
            return "va_arg(" +
                expression(expr_node(va_arg.args)) +
                ", " +
                type(va_arg.type) +
                ")";
        }

        // --------------------------------------------------------
        // Index
        // --------------------------------------------------------

        std::string expression_node(
            const IndexExpr& index)
        {
            return expression(
                       expr_node(index.object)
                   ) +
                   "[" +
                   expression(
                       expr_node(index.index)
                   ) +
                   "]";
        }

        // --------------------------------------------------------
        // Member
        // --------------------------------------------------------

        std::string expression_node(
            const MemberExpr& member)
        {
            return expression(
                       expr_node(member.object)
                   ) +
                   (member.arrow ? "->" : ".") +
                   member.member;
        }

        // --------------------------------------------------------
        // Make
        // --------------------------------------------------------

        std::string expression_node(
            const MakeExpr& make)
        {
            std::string result =
                type(make.type);

            result += "(";

            for (size_t i = 0;
                 i < make.args.size();
                 ++i)
            {
                if (i != 0)
                    result += ", ";

                result += expression(
                    expr_node(make.args[i])
                );
            }

            result += ")";

            return result;
        }

        std::string expression_node(
            const ArrayLiteralExpr& array)
        {
            std::string result =
                "hc::array<" + type(array.element_type) + ", " +
                std::to_string(array.elements.size()) + ">{";
            for (size_t i = 0; i < array.elements.size(); ++i) {
                if (i != 0)
                    result += ", ";
                result += expression(expr_node(array.elements[i]));
            }
            result += "}";
            return result;
        }

        // ========================================================
        // OPERATORS
        // ========================================================

        static std::string unary_operator(TokenKind kind)
        {
            switch (kind)
            {
            case TokenKind::Plus:
                return "+";

            case TokenKind::Minus:
                return "-";

            case TokenKind::LogicalNot:
                return "!";

            case TokenKind::BitNot:
                return "~";

            case TokenKind::Star:
                return "*";

            case TokenKind::BitAnd:
                return "&";

            case TokenKind::PlusPlus:
                return "++";

            case TokenKind::MinusMinus:
                return "--";

            default:
                return "";
            }
        }

        static std::string binary_operator(TokenKind kind)
        {
            switch (kind)
            {
            case TokenKind::Plus:
                return "+";

            case TokenKind::Minus:
                return "-";

            case TokenKind::Star:
                return "*";

            case TokenKind::Slash:
                return "/";

            case TokenKind::Percent:
                return "%";

            case TokenKind::Equal:
                return "=";

            case TokenKind::PlusEqual:
                return "+=";

            case TokenKind::MinusEqual:
                return "-=";

            case TokenKind::StarEqual:
                return "*=";

            case TokenKind::SlashEqual:
                return "/=";

            case TokenKind::PercentEqual:
                return "%=";

            case TokenKind::EqualEqual:
                return "==";

            case TokenKind::NotEqual:
                return "!=";

            case TokenKind::Less:
                return "<";

            case TokenKind::LessEqual:
                return "<=";

            case TokenKind::Greater:
                return ">";

            case TokenKind::GreaterEqual:
                return ">=";

            case TokenKind::LogicalAnd:
                return "&&";

            case TokenKind::LogicalOr:
                return "||";

            case TokenKind::BitAnd:
                return "&";

            case TokenKind::BitOr:
                return "|";

            case TokenKind::BitXor:
                return "^";

            default:
                return "";
            }
        }
    };
}

#endif