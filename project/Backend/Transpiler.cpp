#include "Transpiler.h"
#include "SemanticAnalyzer.h"

#include <cctype>
#include <cstdlib>
#include <sstream>
#include <stdexcept>
#include <string>
#include <unordered_map>
#include <unordered_set>
#include <vector>

namespace
{
using Node = ASTnode::Node;
using NodeType = ASTnode::Node_Properties;

std::string Indent(std::size_t depth)
{
    return std::string(depth * 4, ' ');
}

std::string EscapeString(const std::string& value, char quote)
{
    std::string escaped;
    for (char character : value)
    {
        switch (character)
        {
        case '\\':
            escaped += "\\\\";
            break;
        case '\n':
            escaped += "\\n";
            break;
        case '\r':
            escaped += "\\r";
            break;
        case '\t':
            escaped += "\\t";
            break;
        case '\0':
            escaped += "\\000";
            break;
        default:
            if (character == quote)
            {
                escaped += '\\';
            }
            escaped += character;
            break;
        }
    }
    return escaped;
}

bool IsIdentifier(const std::string& value)
{
    if (value.empty() ||
        !(std::isalpha(static_cast<unsigned char>(value[0])) || value[0] == '_'))
    {
        return false;
    }

    for (char character : value)
    {
        if (!(std::isalnum(static_cast<unsigned char>(character)) || character == '_'))
        {
            return false;
        }
    }
    return true;
}

bool IsIntegerLiteral(const std::string& value)
{
    if (value.empty())
    {
        return false;
    }

    char* end = nullptr;
    std::strtoll(value.c_str(), &end, 10);
    return end != value.c_str() && *end == '\0';
}

bool IsFloatingLiteral(const std::string& value)
{
    if (value.empty())
    {
        return false;
    }

    char* end = nullptr;
    std::strtod(value.c_str(), &end);
    return end != value.c_str() && *end == '\0' &&
           value.find_first_of(".eE") != std::string::npos;
}

class Generator
{
  public:
    explicit Generator(const Node& program) : program_(program)
    {
    }

    std::string Generate()
    {
        if (program_.Type != NodeType::PROGRAM)
        {
            throw std::invalid_argument("Transpiler expected a PROGRAM root node");
        }
        CBaseBackend::SemanticAnalyzer().Validate(program_);
        BuildFunctionAliases();
        BuildLibraryAliases();
        CollectIdentifierNames(program_);

        output_ << "#include \"CBaseRuntime.h\"\n"
                   "#include <string>\n\n";

        EmitTypeDeclarations();
        EmitFunctionPrototypes();
        EmitGlobalVariables();

        const std::vector<const Node*> topLevelStatements = FindTopLevelStatements();
        if (!topLevelStatements.empty())
        {
            output_ << "static void __cbase_top_level()\n{\n";
            EmitStatements(topLevelStatements, 1, false);
            output_ << "}\n\n";
        }

        for (const Node& child : program_.Children)
        {
            if (child.Type == NodeType::FUNCTION_DECL)
            {
                EmitFunctionDefinition(child);
            }
        }

        if (!topLevelStatements.empty() && !HasMainFunction())
        {
            output_ << "int main()\n{\n"
                       "    __cbase_top_level();\n"
                       "    return 0;\n"
                       "}\n";
        }

        return output_.str();
    }

  private:
    const Node& program_;
    mutable std::ostringstream output_;
    std::unordered_map<std::string, std::string> functionAliases_;
    std::unordered_map<std::string, std::string> libraryAliases_;
    std::unordered_set<std::string> identifierNames_;

    static std::string CheckedIdentifier(const std::string& name, const char* role)
    {
        if (!IsIdentifier(name))
        {
            throw std::runtime_error(std::string("Invalid C++ ") + role + ": " + name);
        }
        return name;
    }

