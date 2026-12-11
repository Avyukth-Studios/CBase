#include "../../Include/includes.h"

void Parser::parser(int& i) {
    if (i < 0 || static_cast<size_t>(i) >= Lexer::tokens.size())
    {
        std::cerr << "Syntax Error: unexpected end of input\n";
        return;
    }

    const int previousIndex = i;
    const std::string currentValue = Lexer::tokens[static_cast<size_t>(i)].Value;

    if (currentValue == "var")
    {
        VariableDeclaration declaration;
        declaration.ParseVarDecl(i);
        if (declaration.VariableDeclarationNode.Children.size() >= 3)
        {
            Program.Children.push_back(declaration.VariableDeclarationNode);
        }
    }
    else if (currentValue == "import")
    {
        ImportDeclaration declaration;
        declaration.ParseImportDeclaration(i, "");
        if (!declaration.ImportDeclarationNode.Children.empty())
        {
            ImportAliases[declaration.Statement.alias] = declaration.Statement.module;
            Program.Children.push_back(declaration.ImportDeclarationNode);
        }
    }
    else if (currentValue == "fn")
    {
        FunctionDeclaration declaration;
        declaration.ParseFunctionDeclaration(i);
        if (declaration.FunctionDeclarationNode.Children.size() >= 3)
        {
            FunctionAliases[declaration.FunctionAlias.Value] =
                std::make_pair(declaration.FunctionName.Value,
                               declaration.Arguments.Children.size());
            Program.Children.push_back(declaration.FunctionDeclarationNode);
        }
    }
    else if (currentValue == "class")
    {
        ClassDeclaration declaration;
        declaration.ParseClassDeclaration(i);
        if (declaration.ClassNode.Children.size() == 3)
        {
            Program.Children.push_back(declaration.ClassNode);
        }
    }
    else if (currentValue == "enum")
    {
        Enum declaration;
        declaration.ParseEnumDeclaration(i);
        if (!declaration.EnumNode.Children.empty())
        {
            Program.Children.push_back(declaration.EnumNode);
        }
    }
    else if (currentValue == "struct")
    {
        Struct declaration;
        declaration.ParseStructDeclaration(i);
        if (declaration.StructNode.Children.size() == 2)
        {
            Program.Children.push_back(declaration.StructNode);
        }
    }
    else if (Lexer::tokens[static_cast<size_t>(i)].TokenType == Lexer::IDENTIFIER &&
             static_cast<size_t>(i) + 1 < Lexer::tokens.size() &&
             (Lexer::tokens[static_cast<size_t>(i) + 1].TokenType == Lexer::IDENTIFIER ||
              Lexer::tokens[static_cast<size_t>(i) + 1].Value == "<"))
    {
        ClassDeclaration declaration;
        ASTnode::Node instance = ASTnode::MakeNode(ASTnode::CLASS_INSTANCE, "");
        if (declaration.ParseClassInstance(i, instance))
        {
            Program.Children.push_back(instance);
        }
        else
        {
            std::cerr << "Syntax Error: invalid class instance declaration\n";
        }
    }
    else if (currentValue == "if")
    {
        ControlFlowStatement declaration;
        declaration.ParseIfStatement(i);
        if (!declaration.ControlFlowStatementNode.Value.empty())
        {
            Program.Children.push_back(declaration.ControlFlowStatementNode);
        }
    }
    else if (currentValue == "else")
    {
        ControlFlowStatement declaration;
        if (static_cast<size_t>(i) + 1 < Lexer::tokens.size() &&
            Lexer::tokens[static_cast<size_t>(i) + 1].Value == "if")
        {
            ++i;
            declaration.ParseIfStatement(i);
            if (!declaration.ControlFlowStatementNode.Value.empty())
            {
                declaration.ControlFlowStatementNode.Value = "else if";
            }
        }
        else
        {
            declaration.ParseElseStatement(i);
        }
        if (!declaration.ControlFlowStatementNode.Value.empty())
        {
            Program.Children.push_back(declaration.ControlFlowStatementNode);
        }
    }
    else if (currentValue == "while")
    {
        IterationStatement declaration;
        int loopIndex = 0;
        declaration.ParseWhileStatement(i, loopIndex);
        if (!declaration.WhileStatementNode.Value.empty())
        {
            Program.Children.push_back(declaration.WhileStatementNode);
        }
    }
    else if (currentValue == "for")
    {
        IterationStatement declaration;
        declaration.ParseForCondition(i, "");
        if (!declaration.ForStatementNode.Value.empty())
        {
            Program.Children.push_back(declaration.ForStatementNode);
        }
    }
    else if (currentValue == "return")
    {
        JumpBasedStatements declaration;
        declaration.ParseReturnStatement(i);
        if (declaration.ReturnStatementNode.Value == "return")
        {
            Program.Children.push_back(declaration.ReturnStatementNode);
        }
    }
    else if (currentValue == "break")
    {
        JumpBasedStatements declaration;
        declaration.ParseBreakStatement(i);
        if (declaration.BreakStatementNode.Value == "break")
        {
            Program.Children.push_back(declaration.BreakStatementNode);
        }
    }
    else if (currentValue == "continue")
    {
        JumpBasedStatements declaration;
        declaration.ParseContinueStatement(i);
        if (declaration.ContinueStatementNode.Value == "continue")
        {
            Program.Children.push_back(declaration.ContinueStatementNode);
        }
    }
    else if ((Lexer::tokens[static_cast<size_t>(i)].TokenType == Lexer::IDENTIFIER ||
              (Lexer::tokens[static_cast<size_t>(i)].TokenType == Lexer::STRING &&
               Lexer::tokens[static_cast<size_t>(i)].Value == "string")) &&
             static_cast<size_t>(i) + 1 < Lexer::tokens.size() &&
             (Lexer::tokens[static_cast<size_t>(i) + 1].Value == "(" ||
              Lexer::tokens[static_cast<size_t>(i) + 1].Value == "." ||
              Lexer::tokens[static_cast<size_t>(i) + 1].Value == "=" ||
              Lexer::tokens[static_cast<size_t>(i) + 1].Value == "+=" ||
              Lexer::tokens[static_cast<size_t>(i) + 1].Value == "-=" ||
              Lexer::tokens[static_cast<size_t>(i) + 1].Value == "*=" ||
              Lexer::tokens[static_cast<size_t>(i) + 1].Value == "/=" ||
              Lexer::tokens[static_cast<size_t>(i) + 1].Value == "%=" ||
              Lexer::tokens[static_cast<size_t>(i) + 1].Value == "++" ||
              Lexer::tokens[static_cast<size_t>(i) + 1].Value == "--"))
    {
        Helper expressionParser;
        ASTnode::Node statement = expressionParser.parseExpression(i);
        if ((statement.Type != ASTnode::DATA_TYPES ||
             !statement.Value.empty() || !statement.Children.empty()) &&
            static_cast<size_t>(i) < Lexer::tokens.size() &&
            Lexer::tokens[static_cast<size_t>(i)].Value == ";")
        {
            ++i;
            Program.Children.push_back(statement);
        }
        else
        {
            std::cerr << "Syntax Error: invalid expression statement\n";
        }
    }
    else if (Lexer::tokens[static_cast<size_t>(i)].TokenType == Lexer::IDENTIFIER &&
             static_cast<size_t>(i) + 1 < Lexer::tokens.size() &&
             Lexer::tokens[static_cast<size_t>(i) + 1].Value == ";")
    {
        CallExpr call;
        call.alias = currentValue;
        const auto function = FunctionAliases.find(call.alias);
        if (function == FunctionAliases.end())
        {
            std::cerr << "Unknown function alias: " << call.alias << '\n';
        }
        else if (function->second.second != 0)
        {
            std::cerr << "Wrong argument count for " << call.alias
                      << ": expected " << function->second.second << ", got 0\n";
        }
        else
        {
            call.symbol = function->second.first;
            Program.Children.push_back(
                ASTnode::MakeNode(ASTnode::FUNCTION_CALL, call.symbol));
        }
        i += 2;
    }
    else
    {
        std::cerr << "Syntax Error: unexpected token '" << currentValue << "'\n";
    }

    if (i <= previousIndex)
    {
        ++i;
    }
}