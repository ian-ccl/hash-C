#ifndef TYPES_HPP
#define TYPES_HPP

#include "../libs/transcode/transcode.hpp"

#include <functional>
#include <fstream>
#include <string>
#include <string_view>
#include <unordered_set>
#include <utility>
#include <variant>
#include <vector>
#include <memory>
namespace hc {

    // ============================================================
    // TEMPLATES
    // ============================================================

    struct TemplateInfo {
        size_t args{0};
        std::string name;
        std::string code;

        bool is_strsafe : 1 {false};
        bool is_type_only : 1 {false};

        bool operator==(const TemplateInfo& other) const {
            return name == other.name;
        }

        bool operator==(std::string_view text) const {
            return name == text;
        }
    };

}

template <>
struct std::hash<hc::TemplateInfo> {
    using is_transparent = void;

    size_t operator()(const hc::TemplateInfo& obj) const {
        return std::hash<std::string>{}(obj.name);
    }

    size_t operator()(std::string_view text) const {
        return std::hash<std::string_view>{}(text);
    }
};

namespace hc {

    struct TemplateInfoEqual {
        using is_transparent = void;

        bool operator()(
            const TemplateInfo& a,
            const TemplateInfo& b
        ) const {
            return a.name == b.name;
        }

        bool operator()(
            const TemplateInfo& a,
            std::string_view b
        ) const {
            return a.name == b;
        }

        bool operator()(
            std::string_view a,
            const TemplateInfo& b
        ) const {
            return a == b.name;
        }
    };

    using Templates =
        tc::Set<
            TemplateInfo,
            std::hash<TemplateInfo>,
            TemplateInfoEqual
        >;


    // ============================================================
    // TODO
    // ============================================================

    enum class todo_id {
        OTHER_ID = 0,
        TYPE_ID = 1
    };

    struct todo {
        std::vector<std::string> args = {};

        std::function<bool(std::vector<std::string>&)> func =
            [](std::vector<std::string>&) {
                return false;
            };

        todo_id id = todo_id::OTHER_ID;

        bool operator()() {
            return func(args);
        }
    };

    inline std::vector<todo>& todos() {
        static std::vector<todo> todos;
        return todos;
    }


    // ============================================================
    // TOKENS
    // ============================================================

    enum class TokenKind {
        End,

        Identifier,
        Integer,
        Float,
        String,
        Character,

        // Declarations
        Fn,
        Struct,
        CStruct,
        Typedef,
        ExternType,
        Enum,

        // Statements
        If,
        Else,
        While,
        Do,
        For,
        Switch,
        Case,
        Default,
        Defer,
        Break,
        Continue,
        Return,
        Send,
        Iter,
        ArrayLiteral,

        // Literals
        True,
        False,
        Nullptr,

        // Arithmetic
        Plus,
        Minus,
        Star,
        Slash,
        Percent,

        PlusPlus,
        MinusMinus,

        // Assignment
        Equal,
        PlusEqual,
        MinusEqual,
        StarEqual,
        SlashEqual,
        PercentEqual,

        // Comparison
        EqualEqual,
        NotEqual,
        Less,
        LessEqual,
        Greater,
        GreaterEqual,

        // Logical
        LogicalAnd,
        LogicalOr,

        // Bitwise
        BitAnd,
        BitOr,
        BitXor,
        BitNot,
        LogicalNot,

        // Other operators
        Arrow,
        Question,
        Colon,

        Dot,
        Ellipsis,
        Comma,
        Semicolon,
        At,

        // Parentheses
        LParen,
        RParen,

        // Braces
        LBrace,
        RBrace,

        // Brackets
        LBracket,
        RBracket,

        // Special
        Cpp,
        Make,
        Cast,
        On,
        Sizeof,
        Alignof,
        Typeof
    };


    struct Token {
        TokenKind kind;
        tc::String text;
        size_t position = 0;

        tc::Position source_position(
            const tc::Source& source
        ) const noexcept {
            return source.position(position);
        }
    };


    // ============================================================
    // AST / NODE IDs
    // ============================================================

    using NodeId = size_t;


    // ============================================================
    // TYPES
    // ============================================================

    struct Type {
        enum class Kind {
            Named,
            Pointer,
            Slice,
            Array,
            Constant,
            Cursor,
            Atomic,
            Typeof,
            Function
        };

