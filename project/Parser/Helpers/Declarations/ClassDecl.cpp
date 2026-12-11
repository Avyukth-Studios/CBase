#include "../../../Include/includes.h"
#include "../../Core/TypeParser.h"

namespace
{
bool IsToken(int index, const std::string& value)
{
    return index >= 0 && static_cast<std::size_t>(index) < Lexer::tokens.size() &&
           Lexer::tokens[static_cast<std::size_t>(index)].Value == value;
}
}

void ClassDeclaration::ParseClassDeclaration(int& i)
{
    ClassNode = ASTnode::MakeNode(ASTnode::CLASS_DECL, "");
    if (!IsToken(i, "class"))
    {
        std::cerr << "Syntax Error: expected 'class'\n";
        return;
    }

    ++i;
    if (i < 0 || static_cast<std::size_t>(i) >= Lexer::tokens.size() ||
        Lexer::tokens[static_cast<std::size_t>(i)].TokenType != Lexer::IDENTIFIER)
    {
        std::cerr << "Syntax Error: expected class name\n";
        return;
    }
    const Lexer::Tokens nameToken = Lexer::tokens[static_cast<std::size_t>(i)];
    ClassName = nameToken.Value;
    ASTnode::Node name = ASTnode::MakeNode(ASTnode::CLASS_NAME, ClassName);
    name.SourceFile = nameToken.SourceFile;
    name.Line = nameToken.Line;
    name.Column = nameToken.Column;
    ++i;

    ASTnode::Node templateParameters =
        ASTnode::MakeNode(ASTnode::CLASS_TEMPLATE_PARAMS, "");
    if (IsToken(i, "<"))
    {
        ++i;
        if (i < 0 || static_cast<std::size_t>(i) >= Lexer::tokens.size() ||
            Lexer::tokens[static_cast<std::size_t>(i)].TokenType != Lexer::IDENTIFIER)
        {
            std::cerr << "Syntax Error: expected one class template type parameter\n";
            return;
        }
        templateParameters.Children.push_back(ASTnode::MakeNode(
            ASTnode::TYPE, Lexer::tokens[static_cast<std::size_t>(i)].Value));
        ++i;
        if (!IsToken(i, ">"))
        {
            std::cerr << "Syntax Error: expected '>' after class template parameter\n";
            return;
        }
        ++i;
    }

    if (!IsToken(i, "["))
    {
        std::cerr << "Syntax Error: expected '[' after class declaration\n";
        return;
    }
    ++i;

    ASTnode::Node body = ASTnode::MakeNode(ASTnode::CLASS_BODY, "");
    ASTnode::Node defaultAccess = ASTnode::MakeNode(ASTnode::CLASS_ACCESS, "private");
    body.Children.push_back(defaultAccess);
    std::size_t activeSection = 0;
    while (i >= 0 && static_cast<std::size_t>(i) < Lexer::tokens.size())
    {
        if (IsToken(i, "]"))
        {
            ++i;
            ClassNode.Children.push_back(name);
            ClassNode.Children.push_back(templateParameters);
            ClassNode.Children.push_back(body);
            return;
        }

        if (IsToken(i, "public") || IsToken(i, "private"))
        {
            const std::string access = Lexer::tokens[static_cast<std::size_t>(i)].Value;
            ++i;
            if (!IsToken(i, ":"))
            {
                std::cerr << "Syntax Error: expected ':' after access modifier\n";
                return;
            }
            ++i;
            body.Children.push_back(ASTnode::MakeNode(ASTnode::CLASS_ACCESS, access));
            activeSection = body.Children.size() - 1;
            continue;
        }

        const int previousIndex = i;
        if (IsToken(i, "fn"))
        {
            FunctionDeclaration method;
            method.ParseFunctionDeclaration(i, true, ClassName);
            if (method.FunctionDeclarationNode.Children.size() < 3)
            {
                std::cerr << "Syntax Error: invalid class method\n";
                return;
            }
            body.Children[activeSection].Children.push_back(method.FunctionDeclarationNode);
        }
        else
        {
            ParseClassField(i);
            if (FieldNode.Children.empty())
            {
                return;
            }
            body.Children[activeSection].Children.push_back(FieldNode);
        }

        if (i <= previousIndex)
        {
            std::cerr << "Syntax Error: class parser did not advance\n";
            return;
        }
    }

    std::cerr << "Syntax Error: missing ']' after class body\n";
}

