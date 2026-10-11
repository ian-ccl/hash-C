#ifndef SEMANTIC_HPP
#define SEMANTIC_HPP

#include "diagnostics.hpp"
#include "types.hpp"

#include <algorithm>
#include <regex>
#include <string>
#include <unordered_map>
#include <unordered_set>
#include <utility>
#include <variant>
#include <vector>

namespace hc {

    class SemanticAnalyzer {
        using Scope = std::unordered_map<tc::String, Type>;

        const ParsedProgram& program;
        const std::unordered_set<tc::String>& known_types;
        Diagnostics& diagnostics;

        std::unordered_map<tc::String, const FunctionDecl*> functions;
        std::unordered_map<tc::String, const StructDecl*> structures;
        std::unordered_map<tc::String, const TypedefDecl*> aliases;
        std::unordered_map<tc::String, tc::String> external_types;
        std::unordered_map<tc::String, Type> global_variables;
        std::unordered_set<tc::String> enum_values;
        std::unordered_set<tc::String> cpp_functions;
        std::vector<Scope> scopes;
        const FunctionDecl* current_function = nullptr;
        size_t loop_depth = 0;

        static Type unknown_type() {
            return Type::named("__hcc_unknown");
        }

        static Type clone_type(const Type& type) {
            Type result;
            result.kind = type.kind;
            result.name = type.name;
            result.size = type.size;
            result.expression = type.expression;
            result.parameters.reserve(type.parameters.size());
            for (const Type& parameter : type.parameters)
                result.parameters.push_back(clone_type(parameter));

            if (type.subtype)
                result.subtype =
                    std::make_unique<Type>(clone_type(*type.subtype));

            return result;
        }

        static Type without_constant(const Type& type) {
            Type result = clone_type(type);
            while (
                result.kind == Type::Kind::Constant &&
                result.subtype
            ) {
                result = std::move(*result.subtype);
            }
            return result;
        }

        size_t expr_position(NodeId id) const {
            if (id < program.expression_positions.size())
                return program.expression_positions[id];
            return 0;
        }

        size_t stmt_position(NodeId id) const {
            if (id < program.statement_positions.size())
                return program.statement_positions[id];
            return 0;
        }

        void error(const std::string& message, size_t position) {
            diagnostics.error("semantic", message, position);
        }

        bool is_unknown(const Type& type) const {
            return type.kind == Type::Kind::Named &&
                type.name == "__hcc_unknown";
        }

        bool is_scalar(const Type& type) const {
            if (type.kind == Type::Kind::Constant && type.subtype)
                return is_scalar(*type.subtype);
            if (const Type* target = alias_target(type))
                return is_scalar(*target);
            return is_numeric(type) ||
                type.kind == Type::Kind::Pointer ||
                type.kind == Type::Kind::Cursor;
        }

        const Type* alias_target(const Type& type) const {
            if (type.kind != Type::Kind::Named)
                return nullptr;

            const auto found = aliases.find(type.name);
            if (found == aliases.end())
                return nullptr;

            return &found->second->type;
        }

        bool is_numeric(const Type& type, size_t depth = 0) const {
            if (depth > aliases.size() + 1)
                return false;

            if (type.kind == Type::Kind::Constant && type.subtype)
                return is_numeric(*type.subtype, depth + 1);

            if (const Type* target = alias_target(type))
                return is_numeric(*target, depth + 1);

            if (type.kind != Type::Kind::Named)
                return false;

            return type.name == "int" ||
                type.name == "uint" ||
                type.name == "float" ||
                type.name == "bool" ||
                type.name == "char" ||
                type.name == "ubyte" ||
                type.name == "ibyte";
        }