        Kind kind = Kind::Named;

        // Used by Named.
        // For compound types this is the name of the base type.
        tc::String name = "";

        // Used by compound types.
        std::unique_ptr<Type> subtype = nullptr;
                
        // Used by Array.
        size_t size = 0;

        // Used by Typeof.
        NodeId expression = 0;

        // Used by Function.
        std::vector<Type> parameters;


        static Type named(tc::String name) {
            Type result;

            result.kind = Kind::Named;
            result.name = std::move(name);

            return result;
        }


        static Type pointer(Type type) {
            Type result;

            result.kind = Kind::Pointer;
            result.name = type.name;
            result.size = 0;
            result.subtype = std::make_unique<Type>(std::move(type));
            

            return result;
        }


        static Type slice(Type type) {
            Type result;

            result.kind = Kind::Slice;
            result.name = type.name;

            result.size = 0;
            result.subtype = std::make_unique<Type>(std::move(type));

            return result;
        }
        static Type cursor(Type type) {
            Type result;

            result.kind = Kind::Cursor;
            result.name = type.name;

            result.size = 0;
            result.subtype = std::make_unique<Type>(std::move(type));

            return result;
        }

        static Type array(
            Type type,
            size_t size
        ) {
            Type result;

            result.kind = Kind::Array;
            result.name = type.name;
            result.subtype = std::make_unique<Type>(std::move(type));
;
            result.size = size;

            return result;
        }


        static Type constant(Type type) {
            Type result;

            result.kind = Kind::Constant;
            result.name = type.name;
            result.subtype = std::make_unique<Type>(std::move(type));

            return result;
        }
        static Type atomic(Type type) {
            Type result;

            result.kind = Kind::Atomic;
            result.name = type.name;
            result.subtype = std::make_unique<Type>(std::move(type));

            return result;
        }

        static Type function(std::vector<Type> parameters, Type return_type) {
            Type result;
            result.kind = Kind::Function;
            result.subtype = std::make_unique<Type>(std::move(return_type));
            result.parameters = std::move(parameters);
            return result;
        }
    };


    struct Variable {
        Type type;
        tc::String name;
    };


    // ============================================================
    // EXPRESSIONS
    // ============================================================

    struct LiteralExpr {
        tc::String value;
    };
    struct StringLiteralExpr {
        tc::String value;
        size_t length;
    };

    struct NameExpr {
        tc::String name;
    };


    struct UnaryExpr {
        TokenKind op;
        NodeId operand;
    };


    struct BinaryExpr {
        NodeId left;
        TokenKind op;
        NodeId right;
    };


    struct ConditionalExpr {
        NodeId condition;
        NodeId when_true;
        NodeId when_false;
    };


    struct CallExpr {
        NodeId callee;
        std::vector<NodeId> args;
    };

    struct VaArgExpr {
        NodeId args;
        Type type;
    };


    struct IndexExpr {
        NodeId object;
        NodeId index;
    };


    struct MemberExpr {
        NodeId object;
        tc::String member;

        // false = .
        // true  = ->
        bool arrow = false;
    };


    struct MakeExpr {
        Type type;
        std::vector<NodeId> args;
    };

    struct ArrayLiteralExpr {
        Type element_type;
        std::vector<NodeId> elements;
    };

    struct CastExpr {
        Type type;
        NodeId expression;
    };

    struct InfoExpr {
        /*
        true -> sizeof

        false -> alignof
        */
        bool is_size;

        Type type;
    };

    using ExprNode = std::variant<
        LiteralExpr,
        StringLiteralExpr,
        NameExpr,
        UnaryExpr,
        BinaryExpr,
        ConditionalExpr,
        CallExpr,
        VaArgExpr,
        IndexExpr,
        MemberExpr,
        MakeExpr,
        ArrayLiteralExpr,
        CastExpr,
        InfoExpr
    >;


    // ============================================================
    // STATEMENTS
    // ============================================================

    struct BlockStmt {
        std::vector<NodeId> statements;
    };


    struct ReturnStmt {
        NodeId value = 0;
        bool has_value = false;
    };


    struct BreakStmt {
    };


    struct ContinueStmt {
    };


    struct VariableDeclStmt {
        Type type;
        tc::String name;

        NodeId initializer = 0;
        bool has_initializer = false;
    };


    struct ExprStmt {
        NodeId expression;
    };