void ClassDeclaration::ParseClassField(int& i)
{
    FieldNode = ASTnode::MakeNode(ASTnode::CLASS_FIELD, "");
    if (IsToken(i, "var"))
    {
        ++i;
    }

    ASTnode::Node type = ASTnode::MakeNode(ASTnode::TYPE, "");
    if (!CBaseParser::ParseType(i, type, false, false))
    {
        std::cerr << "Syntax Error: expected field type\n";
        return;
    }
    if (i < 0 || static_cast<std::size_t>(i) >= Lexer::tokens.size() ||
        Lexer::tokens[static_cast<std::size_t>(i)].TokenType != Lexer::IDENTIFIER)
    {
        std::cerr << "Syntax Error: expected field name\n";
        return;
    }

    FieldNode.Value = Lexer::tokens[static_cast<std::size_t>(i)].Value;
    FieldNode.Children.push_back(type);
    ++i;
    if (!IsToken(i, ";"))
    {
        std::cerr << "Syntax Error: expected ';' after class field\n";
        FieldNode.Children.clear();
        return;
    }
    ++i;
}

bool ClassDeclaration::ParseClassInstance(int& i, ASTnode::Node& instance)
{
    if (i < 0 || static_cast<std::size_t>(i) >= Lexer::tokens.size() ||
        Lexer::tokens[static_cast<std::size_t>(i)].TokenType != Lexer::IDENTIFIER)
    {
        return false;
    }

    ASTnode::Node type = ASTnode::MakeNode(ASTnode::TYPE, "");
    if (!CBaseParser::ParseType(i, type, false, false) ||
        i < 0 || static_cast<std::size_t>(i) >= Lexer::tokens.size() ||
        Lexer::tokens[static_cast<std::size_t>(i)].TokenType != Lexer::IDENTIFIER)
    {
        return false;
    }

    const Lexer::Tokens variableToken = Lexer::tokens[static_cast<std::size_t>(i)];
    ASTnode::Node variable = ASTnode::MakeNode(ASTnode::IDENTIFIER, variableToken.Value);
    variable.SourceFile = variableToken.SourceFile;
    variable.Line = variableToken.Line;
    variable.Column = variableToken.Column;
    ++i;

    instance = ASTnode::MakeNode(ASTnode::CLASS_INSTANCE, "");
    instance.Children.push_back(type);
    instance.Children.push_back(variable);
    if (IsToken(i, "("))
    {
        ++i;
        if (!IsToken(i, ")"))
        {
            while (true)
            {
                Helper expressionParser;
                ASTnode::Node argument = expressionParser.parseExpression(i);
                if (argument.Type == ASTnode::DATA_TYPES &&
                    argument.Value.empty() && argument.Children.empty())
                {
                    std::cerr << "Syntax Error: invalid constructor argument\n";
                    return false;
                }
                instance.Children.push_back(argument);
                if (IsToken(i, ")"))
                {
                    break;
                }
                if (!IsToken(i, ","))
                {
                    std::cerr << "Syntax Error: expected ',' or ')' in constructor arguments\n";
                    return false;
                }
                ++i;
            }
        }
        if (!IsToken(i, ")"))
        {
            std::cerr << "Syntax Error: expected ')' after constructor arguments\n";
            return false;
        }
        ++i;
    }
    if (!IsToken(i, ";"))
    {
        std::cerr << "Syntax Error: expected ';' after class instance\n";
        return false;
    }
    ++i;
    return true;
}