        bool compatible(
            const Type& expected,
            const Type& actual,
            size_t depth = 0
        ) {
            if (depth > aliases.size() + 64)
                return true;

            if (is_unknown(expected) || is_unknown(actual))
                return true;

            if (
                actual.kind == Type::Kind::Named &&
                actual.name == "__hcc_nullptr" &&
                (
                    expected.kind == Type::Kind::Pointer ||
                    expected.kind == Type::Kind::Slice
                )
            ) {
                return true;
            }

            if (
                expected.kind == Type::Kind::Named &&
                expected.name == "__hcc_nullptr" &&
                (
                    actual.kind == Type::Kind::Pointer ||
                    actual.kind == Type::Kind::Slice
                )
            ) {
                return true;
            }

            if (expected.kind == Type::Kind::Typeof) {
                Type resolved = infer(expected.expression);
                return compatible(resolved, actual, depth + 1);
            }

            if (actual.kind == Type::Kind::Typeof) {
                Type resolved = infer(actual.expression);
                return compatible(expected, resolved, depth + 1);
            }

            if (
                expected.kind == Type::Kind::Constant &&
                expected.subtype
            ) {
                return compatible(*expected.subtype, actual, depth + 1);
            }

            if (
                actual.kind == Type::Kind::Constant &&
                actual.subtype
            ) {
                return compatible(expected, *actual.subtype, depth + 1);
            }

            if (const Type* target = alias_target(expected))
                return compatible(*target, actual, depth + 1);

            if (const Type* target = alias_target(actual))
                return compatible(expected, *target, depth + 1);

            if (is_numeric(expected) && is_numeric(actual))
                return true;

            if (expected.kind != actual.kind)
            {
                if (
                    expected.kind == Type::Kind::Slice &&
                    actual.kind == Type::Kind::Array &&
                    expected.subtype &&
                    actual.subtype
                ) {
                    return compatible(
                        *expected.subtype,
                        *actual.subtype,
                        depth + 1
                    );
                }
                return false;
            }

            if (expected.kind == Type::Kind::Named)
                return expected.name == actual.name;

            if (expected.kind == Type::Kind::Function) {
                if (
                    expected.parameters.size() != actual.parameters.size() ||
                    !expected.subtype ||
                    !actual.subtype ||
                    !compatible(*expected.subtype, *actual.subtype, depth + 1)
                ) {
                    return false;
                }
                for (size_t i = 0; i < expected.parameters.size(); ++i) {
                    if (!compatible(
                        expected.parameters[i],
                        actual.parameters[i],
                        depth + 1
                    )) {
                        return false;
                    }
                }
                return true;
            }

            if (
                expected.kind == Type::Kind::Array &&
                expected.size != actual.size
            ) {
                return false;
            }

            if (!expected.subtype || !actual.subtype)
                return true;

            return compatible(
                *expected.subtype,
                *actual.subtype,
                depth + 1
            );
        }

        void check_type(const Type& type, size_t position) {
            switch (type.kind) {
                case Type::Kind::Named:
                    if (
                        !is_unknown(type) &&
                        known_types.find(type.name) == known_types.end() &&
                        aliases.find(type.name) == aliases.end() &&
                        type.name != "va_list"
                    ) {
                        error("unknown type `" + type.name + "`", position);
                    }
                    return;

                case Type::Kind::Typeof:
                    infer(type.expression);
                    return;

                case Type::Kind::Function:
                    if (type.subtype)
                        check_type(*type.subtype, position);
                    for (const Type& parameter : type.parameters)
                        check_type(parameter, position);
                    return;

                default:
                    if (type.subtype)
                        check_type(*type.subtype, position);
                    return;
            }
        }

        void push_scope() {
            scopes.emplace_back();
        }

        void pop_scope() {
            scopes.pop_back();
        }

        Type* find_variable(const tc::String& name) {
            for (auto scope = scopes.rbegin(); scope != scopes.rend(); ++scope) {
                const auto found = scope->find(name);
                if (found != scope->end())
                    return &found->second;
            }
            const auto global = global_variables.find(name);
            return global == global_variables.end()
                ? nullptr
                : &global->second;
        }

        bool is_const_type(const Type& type, size_t depth = 0) const {
            if (depth > aliases.size() + 1)
                return false;
            if (type.kind == Type::Kind::Constant)
                return true;
            if (const Type* target = alias_target(type))
                return is_const_type(*target, depth + 1);
            return false;
        }

        bool is_lvalue(NodeId id) {
            if (id >= program.expressions.size())
                return false;

            return std::visit(
                [this](const auto& node) {
                    using T = std::decay_t<decltype(node)>;
                    if constexpr (std::is_same_v<T, NameExpr>) {
                        return find_variable(node.name) != nullptr;
                    } else if constexpr (
                        std::is_same_v<T, MemberExpr> ||
                        std::is_same_v<T, IndexExpr>
                    ) {
                        return true;
                    } else if constexpr (std::is_same_v<T, UnaryExpr>) {
                        return node.op == TokenKind::Star;
                    }
                    return false;
                },
                program.expr(id)
            );
        }

        bool is_modifiable_lvalue(NodeId id) {
            return is_lvalue(id) && !is_const_type(infer(id));
        }