    static std::string CppType(const std::string& type)
    {
        if (type == "INT" || type == "int")
        {
            return "int";
        }
        if (type == "DOUBLE" || type == "double")
        {
            return "double";
        }
        if (type == "BOOL" || type == "bool")
        {
            return "bool";
        }
        if (type == "CHAR" || type == "char")
        {
            return "char";
        }
        if (type == "STRING" || type == "string")
        {
            return "std::string";
        }
        if (type == "VOID" || type == "void")
        {
            return "void";
        }
        if (type == "AUTO" || type == "auto")
        {
            return "auto";
        }
        const std::size_t templateStart = type.find('<');
        if (templateStart != std::string::npos && type.back() == '>')
        {
            const std::string name = type.substr(0, templateStart);
            const std::string argument =
                type.substr(templateStart + 1, type.size() - templateStart - 2);
            if (argument.empty() || argument.find(',') != std::string::npos)
            {
                throw std::runtime_error("Only single-parameter template types are supported: " +
                                         type);
            }
            return CppType(name) + '<' + CppType(argument) + '>';
        }
        if (IsIdentifier(type))
        {
            return type;
        }
        throw std::runtime_error("Unsupported CBase type: " + type);
    }

    static const Node* FindChild(const Node& node, NodeType type)
    {
        for (const Node& child : node.Children)
        {
            if (child.Type == type)
            {
                return &child;
            }
        }
        return nullptr;
    }

    static const Node& RequireChild(const Node& node, NodeType type, const char* role)
    {
        const Node* child = FindChild(node, type);
        if (child == nullptr)
        {
            throw std::runtime_error(std::string("Malformed AST: missing ") + role);
        }
        return *child;
    }

    void BuildFunctionAliases()
    {
        for (const Node& child : program_.Children)
        {
            if (child.Type != NodeType::FUNCTION_DECL)
            {
                continue;
            }
            const Node* functionName = FindChild(child, NodeType::FUNCTION_NAME);
            const Node* functionAlias = FindChild(child, NodeType::FUNCTION_ALIAS);
            if (functionName != nullptr && functionAlias != nullptr &&
                functionAlias->Value != functionName->Value)
            {
                functionAliases_[CheckedIdentifier(functionAlias->Value, "function alias")] =
                    CheckedIdentifier(functionName->Value, "function name");
            }
        }
    }

    void BuildLibraryAliases()
    {
        static const std::unordered_set<std::string> libraries{
            "string", "vector", "map", "fs", "io", "input", "path", "time", "random", "math"};
        for (const Node& child : program_.Children)
        {
            if (child.Type != NodeType::IMPORT)
            {
                continue;
            }
            if (child.Children.size() != 2 ||
                child.Children[0].Type != NodeType::STRING ||
                child.Children[1].Type != NodeType::IDENTIFIER)
            {
                throw std::runtime_error("Malformed AST: invalid library import");
            }
            const std::string& module = child.Children[0].Value;
            const std::string& alias = child.Children[1].Value;
            if (libraries.find(module) == libraries.end())
            {
                throw std::runtime_error("Unknown CBase library: " + module);
            }
            const auto imported = libraryAliases_.emplace(alias, module);
            if (!imported.second && imported.first->second != module)
            {
                throw std::runtime_error("CBase library alias is already used: " + alias);
            }
        }
    }

    std::string LibraryFunctionName(const std::string& name) const
    {
        const std::size_t separator = name.find('.');
        if (separator == std::string::npos ||
            name.find('.', separator + 1) != std::string::npos)
        {
            throw std::runtime_error("Invalid qualified library function: " + name);
        }
        const std::string alias = name.substr(0, separator);
        const std::string function = name.substr(separator + 1);
        const auto library = libraryAliases_.find(alias);
        if (library == libraryAliases_.end())
        {
            throw std::runtime_error("CBase library is not imported: " + alias);
        }
        if (!IsIdentifier(function))
        {
            throw std::runtime_error("Invalid CBase library function: " + function);
        }
        if (library->second == "random" && function == "int")
        {
            return "cbase::random::integer";
        }
        if (library->second == "random" && function == "float")
        {
            return "cbase::random::floating";
        }
        return "cbase::" + library->second + "::" + function;
    }

    void CollectIdentifierNames(const Node& node)
    {
        if (IsIdentifier(node.Value))
        {
            identifierNames_.insert(node.Value);
        }
        for (const Node& child : node.Children)
        {
            CollectIdentifierNames(child);
        }
    }

