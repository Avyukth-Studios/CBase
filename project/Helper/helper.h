#pragma once

#include "../AST/ASTnode.h"
#include "../Lexer/Core/lexer.h"

class Helper
{
  public:
    struct options {
        bool inrange_i = false;
        bool inrange_i_tokens = false;
        bool Value_ = false;
        std::string Value;
    };
    bool Universal(int& i, options opt);
    bool FindKeywords(int &i, std::string expected);
    bool FindType(int &i, Lexer::Token expected);
    bool find(int &i);
    ASTnode::Node parseBlock(int &i);
    ASTnode::Node parseExpression(int& i, int minPrecedence = 0);
    ASTnode::Node parsePrimary(int& i);
    ASTnode::Node parseCondition(int &i);
    ASTnode::Node ConditionNode = ASTnode::MakeNode(ASTnode::DATA_TYPES, "");
    ASTnode::Node Left = ASTnode::MakeNode(ASTnode::DATA_TYPES, "");
    ASTnode::Node Operator = ASTnode::MakeNode(ASTnode::DATA_TYPES, "");
    ASTnode::Node Right = ASTnode::MakeNode(ASTnode::DATA_TYPES, "");
    ASTnode::Node LogicGates = ASTnode::MakeNode(ASTnode::DATA_TYPES, "");
};