        void check_condition(NodeId id) {
            Type condition = infer(id);
            if (!is_unknown(condition) && !is_scalar(condition))
                error(
                    "condition must have a scalar type",
                    expr_position(id)
                );
        }

        void declare_variable(
            const tc::String& name,
            const Type& type,
            size_t position
        ) {
            if (scopes.empty())
                push_scope();

            auto [_, inserted] =
                scopes.back().emplace(name, clone_type(type));

            if (!inserted)
                error("duplicate variable `" + name + "` in this scope", position);
        }

        Type infer_call(const CallExpr& call, size_t position) {
            const auto* callee =
                std::get_if<NameExpr>(&program.expr(call.callee));

            if (callee == nullptr) {
                infer(call.callee);
                for (NodeId arg : call.args)
                    infer(arg);
                return unknown_type();
            }

            if (
                callee->name == "va_start" ||
                callee->name == "va_end" ||
                callee->name == "va_copy"
            ) {
                const size_t expected_count =
                    callee->name == "va_start"
                        ? 2
                        : callee->name == "va_copy"
                            ? 2
                            : 1;

                if (call.args.size() != expected_count) {
                    error(
                        "`" + callee->name + "` expects " +
                        std::to_string(expected_count) + " argument(s)",
                        position
                    );
                }

                if (!call.args.empty()) {
                    Type list = infer(call.args[0]);
                    if (!is_unknown(list) && list.name != "va_list")
                        error("first argument must have type `va_list`", position);
                }

                if (callee->name == "va_start") {
                    if (current_function == nullptr || !current_function->variadic) {
                        error("`va_start` requires a variadic function", position);
                    } else if (
                        call.args.size() >= 2 &&
                        !current_function->parameters.empty()
                    ) {
                        const auto* last_parameter =
                            std::get_if<NameExpr>(
                                &program.expr(call.args[1])
                            );
                        if (
                            last_parameter == nullptr ||
                            last_parameter->name !=
                                current_function->parameters.back().name
                        ) {
                            error(
                                "the second argument to `va_start` must be the last named parameter",
                                expr_position(call.args[1])
                            );
                        }
                    }
                }

                for (size_t i = 1; i < call.args.size(); ++i)
                    infer(call.args[i]);

                return Type::named("void");
            }

            const auto function = functions.find(callee->name);
            if (function == functions.end()) {
                if (Type* variable = find_variable(callee->name)) {
                    Type callable = without_constant(*variable);
                    if (
                        callable.kind == Type::Kind::Function &&
                        callable.subtype
                    ) {
                        if (call.args.size() != callable.parameters.size()) {
                            error(
                                "function value `" + callee->name + "` expects " +
                                std::to_string(callable.parameters.size()) +
                                " argument(s), but got " +
                                std::to_string(call.args.size()),
                                position
                            );
                        }
                        for (size_t i = 0; i < call.args.size(); ++i) {
                            Type actual = infer(call.args[i]);
                            if (
                                i < callable.parameters.size() &&
                                !compatible(callable.parameters[i], actual)
                            ) {
                                error(
                                    "argument " + std::to_string(i + 1) +
                                    " of function value `" + callee->name +
                                    "` has an incompatible type",
                                    expr_position(call.args[i])
                                );
                            }
                        }
                        return clone_type(*callable.subtype);
                    }
                }

                const bool standard_runtime_function =
                    callee->name == "std:printf" ||
                    callee->name == "std:printfln" ||
                    callee->name == "std:readln";

                if (
                    !standard_runtime_function &&
                    cpp_functions.find(callee->name) == cpp_functions.end()
                ) {
                    const tc::String message =
                        find_variable(callee->name) != nullptr
                            ? "variable `" + callee->name +
                                "` is not callable"
                            : "unknown function `" + callee->name + "`";
                    error(message, expr_position(call.callee));
                }

                for (NodeId arg : call.args)
                    infer(arg);

                return unknown_type();
            }

            const FunctionDecl& fn = *function->second;
            const size_t fixed_count = fn.parameters.size();

            if (
                call.args.size() < fixed_count ||
                (!fn.variadic && call.args.size() != fixed_count)
            ) {
                error(
                    "function `" + callee->name + "` expects " +
                    (fn.variadic ? "at least " : "") +
                    std::to_string(fixed_count) + " argument(s), but got " +
                    std::to_string(call.args.size()),
                    position
                );
            }

            for (size_t i = 0; i < call.args.size(); ++i) {
                Type actual = infer(call.args[i]);
                if (i >= fixed_count)
                    continue;

                const Type& expected = fn.parameters[i].type;
                if (!compatible(expected, actual)) {
                    error(
                        "argument " + std::to_string(i + 1) +
                        " of `" + callee->name +
                        "` has an incompatible type",
                        expr_position(call.args[i])
                    );
                }
            }

            return clone_type(fn.return_type);
        }