    std::string AutoParameterTypeName(std::size_t index) const
    {
        std::string name = "CBaseAutoParameterType" + std::to_string(index);
        while (identifierNames_.find(name) != identifierNames_.end())
        {
            name += '_';
        }
        return name;
    }

    static std::string FunctionReturnType(const Node& function, bool isMain)
    {
        if (isMain)
        {
            if (!RequireChild(function, NodeType::FUNCTION_ARGS, "function arguments")
                     .Children.empty())
            {
                throw std::runtime_error("C++ main cannot have CBase function arguments");
            }
            return "int";
        }

        const Node* returnType = FindChild(function, NodeType::TYPE);
        if (returnType == nullptr || returnType->Value.empty())
        {
            return "void";
        }
        if (returnType->Value == "AUTO" || returnType->Value == "auto")
        {
            throw std::runtime_error("auto function return types are not supported by this backend");
        }
        return CppType(returnType->Value);
    }

    std::string FunctionSignature(const Node& function, bool prototype) const
    {
        const Node& nameNode = RequireChild(function, NodeType::FUNCTION_NAME, "function name");
        const std::string name = CheckedIdentifier(nameNode.Value, "function name");
        const bool isMain = name == "main";
        const std::string returnType = FunctionReturnType(function, isMain);
        const Node& arguments = RequireChild(function, NodeType::FUNCTION_ARGS, "function arguments");

        std::vector<std::string> argumentTypes;
        std::vector<std::string> templateParameters;
        argumentTypes.reserve(arguments.Children.size());
        for (std::size_t index = 0; index < arguments.Children.size(); ++index)
        {
            const Node& argument = arguments.Children[index];
            if (argument.Type != NodeType::DATA_TYPES || argument.Children.empty())
            {
                throw std::runtime_error("Malformed AST: invalid function argument");
            }
            const std::string type = CppType(argument.Children.front().Value);
            if (type == "void")
            {
                throw std::runtime_error("void function arguments are not supported");
            }
            if (type == "auto")
            {
                const std::string templateParameter =
                    AutoParameterTypeName(templateParameters.size());
                templateParameters.push_back(templateParameter);
                argumentTypes.push_back(templateParameter);
            }
            else
            {
                argumentTypes.push_back(type);
            }
            CheckedIdentifier(argument.Value, "argument name");
        }

        std::ostringstream signature;
        if (!templateParameters.empty())
        {
            signature << "template <";
            for (std::size_t index = 0; index < templateParameters.size(); ++index)
            {
                if (index != 0)
                {
                    signature << ", ";
                }
                signature << "typename " << templateParameters[index];
            }
            signature << ">\n";
        }
        signature << returnType << ' ' << name << '(';
        for (std::size_t index = 0; index < arguments.Children.size(); ++index)
        {
            const Node& argument = arguments.Children[index];
            const std::string argumentName = CheckedIdentifier(argument.Value, "argument name");
            if (index != 0)
            {
                signature << ", ";
            }
            signature << argumentTypes[index] << ' ' << argumentName;
        }
        signature << ')';
        if (prototype)
        {
            signature << ';';
        }
        return signature.str();
    }

    void EmitTypeDeclarations()
    {
        for (const Node& child : program_.Children)
        {
            if (child.Type == NodeType::CLASS_DECL)
            {
                EmitClass(child);
            }
            else if (child.Type == NodeType::ENUM_DECL)
            {
                EmitEnum(child);
            }
            else if (child.Type == NodeType::STRUCT_DECL)
            {
                EmitStruct(child);
            }
        }
    }

    void EmitEnum(const Node& node) const
    {
        if (node.Children.empty() || node.Children.front().Type != NodeType::ENUM_NAME)
        {
            throw std::runtime_error("Malformed AST: enum declaration has no name");
        }
        output_ << "enum class "
                << CheckedIdentifier(node.Children.front().Value, "enum name") << " {";
        for (std::size_t index = 1; index < node.Children.size(); ++index)
        {
            if (node.Children[index].Type != NodeType::ENUM_VALUE)
            {
                throw std::runtime_error("Malformed AST: invalid enum member");
            }
            output_ << (index == 1 ? " " : ", ")
                    << CheckedIdentifier(node.Children[index].Value, "enum value");
        }
        if (node.Children.size() > 1)
        {
            output_ << ' ';
        }
        output_ << "};\n\n";
    }

