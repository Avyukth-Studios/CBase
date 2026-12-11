#include "../../../Include/includes.h"

void JumpBasedStatements::ParseBreakStatement(int &i) {
    BreakStatementNode = ASTnode::MakeNode(ASTnode::BREAK_STATEMENT, "");
    if (i < 0 || static_cast<size_t>(i) >= Lexer::tokens.size() ||
        Lexer::tokens[static_cast<size_t> (i)].Value != "break") {
        std::cerr << "Syntax Error: expected 'break'\n";
        return;
    }
    ++i;

    if (i < 0 || static_cast<size_t>(i) >= Lexer::tokens.size() ||
        Lexer::tokens[static_cast<size_t> (i)].Value != ";") {
        std::cerr << "Syntax Error: missing ';' after 'break'\n";
        return;
    }
    ++i;
    BreakStatementNode.Value = "break";
}

void JumpBasedStatements::ParseReturnStatement(int &i) {
    ReturnStatementNode = ASTnode::MakeNode(ASTnode::RETURN_STATEMENT, "");
    if (i < 0 || static_cast<size_t>(i) >= Lexer::tokens.size() ||
        Lexer::tokens[static_cast<size_t> (i)].Value != "return") {
        std::cerr << "Syntax Error: expected 'return'\n";
        return;
    }

    ++i;
    if (i < 0 || static_cast<size_t>(i) >= Lexer::tokens.size()) {
        std::cerr << "Syntax Error: expected expression or ';' after 'return'\n";
        return;
    }

    const Lexer::Token returnTokenType = Lexer::tokens[static_cast<size_t>(i)].TokenType;
    const bool isValid = returnTokenType == Lexer::STRING ||
                         returnTokenType == Lexer::BOOL ||
                         returnTokenType == Lexer::CHAR ||
                         returnTokenType == Lexer::INT ||
                         returnTokenType == Lexer::DOUBLE ||
                         returnTokenType == Lexer::IDENTIFIER;
    if (Lexer::tokens[static_cast<size_t> (i)].Value == ";") {
        ++i;
        ReturnStatementNode.Value = "return";
        return;
    }
    const int expressionStart = i;
    Helper expressionParser;
    ASTnode::Node expression = expressionParser.parseExpression(i);
    if (i > expressionStart &&
        (expression.Type != ASTnode::DATA_TYPES ||
         !expression.Value.empty() || !expression.Children.empty()))
    {
        if (i >= 0 && static_cast<size_t>(i) < Lexer::tokens.size() &&
            Lexer::tokens[static_cast<size_t>(i)].Value == ";")
        {
            ++i;
            ReturnStatementNode.Value = "return";
            ReturnStatementNode.Children.push_back(expression);
            return;
        }
        std::cerr << "Syntax Error: missing ';' after return expression\n";
        return;
    }
    i = expressionStart;

    if (!isValid) {
        std::cerr << "Syntax Error: expected return expression\n";
        return;
    }
    const std::string returnValue = Lexer::tokens[static_cast<size_t> (i)].Value;
    ++i;

    if (i < 0 || static_cast<size_t>(i) >= Lexer::tokens.size() ||
        Lexer::tokens[static_cast<size_t> (i)].Value != ";") {
        std::cerr << "Syntax Error: missing ';' after return expression\n";
        return;
    }
    ++i;
    ReturnStatementNode.Value = "return";
    ASTnode::Node returnNode = ASTnode::MakeNode(ASTnode::DATA_TYPES, returnValue);
    switch (returnTokenType)
    {
    case Lexer::STRING: returnNode = ASTnode::MakeNode(ASTnode::STRING, returnValue); break;
    case Lexer::INT: returnNode = ASTnode::MakeNode(ASTnode::INT, returnValue); break;
    case Lexer::DOUBLE: returnNode = ASTnode::MakeNode(ASTnode::DOUBLE, returnValue); break;
    case Lexer::BOOL: returnNode = ASTnode::MakeNode(ASTnode::BOOL, returnValue); break;
    case Lexer::CHAR: returnNode = ASTnode::MakeNode(ASTnode::CHAR, returnValue); break;
    case Lexer::IDENTIFIER: returnNode = ASTnode::MakeNode(ASTnode::IDENTIFIER, returnValue); break;
    default: break;
    }
    ReturnStatementNode.Children.push_back(returnNode);
}

void JumpBasedStatements::ParseContinueStatement(int &i) {
    ContinueStatementNode = ASTnode::MakeNode(ASTnode::CONTINUE_STATEMENT, "");
    if (i < 0 || static_cast<size_t>(i) >= Lexer::tokens.size() ||
        Lexer::tokens[static_cast<size_t> (i)].Value != "continue") {
        std::cerr << "Syntax Error: expected 'continue'\n";
        return;
    }
    ++i;

    if (i < 0 || static_cast<size_t>(i) >= Lexer::tokens.size() ||
        Lexer::tokens[static_cast<size_t> (i)].Value != ";") {
        std::cerr << "Syntax Error: missing ';' after 'continue'\n";
        return;
    }
    ++i;
    ContinueStatementNode.Value = "continue";
}