        Type infer_binary(const BinaryExpr& binary, size_t position) {
            Type left = infer(binary.left);
            Type right = infer(binary.right);

            switch (binary.op) {
                case TokenKind::Equal:
                case TokenKind::PlusEqual:
                case TokenKind::MinusEqual:
                case TokenKind::StarEqual:
                case TokenKind::SlashEqual:
                case TokenKind::PercentEqual:
                    if (!is_modifiable_lvalue(binary.left))
                        error("left side of assignment is not modifiable", position);
                    if (!compatible(left, right)) {
                        error("cannot assign an incompatible value", position);
                    }
                    return left;

                case TokenKind::LogicalAnd:
                case TokenKind::LogicalOr:
                    if (
                        (!is_unknown(left) && !is_scalar(left)) ||
                        (!is_unknown(right) && !is_scalar(right))
                    ) {
                        error("logical operators require scalar operands", position);
                    }
                    return Type::named("bool");

                case TokenKind::EqualEqual:
                case TokenKind::NotEqual:
                case TokenKind::Less:
                case TokenKind::LessEqual:
                case TokenKind::Greater:
                case TokenKind::GreaterEqual:
                    if (
                        !compatible(left, right) &&
                        !is_unknown(left) &&
                        !is_unknown(right)
                    ) {
                        error("comparison operands have incompatible types", position);
                    }
                    return Type::named("bool");

                default:
                    if (
                        is_numeric(left) &&
                        is_numeric(right)
                    ) {
                        return left.name == "float" || right.name == "float"
                            ? Type::named("float")
                            : Type::named("int");
                    }
                    if (
                        binary.op == TokenKind::Plus &&
                        left.kind == Type::Kind::Pointer &&
                        is_numeric(right)
                    ) {
                        return left;
                    }
                    if (
                        binary.op == TokenKind::Plus &&
                        right.kind == Type::Kind::Pointer &&
                        is_numeric(left)
                    ) {
                        return right;
                    }
                    if (
                        binary.op == TokenKind::Minus &&
                        left.kind == Type::Kind::Pointer &&
                        compatible(left, right)
                    ) {
                        return Type::named("int");
                    }
                    if (
                        !is_unknown(left) ||
                        !is_unknown(right)
                    ) {
                        error("arithmetic operators require numeric operands", position);
                    }
                    return unknown_type();
            }
        }

    public:
        SemanticAnalyzer(
            const ParsedProgram& program,
            const std::unordered_set<tc::String>& known_types,
            Diagnostics& diagnostics
        )
            : program(program),
              known_types(known_types),
              diagnostics(diagnostics) {
        }

        bool analyze() {
            collect_declarations();
            check_declarations();
            return !diagnostics.has_errors();
        }

