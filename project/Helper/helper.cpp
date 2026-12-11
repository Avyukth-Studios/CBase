#include "helper.h"
#include "../Lexer/Core/lexer.h"
#include "../Parser/Core/parser.h"
#include <iostream>
#include <string>
#include <vector>
static Helper help {};
bool Helper::FindType(int &i, Lexer::Token type)
{
    if (!Universal(i, {true, true})) {
        return false;
    }

    if (Lexer::tokens[static_cast<size_t> (i)].TokenType != type)
    {
        return false;
    }
    ++i;
    return true;
}

bool Helper::FindKeywords(int &i, std::string expected)
{
    if (!Universal(i, {true, true, true, expected})) {
        return false;
    }
    ++i;
    return true;
}

bool Helper::Universal(int& i, options opt) {
    if (opt.inrange_i && i < 0) {
        return false;
    }

    if ((opt.inrange_i_tokens || opt.Value_) &&
        (i < 0 || static_cast<size_t>(i) >= Lexer::tokens.size())) {
        return false;
    }

    if (opt.Value_) {
        if (Lexer::tokens[static_cast<size_t> (i)].Value != opt.Value) {
            return false;
        }
    }

    return opt.inrange_i || opt.inrange_i_tokens || opt.Value_;
}

namespace
{
int ExpressionPrecedence(const std::string& op)
{
    if (op == "=" || op == "+=" || op == "-=" || op == "*=" || op == "/=" || op == "%=")
    {
        return 1;
    }
    if (op == "||") return 2;
    if (op == "&&") return 3;
    if (op == "==" || op == "!=") return 4;
    if (op == "<" || op == ">" || op == "<=" || op == ">=") return 5;
    if (op == "+" || op == "-") return 6;
    if (op == "*" || op == "/" || op == "%") return 7;
    return -1;
}

bool IsAssignmentOperator(const std::string& op)
{
    return op == "=" || op == "+=" || op == "-=" || op == "*=" ||
           op == "/=" || op == "%=";
}

bool IsInvalidExpression(const ASTnode::Node& node)
{
    return node.Type == ASTnode::DATA_TYPES && node.Value.empty() && node.Children.empty();
}

bool IsQualifiedNameToken(const Lexer::Tokens& token)
{
    return token.TokenType == Lexer::IDENTIFIER ||
           (token.Value == "string" && token.TokenType == Lexer::STRING) ||
           (token.Value == "int" && token.TokenType == Lexer::INT);
}
}

ASTnode::Node Helper::parsePrimary(int& i)
{
    ASTnode::Node invalid = ASTnode::MakeNode(ASTnode::DATA_TYPES, "");
    if (!Universal(i, {true, true}))
    {
        return invalid;
    }

    const Lexer::Tokens token = Lexer::tokens[static_cast<size_t>(i)];
    if (token.Value == "(")
    {
        ++i;
        ASTnode::Node expression = parseExpression(i);
        if (IsInvalidExpression(expression))
        {
            return invalid;
        }
        if (!Universal(i, {true, true, true, ")"}))
        {
            return invalid;
        }
        ++i;
        return expression;
    }

    if (token.Value == "!" || token.Value == "-" || token.Value == "+")
    {
        ++i;
        ASTnode::Node operand = parsePrimary(i);
        if (IsInvalidExpression(operand))
        {
            return invalid;
        }
        ASTnode::Node expression = ASTnode::MakeNode(ASTnode::OPERATOR, token.Value);
        expression.SourceFile = token.SourceFile;
        expression.Line = token.Line;
        expression.Column = token.Column;
        expression.Children.push_back(operand);
        return expression;
    }

    if (IsQualifiedNameToken(token))
    {
        ++i;
        ASTnode::Node expression = ASTnode::MakeNode(ASTnode::IDENTIFIER, token.Value);
        expression.SourceFile = token.SourceFile;
        expression.Line = token.Line;
        expression.Column = token.Column;
        if (Universal(i, {true, true, true, "("}))
        {
            ++i;
            ASTnode::Node call = ASTnode::MakeNode(ASTnode::FUNCTION_CALL, token.Value);
            call.SourceFile = token.SourceFile;
            call.Line = token.Line;
            call.Column = token.Column;
            if (!Universal(i, {true, true, true, ")"}))
            {
                while (Universal(i, {true, true}))
                {
                    ASTnode::Node argument = parseExpression(i);
                    if (IsInvalidExpression(argument))
                    {
                        return invalid;
                    }
                    call.Children.push_back(argument);
                    if (Universal(i, {true, true, true, ")"}))
                    {
                        break;
                    }
                    if (!Universal(i, {true, true, true, ","}))
                    {
                        return invalid;
                    }
                    ++i;
                }
            }
            if (!Universal(i, {true, true, true, ")"}))
            {
                return invalid;
            }
            ++i;
            expression = call;
        }

        while (Universal(i, {true, true, true, "."}))
        {
            ++i;
            if (!Universal(i, {true, true}) ||
                !IsQualifiedNameToken(Lexer::tokens[static_cast<size_t>(i)]))
            {
                return invalid;
            }

            const Lexer::Tokens memberToken = Lexer::tokens[static_cast<std::size_t>(i)];
            ++i;
            if (Universal(i, {true, true, true, "("}))
            {
                ++i;
                ASTnode::Node call = ASTnode::MakeNode(ASTnode::MEMBER_CALL, memberToken.Value);
                call.SourceFile = memberToken.SourceFile;
                call.Line = memberToken.Line;
                call.Column = memberToken.Column;
                call.Children.push_back(expression);
                if (!Universal(i, {true, true, true, ")"}))
                {
                    while (Universal(i, {true, true}))
                    {
                        ASTnode::Node argument = parseExpression(i);
                        if (IsInvalidExpression(argument))
                        {
                            return invalid;
                        }
                        call.Children.push_back(argument);
                        if (Universal(i, {true, true, true, ")"}))
                        {
                            break;
                        }
                        if (!Universal(i, {true, true, true, ","}))
                        {
                            return invalid;
                        }
                        ++i;
                    }
                }
                if (!Universal(i, {true, true, true, ")"}))
                {
                    return invalid;
                }
                ++i;
                expression = call;
            }
            else
            {
                ASTnode::Node access =
                    ASTnode::MakeNode(ASTnode::MEMBER_ACCESS, memberToken.Value);
                access.SourceFile = memberToken.SourceFile;
                access.Line = memberToken.Line;
                access.Column = memberToken.Column;
                access.Children.push_back(expression);
                expression = access;
            }
        }

        return expression;
    }

    ASTnode::Node_Properties literalType;
    switch (token.TokenType)
    {
    case Lexer::INT: literalType = ASTnode::INT; break;
    case Lexer::DOUBLE: literalType = ASTnode::DOUBLE; break;
    case Lexer::STRING: literalType = ASTnode::STRING; break;
    case Lexer::CHAR: literalType = ASTnode::CHAR; break;
    case Lexer::BOOL: literalType = ASTnode::BOOL; break;
    default: return invalid;
    }
    ++i;
    ASTnode::Node expression = ASTnode::MakeNode(literalType, token.Value);
    expression.SourceFile = token.SourceFile;
    expression.Line = token.Line;
    expression.Column = token.Column;
    return expression;
}

