#include "../../../Include/includes.h"

static Helper help;
void ControlFlowStatement::ParseIfStatement(int &i)
{
    ControlFlowStatementNode = ASTnode::MakeNode(ASTnode::IF_STATEMENT, "");
    if (help.FindKeywords(i, "if"))
    {
        if (!help.Universal(i, {true, true, true, "("}))
        {
            std::cerr << "Syntax Error: missing '(' after 'if'\n";
            return;
        }
        ASTnode::Node condition = help.parseCondition(i);
        if (condition.Value.empty() && condition.Children.empty())
        {
            std::cerr << "Syntax Error: expected expression\n";
            return;
        }
        ControlFlowStatementNode.Value = "if";
        ControlFlowStatementNode.Children.push_back(condition);
        ControlFlowStatementNode.Children.push_back(help.parseBlock(i));
    }
}

void ControlFlowStatement::ParseElseStatement(int &i)
{
    ControlFlowStatementNode = ASTnode::MakeNode(ASTnode::IF_STATEMENT, "");
    if (help.FindKeywords(i, "else"))
    {
        ControlFlowStatementNode.Value = "else";
        ControlFlowStatementNode.Children.push_back(help.parseBlock(i));
    }
}

void ControlFlowStatement::ParseElseIfStatement(int &i)
{
    ControlFlowStatementNode = ASTnode::MakeNode(ASTnode::IF_STATEMENT, "");
    if (help.FindKeywords(i, "else if"))
    {
        if (!help.Universal(i, {true, true, true, "("}))
        {
            std::cerr << "Syntax Error: missing '(' after 'else if'\n";
            return;
        }
        ASTnode::Node condition = help.parseCondition(i);
        if (condition.Value.empty() && condition.Children.empty())
        {
            std::cerr << "Syntax Error: expected expression\n";
            return;
        }
        ControlFlowStatementNode.Value = "else if";
        ControlFlowStatementNode.Children.push_back(condition);
        ControlFlowStatementNode.Children.push_back(help.parseBlock(i));
    }
}