        Type infer(NodeId id) {
            if (id >= program.expressions.size())
                return unknown_type();

            const ExprNode& expression = program.expr(id);
            const size_t position = expr_position(id);

            return std::visit(
                [this, id, position](const auto& node) -> Type {
                    using T = std::decay_t<decltype(node)>;

                    if constexpr (std::is_same_v<T, LiteralExpr>) {
                        if (node.value == "true" || node.value == "false")
                            return Type::named("bool");
                        if (node.value == "nullptr")
                            return Type::named("__hcc_nullptr");
                        if (node.value.find('.') != tc::String::npos)
                            return Type::named("float");
                        return Type::named("int");
                    } else if constexpr (std::is_same_v<T, StringLiteralExpr>) {
                        return Type::slice(Type::constant(Type::named("char")));
                    } else if constexpr (std::is_same_v<T, NameExpr>) {
                        if (Type* variable = find_variable(node.name))
                            return clone_type(*variable);
                        const auto function = functions.find(node.name);
                        if (function != functions.end()) {
                            std::vector<Type> parameters;
                            parameters.reserve(
                                function->second->parameters.size()
                            );
                            for (const Variable& parameter : function->second->parameters)
                                parameters.push_back(clone_type(parameter.type));
                            return Type::function(
                                std::move(parameters),
                                clone_type(function->second->return_type)
                            );
                        }
                        if (enum_values.find(node.name) != enum_values.end())
                            return Type::named("int");
                        error("unknown name `" + node.name + "`", position);
                        return unknown_type();
                    } else if constexpr (std::is_same_v<T, UnaryExpr>) {
                        Type operand = without_constant(infer(node.operand));
                        if (
                            node.op == TokenKind::PlusPlus ||
                            node.op == TokenKind::MinusMinus
                        ) {
                            if (!is_modifiable_lvalue(node.operand))
                                error(
                                    "increment/decrement requires a modifiable value",
                                    position
                                );
                            if (
                                !is_unknown(operand) &&
                                !is_numeric(operand) &&
                                operand.kind != Type::Kind::Pointer
                            ) {
                                error(
                                    "increment/decrement requires a numeric or pointer value",
                                    position
                                );
                            }
                            return operand;
                        }
                        if (node.op == TokenKind::BitAnd)
                        {
                            if (!is_lvalue(node.operand))
                                error("address-of requires an addressable value", position);
                            return Type::pointer(std::move(operand));
                        }
                        if (node.op == TokenKind::Star) {
                            if (
                                operand.subtype &&
                                (
                                    operand.kind == Type::Kind::Pointer ||
                                    operand.kind == Type::Kind::Cursor
                                )
                            ) {
                                return clone_type(*operand.subtype);
                            }
                            if (!is_unknown(operand))
                                error("cannot dereference a non-pointer value", position);
                            return unknown_type();
                        }
                        if (
                            node.op != TokenKind::LogicalNot &&
                            !is_unknown(operand) &&
                            !is_numeric(operand)
                        ) {
                            error("unary arithmetic operator requires a numeric operand", position);
                            return unknown_type();
                        }
                        if (node.op == TokenKind::LogicalNot)
                            return Type::named("bool");
                        return operand;
                    } else if constexpr (std::is_same_v<T, BinaryExpr>) {
                        return infer_binary(node, position);
                    } else if constexpr (std::is_same_v<T, ConditionalExpr>) {
                        infer(node.condition);
                        Type when_true = infer(node.when_true);
                        Type when_false = infer(node.when_false);
                        if (!compatible(when_true, when_false))
                            error("conditional branches have incompatible types", position);
                        return when_true;
                    } else if constexpr (std::is_same_v<T, CallExpr>) {
                        return infer_call(node, position);
                    } else if constexpr (std::is_same_v<T, VaArgExpr>) {
                        Type list = infer(node.args);
                        if (
                            !is_unknown(list) &&
                            list.name != "va_list"
                        ) {
                            error("first argument to `va_arg` must be a `va_list`", position);
                        }
                        check_type(node.type, position);
                        return clone_type(node.type);
                    } else if constexpr (std::is_same_v<T, IndexExpr>) {
                        Type object = without_constant(infer(node.object));
                        infer(node.index);
                        if (
                            object.subtype &&
                            (
                                object.kind == Type::Kind::Array ||
                                object.kind == Type::Kind::Slice ||
                                object.kind == Type::Kind::Pointer ||
                                object.kind == Type::Kind::Cursor
                            )
                        ) {
                            return clone_type(*object.subtype);
                        }
                        if (!is_unknown(object))
                            error("indexing requires an array, slice, or pointer", position);
                        return unknown_type();
                    } else if constexpr (std::is_same_v<T, MemberExpr>) {
                        Type object = without_constant(infer(node.object));
                        if (
                            node.arrow &&
                            object.kind == Type::Kind::Pointer &&
                            object.subtype
                        ) {
                            object = without_constant(*object.subtype);
                        }

                        if (
                            node.arrow &&
                            object.kind != Type::Kind::Named &&
                            object.kind != Type::Kind::Pointer
                        ) {
                            error("`->` requires a pointer to a struct", position);
                            return unknown_type();
                        }

                        if (
                            !node.arrow &&
                            object.kind == Type::Kind::Pointer
                        ) {
                            error(
                                "pointer members require `->`, not `.`",
                                position
                            );
                            return unknown_type();
                        }

                        if (
                            (
                                object.kind == Type::Kind::Array ||
                                object.kind == Type::Kind::Slice ||
                                object.kind == Type::Kind::Cursor
                            ) &&
                            (node.member == "size" || node.member == "ptr")
                        ) {
                            if (node.member == "ptr" && object.subtype)
                                return Type::pointer(clone_type(*object.subtype));
                            return node.member == "size"
                                ? Type::named("uint")
                                : unknown_type();
                        }

                        if (
                            object.kind == Type::Kind::Cursor &&
                            node.member == "idx"
                        ) {
                            return Type::named("uint");
                        }

                        if (object.kind == Type::Kind::Named) {
                            const auto structure = structures.find(object.name);
                            if (structure != structures.end()) {
                                for (const Variable& field : structure->second->fields) {
                                    if (field.name == node.member)
                                        return clone_type(field.type);
                                }
                                error(
                                    "type `" + object.name +
                                    "` has no member `" + node.member + "`",
                                    position
                                );
                            }
                        }
                        return unknown_type();
                    } else if constexpr (std::is_same_v<T, MakeExpr>) {
                        check_type(node.type, position);
                        for (NodeId arg : node.args)
                            infer(arg);
                        const auto structure = structures.find(node.type.name);
                        if (
                            structure != structures.end() &&
                            structure->second->fields.size() != node.args.size()
                        ) {
                            error(
                                "`make " + node.type.name + "` expects " +
                                std::to_string(structure->second->fields.size()) +
                                " field value(s), but got " +
                                std::to_string(node.args.size()),
                                position
                            );
                        }
                        return clone_type(node.type);
                    } else if constexpr (std::is_same_v<T, ArrayLiteralExpr>) {
                        check_type(node.element_type, position);
                        for (NodeId element : node.elements) {
                            Type actual = infer(element);
                            if (!compatible(node.element_type, actual))
                                error(
                                    "array literal element has an incompatible type",
                                    expr_position(element)
                                );
                        }
                        return Type::array(
                            clone_type(node.element_type),
                            node.elements.size()
                        );
                    } else if constexpr (std::is_same_v<T, CastExpr>) {
                        check_type(node.type, position);
                        infer(node.expression);
                        return clone_type(node.type);
                    } else if constexpr (std::is_same_v<T, InfoExpr>) {
                        check_type(node.type, position);
                        return Type::named("uint");
                    }

                    return unknown_type();
                },
                expression
            );
        }