    void EmitStruct(const Node& node) const
    {
        if (node.Children.size() != 2 || node.Children[0].Type != NodeType::STRUCT_NAME ||
            node.Children[1].Type != NodeType::STRUCT_BODY)
        {
            throw std::runtime_error("Malformed AST: invalid struct declaration");
        }
        output_ << "struct " << CheckedIdentifier(node.Children[0].Value, "struct name")
                << "\n{\n";
        for (const Node& member : node.Children[1].Children)
        {
            if (member.Type != NodeType::DATA_TYPES || member.Children.empty())
            {
                throw std::runtime_error(
                    "Struct member type is missing from the AST; the frontend currently discards it");
            }
            output_ << "    " << CppType(member.Children.front().Value) << ' '
                    << CheckedIdentifier(member.Value, "struct member") << ";\n";
        }
        output_ << "};\n\n";
    }

    void EmitClass(const Node& node) const
    {
        if (node.Children.size() != 3 || node.Children[0].Type != NodeType::CLASS_NAME ||
            node.Children[1].Type != NodeType::CLASS_TEMPLATE_PARAMS ||
            node.Children[2].Type != NodeType::CLASS_BODY)
        {
            throw std::runtime_error("Malformed AST: invalid class declaration");
        }

        const std::string className =
            CheckedIdentifier(node.Children[0].Value, "class name");
        const Node& parameters = node.Children[1];
        if (!parameters.Children.empty())
        {
            output_ << "template <";
            for (std::size_t index = 0; index < parameters.Children.size(); ++index)
            {
                if (index != 0)
                {
                    output_ << ", ";
                }
                output_ << "typename "
                        << CheckedIdentifier(parameters.Children[index].Value,
                                             "template parameter");
            }
            output_ << ">\n";
        }
        output_ << "class " << className << "\n{\n";
        for (const Node& section : node.Children[2].Children)
        {
            if (section.Type != NodeType::CLASS_ACCESS ||
                (section.Value != "public" && section.Value != "private"))
            {
                throw std::runtime_error("Malformed AST: invalid class access section");
            }
            output_ << "    " << section.Value << ":\n";
            for (const Node& member : section.Children)
            {
                if (member.Type == NodeType::CLASS_FIELD)
                {
                    if (member.Children.size() != 1 ||
                        member.Children.front().Type != NodeType::TYPE)
                    {
                        throw std::runtime_error("Malformed AST: invalid class field");
                    }
                    output_ << "        " << CppType(member.Children.front().Value) << ' '
                            << CheckedIdentifier(member.Value, "class field") << ";\n";
                }
                else if (member.Type == NodeType::FUNCTION_DECL)
                {
                    EmitClassMethod(member, className);
                }
                else
                {
                    throw std::runtime_error("Malformed AST: unsupported class member");
                }
            }
        }
        output_ << "};\n\n";
    }

