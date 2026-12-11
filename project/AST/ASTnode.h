#pragma once

#include <cstddef>
#include <string>
#include <vector>

class ASTnode
{
  public:
    enum Node_Properties
    {
    IDENTIFIER,

    DATA_TYPES,

    STRING,
    INT,
    CHAR,
    BOOL,
    AUTO,
    DOUBLE,

    IMPORT,

    OPERATOR,
    ANDOR,

    PROGRAM,

    STRUCT_DECL,
    STRUCT_NAME,
    STRUCT_BODY,

    CLASS_DECL,
    CLASS_NAME,
    CLASS_TEMPLATE_PARAMS,
    CLASS_BODY,
    CLASS_ACCESS,
    CLASS_FIELD,
    CLASS_INSTANCE,

    ENUM_DECL,
    ENUM_NAME,
    ENUM_VALUE,

    FUNCTION_DECL,
    FUNCTION_NAME,
    FUNCTION_ALIAS,
    FUNCTION_ARGS,
    FUNCTION_BODY,
    FUNCTION_CALL,
    MEMBER_ACCESS,
    MEMBER_CALL,

    VARIABLE_DECL,

    IF_STATEMENT,
    FOR_STATEMENT,
    WHILE_STATEMENT,

    RETURN_STATEMENT,
    BREAK_STATEMENT,
    CONTINUE_STATEMENT,

    MATCH_STATEMENT,
    TYPE,
    };
    struct Node
    {
        Node_Properties Type;
        std::string Value;
        std::vector<Node> Children;
        std::string SourceFile;
        std::size_t Line = 0;
        std::size_t Column = 0;
    };

    static ASTnode::Node MakeNode(ASTnode::Node_Properties type, const std::string& value);
};
