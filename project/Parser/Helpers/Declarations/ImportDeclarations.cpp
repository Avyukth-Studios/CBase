#include "../../../Include/includes.h"
static Helper help;

void ImportDeclaration::ParseImportDeclaration(int& i,const std::string& input) {
    (void)input;
    ImportDeclarationNode = ASTnode::MakeNode(ASTnode::IMPORT, "");
    Statement = ImportStmt();
    if (i < 0 || static_cast<size_t>(i) >= Lexer::tokens.size() ||
        Lexer::tokens[static_cast<size_t>(i)].Value != "import") {
        std::cerr << "Syntax Error: expected 'import'\n";
        return;
    }
    ++i;
    if (i < 0 || static_cast<size_t>(i) >= Lexer::tokens.size() ||
        (Lexer::tokens[static_cast<size_t>(i)].TokenType != Lexer::STRING &&
         Lexer::tokens[static_cast<size_t>(i)].TokenType != Lexer::IDENTIFIER)) {
        std::cerr << "Syntax Error: expected library name after 'import'\n";
        return;
    }

    Statement.module = Lexer::tokens[static_cast<size_t>(i)].Value;
    Statement.alias = Statement.module;
    ++i;
    if (i < 0 || static_cast<size_t>(i) >= Lexer::tokens.size()) {
        std::cerr << "Syntax Error: missing ';' after import declaration\n";
        return;
    }
    if (Lexer::tokens[static_cast<size_t>(i)].Value == "as") {
        ++i;
        if (i < 0 || static_cast<size_t>(i) >= Lexer::tokens.size() ||
            Lexer::tokens[static_cast<size_t>(i)].TokenType != Lexer::IDENTIFIER) {
            std::cerr << "Syntax Error: expected alias after 'as'\n";
            return;
        }
        Statement.alias = Lexer::tokens[static_cast<size_t>(i)].Value;
        ++i;
    }
    if (i < 0 || static_cast<size_t>(i) >= Lexer::tokens.size() ||
        Lexer::tokens[static_cast<size_t>(i)].Value != ";") {
        std::cerr << "Syntax Error: missing ';' after import declaration\n";
        return;
    }
    ImportDeclarationNode.Children.push_back(
        ASTnode::MakeNode(ASTnode::STRING, Statement.module));
    ImportDeclarationNode.Children.push_back(
        ASTnode::MakeNode(ASTnode::IDENTIFIER, Statement.alias));
    ++i;
}