    void EmitClassMethod(const Node& function, const std::string& className) const
    {
        const Node& name = RequireChild(function, NodeType::FUNCTION_NAME, "method name");
        const Node& arguments = RequireChild(function, NodeType::FUNCTION_ARGS, "method arguments");
        const Node& body = RequireChild(function, NodeType::FUNCTION_BODY, "method body");
        const Node* returnType = FindChild(function, NodeType::TYPE);
        const bool isConstructor = name.Value == className;
        const bool isDestructor = name.Value == '~' + className;

        std::vector<std::string> argumentTypes;
        std::vector<std::string> templateParameters;
        for (std::size_t index = 0; index < arguments.Children.size(); ++index)
        {
            const Node& argument = arguments.Children[index];
            if (argument.Type != NodeType::DATA_TYPES || argument.Children.empty())
            {
                throw std::runtime_error("Malformed AST: invalid method argument");
            }
            std::string type = CppType(argument.Children.front().Value);
            if (type == "auto")
            {
                const std::string parameter = AutoParameterTypeName(templateParameters.size());
                templateParameters.push_back(parameter);
                type = parameter;
            }
            if (type == "void")
            {
                throw std::runtime_error("void method arguments are not supported");
            }
            argumentTypes.push_back(type);
        }
        if (isDestructor && !arguments.Children.empty())
        {
            throw std::runtime_error("Destructors cannot take arguments");
        }
        if ((isConstructor || isDestructor) && returnType != nullptr)
        {
            throw std::runtime_error("Constructors and destructors cannot return a value");
        }

        output_ << "        ";
        if (!templateParameters.empty())
        {
            output_ << "template <";
            for (std::size_t index = 0; index < templateParameters.size(); ++index)
            {
                if (index != 0)
                {
                    output_ << ", ";
                }
                output_ << "typename " << templateParameters[index];
            }
            output_ << ">\n        ";
        }
        if (!isConstructor && !isDestructor)
        {
            output_ << (returnType == nullptr ? "void" : CppType(returnType->Value)) << ' ';
        }
        output_ << (isDestructor ? '~' + className
                                 : (isConstructor ? className
                                                  : CheckedIdentifier(name.Value, "method name")))
                << '(';
        for (std::size_t index = 0; index < arguments.Children.size(); ++index)
        {
            if (index != 0)
            {
                output_ << ", ";
            }
            output_ << argumentTypes[index] << ' '
                    << CheckedIdentifier(arguments.Children[index].Value, "argument name");
        }
        output_ << ")\n        {\n";
        EmitStatements(body.Children, 3, false);
        output_ << "        }\n";
    }

    void EmitClassInstance(const Node& node, std::size_t depth) const
    {
        if (node.Children.size() < 2 || node.Children[0].Type != NodeType::TYPE ||
            node.Children[1].Type != NodeType::IDENTIFIER)
        {
            throw std::runtime_error("Malformed AST: invalid class instance");
        }
        output_ << Indent(depth) << CppType(node.Children[0].Value) << ' '
                << CheckedIdentifier(node.Children[1].Value, "instance name");
        if (node.Children.size() == 2)
        {
            output_ << "{};\n";
            return;
        }
        output_ << '(';
        for (std::size_t index = 2; index < node.Children.size(); ++index)
        {
            if (index != 2)
            {
                output_ << ", ";
            }
            output_ << Expression(node.Children[index]);
        }
        output_ << ");\n";
    }

    void EmitFunctionPrototypes()
    {
        bool emitted = false;
        for (const Node& child : program_.Children)
        {
            if (child.Type == NodeType::FUNCTION_DECL)
            {
                output_ << FunctionSignature(child, true) << '\n';
                emitted = true;
            }
        }
        if (emitted)
        {
            output_ << '\n';
        }
    }

    void EmitGlobalVariables()
    {
        for (const Node& child : program_.Children)
        {
            if (child.Type == NodeType::VARIABLE_DECL)
            {
                output_ << EmitVariableDeclaration(child) << '\n';
            }
            else if (child.Type == NodeType::CLASS_INSTANCE)
            {
                EmitClassInstance(child, 0);
            }
        }
        output_ << '\n';
    }

    std::vector<const Node*> FindTopLevelStatements() const
    {
        std::vector<const Node*> statements;
        for (const Node& child : program_.Children)
        {
            switch (child.Type)
            {
            case NodeType::VARIABLE_DECL:
            case NodeType::FUNCTION_DECL:
            case NodeType::STRUCT_DECL:
            case NodeType::CLASS_DECL:
            case NodeType::ENUM_DECL:
            case NodeType::IMPORT:
            case NodeType::CLASS_INSTANCE:
                break;
            default:
                statements.push_back(&child);
                break;
            }
        }
        return statements;
    }

    bool HasMainFunction() const
    {
        for (const Node& child : program_.Children)
        {
            if (child.Type == NodeType::FUNCTION_DECL)
            {
                const Node* name = FindChild(child, NodeType::FUNCTION_NAME);
                if (name != nullptr && name->Value == "main")
                {
                    return true;
                }
            }
        }
        return false;
    }