ASTnode::Node Helper::parseExpression(int& i, int minPrecedence)
{
    ASTnode::Node left = parsePrimary(i);
    if (IsInvalidExpression(left))
    {
        return left;
    }

    while (Universal(i, {true, true}))
    {
        const std::string op = Lexer::tokens[static_cast<size_t>(i)].Value;
        if (op == "++" || op == "--")
        {
            const Lexer::Tokens operatorToken = Lexer::tokens[static_cast<size_t>(i)];
            ++i;
            ASTnode::Node increment = ASTnode::MakeNode(ASTnode::OPERATOR, op);
            increment.SourceFile = operatorToken.SourceFile;
            increment.Line = operatorToken.Line;
            increment.Column = operatorToken.Column;
            increment.Children.push_back(left);
            left = increment;
            continue;
        }
        const int precedence = ExpressionPrecedence(op);
        if (precedence < minPrecedence)
        {
            break;
        }

        const Lexer::Tokens operatorToken = Lexer::tokens[static_cast<size_t>(i)];
        ++i;
        const int nextPrecedence = IsAssignmentOperator(op) ? precedence : precedence + 1;
        ASTnode::Node right = parseExpression(i, nextPrecedence);
        if (IsInvalidExpression(right))
        {
            return ASTnode::MakeNode(ASTnode::DATA_TYPES, "");
        }

        ASTnode::Node expression =
            ASTnode::MakeNode(op == "&&" || op == "||" ? ASTnode::ANDOR : ASTnode::OPERATOR, op);
        expression.SourceFile = operatorToken.SourceFile;
        expression.Line = operatorToken.Line;
        expression.Column = operatorToken.Column;
        expression.Children.push_back(left);
        expression.Children.push_back(right);
        left = expression;
    }
    return left;
}

ASTnode::Node Helper::parseCondition(int &i)
{
    const bool hasParentheses = Universal(i, {true, true, true, "("});
    if (hasParentheses)
    {
        ++i;
    }

    ASTnode::Node condition = parseExpression(i);
    if (IsInvalidExpression(condition))
    {
        return ASTnode::MakeNode(ASTnode::DATA_TYPES, "");
    }
    if (hasParentheses)
    {
        if (!Universal(i, {true, true, true, ")"}))
        {
            return ASTnode::MakeNode(ASTnode::DATA_TYPES, "");
        }
        ++i;
    }
    return condition;
}

ASTnode::Node Helper::parseBlock(int &i)
{
    ASTnode::Node block = ASTnode::MakeNode(ASTnode::FUNCTION_BODY, "");
    if (!Universal(i, {true, true, true, "["})) {
        return block;
    }

    ++i;
    Parser parser;
    while (Universal(i, {true, true}))
    {
        if (Universal(i, {true, true, true, "]"})) {
            ++i;
            block.Children = parser.Program.Children;
            return block;
        }
        const int previousIndex = i;
        parser.parser(i);
        if (i <= previousIndex) {
            ++i;
        }
    }
    return block;
}