    private:
        void collect_declarations() {
            for (const Decl& declaration : program.declarations) {
                std::visit(
                    [this](const auto& node) {
                        using T = std::decay_t<decltype(node)>;
                        if constexpr (std::is_same_v<T, FunctionDecl>) {
                            auto [it, inserted] =
                                functions.emplace(node.name, &node);
                            if (!inserted) {
                                const FunctionDecl& previous = *it->second;
                                const bool incompatible_signature =
                                    previous.parameters.size() != node.parameters.size() ||
                                    previous.variadic != node.variadic ||
                                    !compatible(previous.return_type, node.return_type) ||
                                    !std::equal(
                                        previous.parameters.begin(),
                                        previous.parameters.end(),
                                        node.parameters.begin(),
                                        node.parameters.end(),
                                        [this](const Variable& a, const Variable& b) {
                                            return compatible(a.type, b.type);
                                        }
                                    );
                                if (incompatible_signature) {
                                    error(
                                        "conflicting declarations of function `" +
                                        node.name + "`",
                                        node.position
                                    );
                                } else if (previous.has_body && node.has_body) {
                                    error(
                                        "function `" + node.name +
                                        "` has more than one definition",
                                        node.position
                                    );
                                } else if (node.has_body) {
                                    it->second = &node;
                                }
                            }
                        } else if constexpr (std::is_same_v<T, StructDecl>) {
                            structures.emplace(node.name, &node);
                        } else if constexpr (std::is_same_v<T, TypedefDecl>) {
                            aliases.emplace(node.name, &node);
                        } else if constexpr (std::is_same_v<T, ExternTypeDecl>) {
                            const auto [existing, inserted] =
                                external_types.emplace(node.name, node.cpp_type);
                            if (
                                !inserted &&
                                existing->second != node.cpp_type
                            ) {
                                error(
                                    "conflicting `extern_type` declarations for `" +
                                    node.name + "`",
                                    node.position
                                );
                            }
                        } else if constexpr (std::is_same_v<T, EnumDecl>) {
                            for (const tc::String& value : node.values)
                                enum_values.insert(value);
                        } else if constexpr (std::is_same_v<T, Cpp>) {
                            static const std::regex function_declaration(
                                R"((?:extern\s+"C"\s+)?(?:[A-Za-z_][A-Za-z0-9_:<>*&\s]*\s+)([A-Za-z_][A-Za-z0-9_]*)\s*\([^;{}]*\)\s*(?:;|\{))"
                            );
                            static const std::regex embedded_array_declaration(
                                R"(static\s+constexpr\s+hc::array\s*<\s*hc::ubyte\s*,\s*([0-9]+)\s*>\s+([A-Za-z_][A-Za-z0-9_]*)\s*=)"
                            );
                            for (
                                std::sregex_iterator it(
                                    node.code.begin(),
                                    node.code.end(),
                                    function_declaration
                                ), end;
                                it != end;
                                ++it
                            ) {
                                cpp_functions.insert((*it)[1].str());
                            }
                            for (
                                std::sregex_iterator it(
                                    node.code.begin(),
                                    node.code.end(),
                                    embedded_array_declaration
                                ), end;
                                it != end;
                                ++it
                            ) {
                                global_variables.emplace(
                                    (*it)[2].str(),
                                    Type::constant(
                                        Type::array(
                                            Type::named("ubyte"),
                                            static_cast<size_t>(std::stoull((*it)[1].str()))
                                        )
                                    )
                                );
                            }
                        }
                    },
                    declaration
                );
            }
        }

