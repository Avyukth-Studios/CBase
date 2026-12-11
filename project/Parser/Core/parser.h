#include "../../Lexer/Core/lexer.h"
#include <cstddef>
#include <string>
#include <unordered_map>
#include <utility>
#pragma once

struct ImportStmt
{
    std::string module;
    std::string alias;
};

struct CallExpr
{
    std::string alias;
    std::string symbol;
};

class Parser {
    public:
        void parser(int& i);
        ASTnode::Node Program = ASTnode::MakeNode(ASTnode::PROGRAM, "");
        std::unordered_map<std::string, std::string> ImportAliases;
        std::unordered_map<std::string, std::pair<std::string, std::size_t>> FunctionAliases;
};

class ClassDeclaration
{
  public:
    void ParseClassDeclaration(int& i);
    void ParseClassField(int& i);
    bool ParseClassInstance(int& i, ASTnode::Node& instance);
    ASTnode::Node ClassNode = ASTnode::MakeNode(ASTnode::CLASS_DECL, "");
    ASTnode::Node FieldNode = ASTnode::MakeNode(ASTnode::CLASS_FIELD, "");
    std::string ClassName;
};

class ControlFlowStatement
{
  public:
    void ParseIfStatement(int &i);
    void ParseElseStatement(int &i);
    void ParseElseIfStatement(int &i);
    ASTnode::Node ControlFlowStatementNode = ASTnode::MakeNode(ASTnode::IF_STATEMENT, "");
};

class IterationStatement
{
  public:
    void ParseWhileStatement(int &i, int &b);
    void ParseForStatement(int &i, std::string input);
    void ParseForCondition(int &i, std::string input);
    ASTnode::Node WhileStatementNode = ASTnode::MakeNode(ASTnode::WHILE_STATEMENT, "");
    ASTnode::Node ForStatementNode = ASTnode::MakeNode(ASTnode::FOR_STATEMENT, "");
    ASTnode::Node increment = ASTnode::MakeNode(ASTnode::OPERATOR, "++");
    
};

class JumpBasedStatements
{

  public:
    void ParseBreakStatement(int &i);
    void ParseReturnStatement(int &i);
    void ParseContinueStatement(int &i);
    ASTnode::Node BreakStatementNode = ASTnode::MakeNode(ASTnode::BREAK_STATEMENT, "");
    ASTnode::Node ReturnStatementNode = ASTnode::MakeNode(ASTnode::RETURN_STATEMENT, "");
    ASTnode::Node ContinueStatementNode = ASTnode::MakeNode(ASTnode::CONTINUE_STATEMENT, "");
};

class VariableDeclaration
{

  public:
    void ParseVarDecl(int &i);
    void ParseIdentifier(int &i);
    void ParseDataType(int& i);
    void ParseValue(int& i);
    void FunctionAndVariableValue(int& i);
    ASTnode::Node VariableDeclarationNode = ASTnode::MakeNode(ASTnode::VARIABLE_DECL, "");
    ASTnode::Node Identifier = ASTnode::MakeNode(ASTnode::DATA_TYPES, "");
    ASTnode::Node DataType = ASTnode::MakeNode(ASTnode::DATA_TYPES, "");
    ASTnode::Node Value = ASTnode::MakeNode(ASTnode::DATA_TYPES, "");
};



class ImportDeclaration {
    public:
        void ParseImportDeclaration(int& i, const std::string& input);
        ASTnode::Node ImportDeclarationNode = ASTnode::MakeNode(ASTnode::IMPORT, "");
        ImportStmt Statement;
};

class FunctionDeclaration {
    public:
        void ParseFunctionDeclaration(int& i, bool allowTypedArguments = false,
                                      const std::string& owningClass = "");
        bool ParseFunctionBody(int& i);
        bool ParseArguments(int& i, bool allowTypedArguments = false);
        void ParseVariableDeclFunc(int& i, bool allowTypedArguments = false);
        ASTnode::Node FunctionDeclarationNode = ASTnode::MakeNode(ASTnode::FUNCTION_DECL, "");
        ASTnode::Node FunctionName = ASTnode::MakeNode(ASTnode::FUNCTION_NAME, "");
        ASTnode::Node FunctionAlias = ASTnode::MakeNode(ASTnode::FUNCTION_ALIAS, "");
        ASTnode::Node ReturnType = ASTnode::MakeNode(ASTnode::TYPE, "");
        ASTnode::Node Arguments = ASTnode::MakeNode(ASTnode::FUNCTION_ARGS, "");
        ASTnode::Node FunctionBody = ASTnode::MakeNode(ASTnode::FUNCTION_BODY, "");
        ASTnode::Node VariableDeclFunc = ASTnode::MakeNode(ASTnode::DATA_TYPES, "");
};
class Enum {
    public:
        void ParseEnumDeclaration(int& i);
        void ParseEnumBody(int& i);
        ASTnode::Node EnumName = ASTnode::MakeNode(ASTnode::ENUM_NAME, "");
        ASTnode::Node EnumBodyNames = ASTnode::MakeNode(ASTnode::ENUM_VALUE, "");
        ASTnode::Node EnumNode = ASTnode::MakeNode(ASTnode::ENUM_DECL, "");
};
class Struct {
    public:
        void ParseStructDeclaration(int& i);
        bool ParseStructBody(int& i);
        void ParseVariableDeclStruct(int& i);
        ASTnode::Node StructName = ASTnode::MakeNode(ASTnode::STRUCT_NAME, "");
        ASTnode::Node StructBody = ASTnode::MakeNode(ASTnode::STRUCT_BODY, "");
        ASTnode::Node StructNode = ASTnode::MakeNode(ASTnode::STRUCT_DECL, "");
        ASTnode::Node VariableDeclStruct = ASTnode::MakeNode(ASTnode::DATA_TYPES, "");
};