    void EmitFunctionDefinition(const Node& function)
    {
        const Node& body = RequireChild(function, NodeType::FUNCTION_BODY, "function body");
        const Node& nameNode = RequireChild(function, NodeType::FUNCTION_NAME, "function name");
        const bool isMain = nameNode.Value == "main";
        output_ << FunctionSignature(function, false) << "\n{\n";
        if (isMain && !FindTopLevelStatements().empty())
        {
            output_ << "    __cbase_top_level();\n";
        }
        EmitStatements(body.Children, 1, isMain);
        output_ << "}\n\n";
    }

    std::string EmitVariableDeclaration(const Node& node) const
    {
        if (node.Children.size() != 3 || node.Children[0].Type != NodeType::TYPE ||
            node.Children[1].Type != NodeType::IDENTIFIER)
        {
            throw std::runtime_error("Malformed AST: invalid variable declaration");
        }
        const std::string type = CppType(node.Children[0].Value);
        const std::string name = CheckedIdentifier(node.Children[1].Value, "variable name");
        if (type == "void")
        {
            throw std::runtime_error("Variables cannot have type void");
        }
        return type + ' ' + name + " = " + Expression(node.Children[2]) + ';';
    }

    void EmitStatements(const std::vector<const Node*>& statements,
                        std::size_t depth,
                        bool isMain) const
    {
        for (std::size_t index = 0; index < statements.size(); ++index)
        {
            const Node& statement = *statements[index];
            if (statement.Type == NodeType::IF_STATEMENT &&
                (statement.Value == "else" || statement.Value == "else if"))
            {
                if (index == 0 || statements[index - 1]->Type != NodeType::IF_STATEMENT ||
                    (statements[index - 1]->Value != "if" &&
                     statements[index - 1]->Value != "else if"))
                {
                    throw std::runtime_error("An else statement must immediately follow an if");
                }
            }
            EmitStatement(statement, depth, isMain);
        }
    }

    void EmitStatements(const std::vector<Node>& statements,
                        std::size_t depth,
                        bool isMain) const
    {
        std::vector<const Node*> statementPointers;
        statementPointers.reserve(statements.size());
        for (const Node& statement : statements)
        {
            statementPointers.push_back(&statement);
        }
        EmitStatements(statementPointers, depth, isMain);
    }

    void EmitStatement(const Node& node, std::size_t depth, bool isMain) const
    {
        const std::string indent = Indent(depth);
        switch (node.Type)
        {
        case NodeType::VARIABLE_DECL:
            output_ << indent << EmitVariableDeclaration(node) << '\n';
            return;
        case NodeType::CLASS_INSTANCE:
            EmitClassInstance(node, depth);
            return;
        case NodeType::FUNCTION_CALL:
        case NodeType::MEMBER_CALL:
        case NodeType::MEMBER_ACCESS:
            output_ << indent << Expression(node) << ";\n";
            return;
        case NodeType::OPERATOR:
            if (node.Value == "=" || node.Value == "+=" || node.Value == "-=" ||
                node.Value == "*=" || node.Value == "/=" || node.Value == "%=")
            {
                output_ << indent << Expression(node) << ";\n";
                return;
            }
            throw std::runtime_error("Unsupported operator statement: " + node.Value);
        case NodeType::RETURN_STATEMENT:
            output_ << indent << "return";
            if (node.Children.empty())
            {
                output_ << (isMain ? " 0" : "") << ";\n";
            }
            else
            {
                output_ << ' ' << Expression(node.Children.front()) << ";\n";
            }
            return;
        case NodeType::BREAK_STATEMENT:
            output_ << indent << "break;\n";
            return;
        case NodeType::CONTINUE_STATEMENT:
            output_ << indent << "continue;\n";
            return;
        case NodeType::IF_STATEMENT:
            EmitIf(node, depth, isMain);
            return;
        case NodeType::WHILE_STATEMENT:
            EmitWhile(node, depth, isMain);
            return;
        case NodeType::FOR_STATEMENT:
            EmitFor(node, depth, isMain);
            return;
        case NodeType::ENUM_DECL:
            output_ << indent;
            EmitEnum(node);
            return;
        case NodeType::STRUCT_DECL:
            output_ << indent;
            EmitStruct(node);
            return;
        case NodeType::FUNCTION_BODY:
            output_ << indent << "{\n";
            EmitStatements(node.Children, depth + 1, isMain);
            output_ << indent << "}\n";
            return;
        case NodeType::IMPORT:
            return;
        default:
            throw std::runtime_error("Unsupported AST statement node type " +
                                     std::to_string(static_cast<int>(node.Type)));
        }
    }