        void check_declarations() {
            for (const Decl& declaration : program.declarations) {
                std::visit(
                    [this](const auto& node) {
                        using T = std::decay_t<decltype(node)>;
                        if constexpr (std::is_same_v<T, FunctionDecl>) {
                            check_type(node.return_type, node.position);
                            for (const Variable& parameter : node.parameters)
                                check_type(parameter.type, node.position);
                            if (node.has_body && functions[node.name] == &node)
                                check_function(node);
                        } else if constexpr (std::is_same_v<T, StructDecl>) {
                            for (const Variable& field : node.fields)
                                check_type(field.type, node.position);
                        } else if constexpr (std::is_same_v<T, TypedefDecl>) {
                            check_type(node.type, node.position);
                        }
                    },
                    declaration
                );
            }
        }

        void check_function(const FunctionDecl& function) {
            current_function = &function;
            loop_depth = 0;
            scopes.clear();
            push_scope();

            for (const Variable& parameter : function.parameters)
                declare_variable(parameter.name, parameter.type, function.position);

            if (function.body < program.statements.size()) {
                const auto* body =
                    std::get_if<BlockStmt>(&program.stmt(function.body));
                if (body != nullptr) {
                    for (NodeId statement : body->statements)
                        check_statement(statement);
                } else {
                    check_statement(function.body);
                }
            }

            if (
                function.return_type.name != "void" &&
                !statement_returns(function.body)
            ) {
                error(
                    "not all paths in function `" + function.name +
                    "` return a value",
                    function.position
                );
            }

            pop_scope();
            current_function = nullptr;
        }

        bool statement_returns(NodeId id) const {
            if (id >= program.statements.size())
                return false;

            return std::visit(
                [this](const auto& node) {
                    using T = std::decay_t<decltype(node)>;
                    if constexpr (std::is_same_v<T, ReturnStmt>) {
                        return true;
                    } else if constexpr (std::is_same_v<T, BlockStmt>) {
                        for (NodeId child : node.statements) {
                            if (statement_returns(child))
                                return true;
                        }
                        return false;
                    } else if constexpr (std::is_same_v<T, IfStmt>) {
                        return node.has_else &&
                            statement_returns(node.then_branch) &&
                            statement_returns(node.else_branch);
                    }
                    return false;
                },
                program.stmt(id)
            );
        }

