#include "../../../Include/includes.h"
static Helper help;
static VariableDeclaration vd;
static IterationStatement is;
void IterationStatement::ParseWhileStatement(int &i, int &b)
{
    WhileStatementNode = ASTnode::MakeNode(ASTnode::WHILE_STATEMENT, "");
    if(i < 0 || static_cast<size_t>(i) >= Lexer::tokens.size()) {
        std::cerr << "Syntax Error: unexpected end of input in while statement\n";
        return;
    }
    
    if (Lexer::tokens[static_cast<size_t> (i)].Value != "while")
    {
        std::cerr << "Syntax Error: expected 'while'\n";
        return;
    }
    ++i;
    if (!help.Universal(i, {true, true, true, "("}))
    {
        std::cerr << "Syntax Error: missing '(' after 'while'\n";
        return;
    }
    ASTnode::Node condition = help.parseCondition(i);
    if ((condition.Value.empty() && condition.Children.empty()) ||
        !help.Universal(i, {true, true, true, "["}))
    {
        std::cerr << "Syntax Error: expected while condition or missing '['\n";
        return;
    }
    WhileStatementNode.Children.push_back(condition);
    WhileStatementNode.Children.push_back(help.parseBlock(i));
    WhileStatementNode.Value = "while";
}

void IterationStatement::ParseForCondition(int &i, std::string input)
{
    (void)input;
    ForStatementNode = ASTnode::MakeNode(ASTnode::FOR_STATEMENT, "");
    increment = ASTnode::MakeNode(ASTnode::OPERATOR, "++");

    if (i < 0 || static_cast<size_t>(i) >= Lexer::tokens.size()) {
        std::cerr << "Syntax Error: unexpected end of input in for statement\n";
        return;
    }

    if (!help.FindKeywords(i, "for")) {
        std::cerr << "Syntax Error: expected 'for'\n";
        return;
    }
    if (i < 0 || static_cast<size_t>(i) >= Lexer::tokens.size()) {
        std::cerr << "Syntax Error: unexpected end of input after 'for'\n";
        return;
    }

    if (!help.FindKeywords(i, "(")) {
        std::cerr << "Syntax Error: missing '(' after 'for'\n";
        return;
    }
    if (i < 0 || static_cast<size_t>(i) >= Lexer::tokens.size()) {
        std::cerr << "Syntax Error: unexpected end of input in for initialization\n";
        return;
    }

    VariableDeclaration declaration;
    declaration.ParseVarDecl(i);
    if (declaration.VariableDeclarationNode.Children.size() != 3) {
        std::cerr << "Syntax Error: expected variable declaration in for loop\n";
        return;
    }
    ForStatementNode.Children.push_back(declaration.VariableDeclarationNode);

    ASTnode::Node condition = help.parseCondition(i);
    if (condition.Value.empty() && condition.Children.empty()) {
        std::cerr << "Syntax Error: expected for-loop condition\n";
        return;
    }
    ForStatementNode.Children.push_back(condition);

    if (i < 0 || static_cast<size_t>(i) >= Lexer::tokens.size() ||
        !help.FindKeywords(i, ";")) {
        std::cerr << "Syntax Error: expected ';' after for-loop condition\n";
        return;
    }

    if (i < 0 || static_cast<size_t>(i) >= Lexer::tokens.size() ||
        Lexer::tokens[static_cast<size_t>(i)].TokenType != Lexer::IDENTIFIER) {
        std::cerr << "Syntax Error: expected identifier in for-loop increment\n";
        return;
    }
    increment.Children.push_back(
        ASTnode::MakeNode(ASTnode::IDENTIFIER, Lexer::tokens[static_cast<size_t>(i)].Value));
    ++i;
    if (i < 0 || static_cast<size_t>(i) >= Lexer::tokens.size()) {
        std::cerr << "Syntax Error: unexpected end of input in for-loop increment\n";
        return;
    }
    if (!help.FindKeywords(i, "++")) {
        std::cerr << "Syntax Error: expected '++' in for-loop increment\n";
        return;
    }
    ForStatementNode.Children.push_back(increment);

    if (i < 0 || static_cast<size_t>(i) >= Lexer::tokens.size() ||
        !help.FindKeywords(i, ")")) {
        std::cerr << "Syntax Error: missing ')' after for-loop increment\n";
        return;
    }
    if (!help.Universal(i, {true, true, true, "["})) {
        std::cerr << "Syntax Error: missing '[' after for loop header\n";
        return;
    }
    ForStatementNode.Children.push_back(help.parseBlock(i));
    ForStatementNode.Value = "for";
}