    void EmitIf(const Node& node, std::size_t depth, bool isMain) const
    {
        const std::string indent = Indent(depth);
        if (node.Value == "else")
        {
            if (node.Children.size() != 1)
            {
                throw std::runtime_error("Malformed AST: else requires one body");
            }
            output_ << indent << "else ";
            EmitBlock(node.Children.front(), depth, isMain);
            return;
        }
        if (node.Value != "if" && node.Value != "else if")
        {
            throw std::runtime_error("Unsupported if statement kind: " + node.Value);
        }
        if (node.Children.size() != 2)
        {
            throw std::runtime_error("Malformed AST: if requires a condition and body");
        }
        output_ << indent << (node.Value == "else if" ? "else if (" : "if (")
                << Expression(node.Children[0]) << ") ";
        EmitBlock(node.Children[1], depth, isMain);
    }

    void EmitWhile(const Node& node, std::size_t depth, bool isMain) const
    {
        if (node.Children.size() != 2)
        {
            throw std::runtime_error("Malformed AST: while requires a condition and body");
        }
        output_ << Indent(depth) << "while (" << Expression(node.Children[0]) << ") ";
        EmitBlock(node.Children[1], depth, isMain);
    }

    void EmitFor(const Node& node, std::size_t depth, bool isMain) const
    {
        if (node.Children.size() != 4)
        {
            throw std::runtime_error("Malformed AST: for requires four children");
        }
        output_ << Indent(depth) << "for ("
                << VariableDeclarationWithoutSemicolon(node.Children[0]) << "; "
                << Expression(node.Children[1]) << "; "
                << Expression(node.Children[2]) << ") ";
        EmitBlock(node.Children[3], depth, isMain);
    }

    std::string VariableDeclarationWithoutSemicolon(const Node& node) const
    {
        std::string declaration = EmitVariableDeclaration(node);
        declaration.erase(declaration.size() - 1);
        return declaration;
    }

    void EmitBlock(const Node& node, std::size_t depth, bool isMain) const
    {
        if (node.Type != NodeType::FUNCTION_BODY)
        {
            throw std::runtime_error("Malformed AST: expected a block node");
        }
        output_ << "{\n";
        EmitStatements(node.Children, depth + 1, isMain);
        output_ << Indent(depth) << "}\n";
    }