    struct DeferStmt {
        NodeId body;
    };


    struct IfStmt {
        NodeId condition;
        NodeId then_branch;

        NodeId else_branch = 0;
        bool has_else = false;
    };


    struct WhileStmt {
        NodeId condition;
        NodeId body;
    };


    struct DoStmt {
        NodeId body;
        NodeId condition;
    };


    struct ForStmt {
        NodeId initialization = 0;
        NodeId condition = 0;
        NodeId increment = 0;
        NodeId body = 0;

        bool has_initialization = false;
        bool has_condition = false;
        bool has_increment = false;
    };

    struct IterStmt {
        NodeId body = 0;
        NodeId cursor_variable = 0;
        NodeId iterable = 0;
    };

    struct SendStmt {
        NameExpr message_function;
        tc::Opt<NameExpr> result;
        std::vector<NodeId> args;
    };

    using StmtNode = std::variant<
        BlockStmt,
        ReturnStmt,
        BreakStmt,
        ContinueStmt,
        VariableDeclStmt,
        ExprStmt,
        DeferStmt,
        IfStmt,
        WhileStmt,
        DoStmt,
        ForStmt,
        IterStmt,
        SendStmt
    >;


    // ============================================================
    // DECLARATIONS
    // ============================================================

    struct FunctionDecl {
        tc::String name;

        std::vector<Variable> parameters;
        bool variadic = false;

        Type return_type;

        NodeId body = 0;
        bool has_body = false;
        size_t position = 0;
    };


    struct StructDecl {
        tc::String name;

        bool copyable = false;

        std::vector<Variable> fields;
        size_t position = 0;
    };


    struct TypedefDecl {
        tc::String name;
        Type type;
        size_t position = 0;
    };

    struct ExternTypeDecl {
        tc::String name;
        tc::String cpp_type;
        size_t position = 0;
    };


    struct EnumDecl {
        tc::String name;
        std::vector<tc::String> values;
        size_t position = 0;
    };


    struct Cpp {
        tc::String code;
    };


    using Decl = std::variant<
        FunctionDecl,
        StructDecl,
        TypedefDecl,
        ExternTypeDecl,
        EnumDecl,
        Cpp
    >;


    // ============================================================
    // PARSED PROGRAM
    // ============================================================

    struct ParsedProgram {
        std::vector<Decl> declarations;

        std::vector<ExprNode> expressions;
        std::vector<size_t> expression_positions;
        std::vector<StmtNode> statements;
        std::vector<size_t> statement_positions;
        size_t current_position = 0;


        NodeId add_expr(ExprNode expr) {
            NodeId id = expressions.size();

            expressions.push_back(std::move(expr));
            expression_positions.push_back(current_position);

            return id;
        }


        NodeId add_stmt(StmtNode stmt) {
            NodeId id = statements.size();

            statements.push_back(std::move(stmt));
            statement_positions.push_back(current_position);

            return id;
        }


        ExprNode& expr(NodeId id) {
            return expressions[id];
        }


        const ExprNode& expr(NodeId id) const {
            return expressions[id];
        }


        StmtNode& stmt(NodeId id) {
            return statements[id];
        }


        const StmtNode& stmt(NodeId id) const {
            return statements[id];
        }
    };


    // ============================================================
    // MODULES
    // ============================================================

    struct ModuleSource {
        std::string api;
        std::string implementation;
    };


    struct Module {
        std::string name;
        std::string api;
        std::string implementation;
        std::string filename;
    };


    struct LoadedModule {
        std::string name;
        std::string api;
        std::vector<std::string> imports;
        std::string filename;
        std::string code;
    };


    // ============================================================
    // PROCESS
    // ============================================================

    struct ProcessResult {
        std::string stdout;
        std::string stderr;
        int exit_code;
    };


#ifdef _WIN32

    #define popen _popen
    #define pclose _pclose

#endif


    static inline ProcessResult shell(
        std::string cmd
    ) {
        ProcessResult result;

        FILE* pipe = popen(
            (cmd + " 2>&1").c_str(),
            "r"
        );

        if (pipe == nullptr) {
            result.exit_code = -1;
            return result;
        }

        char buffer[4096];

        while (fgets(buffer, sizeof(buffer), pipe) != nullptr) {
            result.stdout += buffer;
        }

        result.exit_code = pclose(pipe);

        return result;
    }

}

#endif