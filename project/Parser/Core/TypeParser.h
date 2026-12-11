#pragma once

#include "../../AST/ASTnode.h"
#include "../../Lexer/Core/lexer.h"

#include <cstddef>
#include <string>

namespace CBaseParser
{
inline bool ParseType(int& index, ASTnode::Node& type, bool allowAuto = false,
                      bool allowVoid = false)
{
    if (index < 0 || static_cast<std::size_t>(index) >= Lexer::tokens.size())
    {
        return false;
    }

    const Lexer::Tokens token = Lexer::tokens[static_cast<std::size_t>(index)];
    std::string name;
    switch (token.TokenType)
    {
    case Lexer::INT: name = "int"; break;
    case Lexer::DOUBLE: name = "double"; break;
    case Lexer::BOOL: name = "bool"; break;
    case Lexer::CHAR: name = "char"; break;
    case Lexer::STRING: name = "string"; break;
    case Lexer::AUTO:
        if (!allowAuto)
        {
            return false;
        }
        name = "auto";
        break;
    case Lexer::VOID:
        if (!allowVoid)
        {
            return false;
        }
        name = "void";
        break;
    case Lexer::IDENTIFIER: name = token.Value; break;
    default: return false;
    }
    ++index;

    if (index < 0 || static_cast<std::size_t>(index) >= Lexer::tokens.size() ||
        Lexer::tokens[static_cast<std::size_t>(index)].Value != "<")
    {
        type = ASTnode::MakeNode(ASTnode::TYPE, name);
        type.SourceFile = token.SourceFile;
        type.Line = token.Line;
        type.Column = token.Column;
        return true;
    }

    if (token.TokenType != Lexer::IDENTIFIER)
    {
        return false;
    }
    ++index;
    ASTnode::Node argument = ASTnode::MakeNode(ASTnode::TYPE, "");
    if (!ParseType(index, argument, false, false) ||
        index < 0 || static_cast<std::size_t>(index) >= Lexer::tokens.size() ||
        Lexer::tokens[static_cast<std::size_t>(index)].Value != ">")
    {
        return false;
    }
    ++index;
    type = ASTnode::MakeNode(ASTnode::TYPE, name + '<' + argument.Value + '>');
    type.SourceFile = token.SourceFile;
    type.Line = token.Line;
    type.Column = token.Column;
    return true;
}
}