    std::string Expression(const Node& node) const
    {
        switch (node.Type)
        {
        case NodeType::IDENTIFIER:
            return CheckedIdentifier(node.Value, "identifier");
        case NodeType::INT:
            if (!IsIntegerLiteral(node.Value))
            {
                throw std::runtime_error("Invalid integer literal: " + node.Value);
            }
            return node.Value;
        case NodeType::DOUBLE:
            if (!IsFloatingLiteral(node.Value))
            {
                throw std::runtime_error("Invalid floating-point literal: " + node.Value);
            }
            return node.Value;
        case NodeType::BOOL:
            if (node.Value != "true" && node.Value != "false")
            {
                throw std::runtime_error("Invalid boolean literal: " + node.Value);
            }
            return node.Value;
        case NodeType::STRING:
            return '"' + EscapeString(node.Value, '"') + '"';
        case NodeType::CHAR:
            if (node.Value.size() != 1)
            {
                throw std::runtime_error("Invalid character literal");
            }
            return '\'' + EscapeString(node.Value, '\'') + '\'';
        case NodeType::DATA_TYPES:
            if (node.Children.size() >= 3 &&
                (node.Children[1].Type == NodeType::OPERATOR ||
                 node.Children[1].Type == NodeType::ANDOR))
            {
                return '(' + Expression(node.Children[0]) + ' ' +
                       CheckedOperator(node.Children[1].Value) + ' ' +
                       Expression(node.Children[2]) + ')';
            }
            return UntypedValue(node.Value);
        case NodeType::OPERATOR:
            return OperatorExpression(node);
        case NodeType::FUNCTION_CALL:
        {
            std::string functionName;
            if (node.Value.find('.') != std::string::npos)
            {
                functionName = LibraryFunctionName(node.Value);
            }
            else
            {
                functionName = CheckedIdentifier(node.Value, "function name");
                const auto alias = functionAliases_.find(functionName);
                if (alias != functionAliases_.end())
                {
                    functionName = alias->second;
                }
            }
            std::ostringstream call;
            call << functionName << '(';
            for (std::size_t index = 0; index < node.Children.size(); ++index)
            {
                if (index != 0)
                {
                    call << ", ";
                }
                call << Expression(node.Children[index]);
            }
            call << ')';
            return call.str();
        }
        case NodeType::MEMBER_ACCESS:
            if (node.Children.size() != 1)
            {
                throw std::runtime_error("Malformed AST: member access requires one receiver");
            }
            return Expression(node.Children.front()) + '.' +
                   CheckedIdentifier(node.Value, "member name");
        case NodeType::MEMBER_CALL:
        {
            if (node.Children.empty())
            {
                throw std::runtime_error("Malformed AST: member call has no receiver");
            }
            const Node& receiver = node.Children.front();
            const auto imported = receiver.Type == NodeType::IDENTIFIER
                                      ? libraryAliases_.find(receiver.Value)
                                      : libraryAliases_.end();
            std::ostringstream call;
            if (imported != libraryAliases_.end())
            {
                call << LibraryFunctionName(receiver.Value + '.' + node.Value);
            }
            else
            {
                call << Expression(receiver) << '.'
                     << CheckedIdentifier(node.Value, "method name");
            }
            call << '(';
            for (std::size_t index = 1; index < node.Children.size(); ++index)
            {
                if (index != 1)
                {
                    call << ", ";
                }
                call << Expression(node.Children[index]);
            }
            call << ')';
            return call.str();
        }
        case NodeType::ANDOR:
            return OperatorExpression(node);
        default:
            throw std::runtime_error("Unsupported AST expression node type " +
                                     std::to_string(static_cast<int>(node.Type)));
        }
    }

    static std::string UntypedValue(const std::string& value)
    {
        if (value == "true" || value == "false" || IsIntegerLiteral(value) ||
            IsFloatingLiteral(value))
        {
            return value;
        }
        if (value.size() >= 2 && value.front() == '"' && value.back() == '"')
        {
            return '"' + EscapeString(value.substr(1, value.size() - 2), '"') + '"';
        }
        return CheckedIdentifier(value, "expression identifier");
    }

    static std::string CheckedOperator(const std::string& op)
    {
        static const char* const supported[] = {
            "+", "-", "*", "/", "%", "=", "+=", "-=", "*=", "/=", "%=",
            "==", "!=", "<", ">", "<=", ">=", "&&", "||", "&", "|",
            "^", "<<", ">>", "!", "~", "++", "--"};
        for (const char* candidate : supported)
        {
            if (op == candidate)
            {
                return op;
            }
        }
        throw std::runtime_error("Unsupported operator: " + op);
    }

    std::string OperatorExpression(const Node& node) const
    {
        const std::string op = CheckedOperator(node.Value);
        if (node.Children.size() == 1 && (op == "++" || op == "--"))
        {
            return Expression(node.Children.front()) + op;
        }
        if (node.Children.size() == 2)
        {
            return '(' + Expression(node.Children[0]) + ' ' + op + ' ' +
                   Expression(node.Children[1]) + ')';
        }
        if (node.Children.size() == 1 && (op == "!" || op == "~" || op == "-" || op == "+"))
        {
            return op + Expression(node.Children.front());
        }
        throw std::runtime_error("Malformed AST: operator has an unsupported number of operands");
    }
};
}

std::string CBaseBackend::Transpiler::Transpile(const ASTnode::Node& program) const
{
    return Generator(program).Generate();
}