        void check_statement(NodeId id) {
            if (id >= program.statements.size())
                return;

            const StmtNode& statement = program.stmt(id);
            const size_t position = stmt_position(id);

            std::visit(
                [this, id, position](const auto& node) {
                    using T = std::decay_t<decltype(node)>;

                    if constexpr (std::is_same_v<T, BlockStmt>) {
                        push_scope();
                        for (NodeId child : node.statements)
                            check_statement(child);
                        pop_scope();
                    } else if constexpr (std::is_same_v<T, VariableDeclStmt>) {
                        check_type(node.type, position);
                        if (node.has_initializer) {
                            Type initializer = infer(node.initializer);
                            if (!compatible(node.type, initializer))
                                error(
                                    "initializer for `" + node.name +
                                    "` has an incompatible type",
                                    expr_position(node.initializer)
                                );
                        }
                        declare_variable(node.name, node.type, position);
                    } else if constexpr (std::is_same_v<T, ExprStmt>) {
                        infer(node.expression);
                    } else if constexpr (std::is_same_v<T, ReturnStmt>) {
                        if (current_function == nullptr)
                            return;
                        if (!node.has_value) {
                            if (current_function->return_type.name != "void")
                                error("non-void function must return a value", position);
                            return;
                        }
                        Type value = infer(node.value);
                        if (
                            current_function->return_type.name == "void" ||
                            !compatible(current_function->return_type, value)
                        ) {
                            error(
                                "returned value has an incompatible type",
                                expr_position(node.value)
                            );
                        }
                    } else if constexpr (
                        std::is_same_v<T, BreakStmt> ||
                        std::is_same_v<T, ContinueStmt>
                    ) {
                        if (loop_depth == 0)
                            error(
                                std::is_same_v<T, BreakStmt>
                                    ? "`break` is only valid inside a loop"
                                    : "`continue` is only valid inside a loop",
                                position
                            );
                    } else if constexpr (std::is_same_v<T, IfStmt>) {
                        check_condition(node.condition);
                        check_statement(node.then_branch);
                        if (node.has_else)
                            check_statement(node.else_branch);
                    } else if constexpr (std::is_same_v<T, WhileStmt>) {
                        check_condition(node.condition);
                        ++loop_depth;
                        check_statement(node.body);
                        --loop_depth;
                    } else if constexpr (std::is_same_v<T, DoStmt>) {
                        ++loop_depth;
                        check_statement(node.body);
                        --loop_depth;
                        check_condition(node.condition);
                    } else if constexpr (std::is_same_v<T, ForStmt>) {
                        push_scope();
                        if (node.has_initialization)
                            check_statement(node.initialization);
                        if (node.has_condition)
                            check_condition(node.condition);
                        if (node.has_increment)
                            infer(node.increment);
                        ++loop_depth;
                        check_statement(node.body);
                        --loop_depth;
                        pop_scope();
                    } else if constexpr (std::is_same_v<T, DeferStmt>) {
                        check_statement(node.body);
                    } else if constexpr (std::is_same_v<T, IterStmt>) {
                        Type iterable = without_constant(infer(node.iterable));
                        if (
                            iterable.subtype &&
                            (
                                iterable.kind == Type::Kind::Array ||
                                iterable.kind == Type::Kind::Slice ||
                                iterable.kind == Type::Kind::Cursor
                            )
                        ) {
                            const auto* cursor =
                                std::get_if<VariableDeclStmt>(
                                    &program.stmt(node.cursor_variable)
                                );
                            if (
                                cursor != nullptr &&
                                cursor->type.kind == Type::Kind::Cursor &&
                                cursor->type.subtype &&
                                !compatible(*cursor->type.subtype, *iterable.subtype)
                            ) {
                                error(
                                    "iter cursor type is incompatible with iterable element type",
                                    position
                                );
                            }
                        }
                        push_scope();
                        check_statement(node.cursor_variable);
                        ++loop_depth;
                        check_statement(node.body);
                        --loop_depth;
                        pop_scope();
                    } else if constexpr (std::is_same_v<T, SendStmt>) {
                        const auto fn = functions.find(node.message_function.name);
                        for (size_t i = 0; i < node.args.size(); ++i) {
                            Type actual = infer(node.args[i]);
                            if (
                                fn != functions.end() &&
                                i < fn->second->parameters.size() &&
                                !compatible(
                                    fn->second->parameters[i].type,
                                    actual
                                )
                            ) {
                                error(
                                    "argument " + std::to_string(i + 1) +
                                    " of message function `" +
                                    node.message_function.name +
                                    "` has an incompatible type",
                                    expr_position(node.args[i])
                                );
                            }
                        }
                        if (fn == functions.end()) {
                            if (
                                cpp_functions.find(
                                    node.message_function.name
                                ) == cpp_functions.end()
                            )
                                error(
                                    "unknown message function `" +
                                    node.message_function.name + "`",
                                    position
                                );
                        } else if (
                            node.args.size() != fn->second->parameters.size() &&
                            !fn->second->variadic
                        ) {
                            error(
                                "message function `" + node.message_function.name +
                                "` receives the wrong number of arguments",
                                position
                            );
                        }
                        if (node.result) {
                            Type result_type =
                                fn == functions.end()
                                    ? unknown_type()
                                    : clone_type(fn->second->return_type);
                            declare_variable(
                                node.result->name,
                                result_type,
                                position
                            );
                        }
                    }
                },
                statement
            );
        }
    };

}

#endif
