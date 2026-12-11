#include "SemanticAnalyzer.h"

#include <algorithm>
#include <stdexcept>
#include <string>
#include <unordered_map>
#include <unordered_set>
#include <utility>
#include <vector>

namespace
{
using Node = ASTnode::Node;
using NodeType = ASTnode::Node_Properties;

struct MemberInfo
{
    std::string access;
    std::string fieldType;
    std::vector<const Node*> methods;
};

struct ConstructorInfo
{
    const Node* declaration = nullptr;
    std::string access;
};

struct ClassInfo
{
    const Node* declaration = nullptr;
    std::vector<std::string> templateParameters;
    std::unordered_map<std::string, MemberInfo> members;
    std::vector<ConstructorInfo> constructors;
    const Node* destructor = nullptr;
    std::string destructorAccess;
};

class Analyzer
{
  public:
    explicit Analyzer(const Node& program) : program_(program)
    {
    }

    void Validate()
    {
        CollectImports();
        CollectClasses();
        ValidateClassDeclarations();
        CollectGlobalInstances();

        for (const Node& child : program_.Children)
        {
            if (child.Type == NodeType::FUNCTION_DECL)
            {
                AnalyzeFunction(child, nullptr);
            }
        }

        for (const Node& child : program_.Children)
        {
            if (child.Type == NodeType::CLASS_DECL)
            {
                const ClassInfo& info = classes_.at(child.Children.front().Value);
                for (const Node& section : child.Children[2].Children)
                {
                    for (const Node& member : section.Children)
                    {
                        if (member.Type == NodeType::FUNCTION_DECL)
                        {
                            AnalyzeFunction(member, &info);
                        }
                    }
                }
            }
        }
    }

  private:
    const Node& program_;
    std::unordered_map<std::string, ClassInfo> classes_;
    std::unordered_set<std::string> importedAliases_;
    std::unordered_map<std::string, std::string> globalVariables_;
    std::unordered_map<std::string, std::string> functionReturnTypes_;

    [[noreturn]] static void Fail(const Node& node, const std::string& message)
    {
        std::string diagnostic = message;
        if (!node.SourceFile.empty())
        {
            diagnostic = node.SourceFile + ':' + std::to_string(node.Line) + ':' +
                         std::to_string(node.Column) + ": " + diagnostic;
        }
        throw std::runtime_error(diagnostic);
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

    static std::string FunctionName(const Node& function)
    {
        const Node* name = FindChild(function, NodeType::FUNCTION_NAME);
        return name == nullptr ? std::string() : name->Value;
    }

    static const Node* ReturnType(const Node& function)
    {
        return FindChild(function, NodeType::TYPE);
    }

    static const Node* Arguments(const Node& function)
    {
        return FindChild(function, NodeType::FUNCTION_ARGS);
    }

    static std::string BaseType(const std::string& type)
    {
        const std::size_t templateStart = type.find('<');
        return templateStart == std::string::npos ? type : type.substr(0, templateStart);
    }

    static std::string TemplateArgument(const std::string& type)
    {
        const std::size_t templateStart = type.find('<');
        if (templateStart == std::string::npos || type.back() != '>')
        {
            return {};
        }
        return type.substr(templateStart + 1, type.size() - templateStart - 2);
    }

    static bool IsBuiltin(const std::string& type)
    {
        static const std::unordered_set<std::string> builtins{
            "int", "INT", "double", "DOUBLE", "bool", "BOOL", "char", "CHAR",
            "string", "STRING", "void", "VOID", "auto", "AUTO"};
        return builtins.find(type) != builtins.end();
    }

    void CollectImports()
    {
        for (const Node& child : program_.Children)
        {
            if (child.Type == NodeType::IMPORT && child.Children.size() == 2 &&
                child.Children[1].Type == NodeType::IDENTIFIER)
            {
                importedAliases_.insert(child.Children[1].Value);
            }
            else if (child.Type == NodeType::FUNCTION_DECL)
            {
                const Node* name = FindChild(child, NodeType::FUNCTION_NAME);
                const Node* alias = FindChild(child, NodeType::FUNCTION_ALIAS);
                const Node* result = ReturnType(child);
                if (name != nullptr)
                {
                    functionReturnTypes_[alias == nullptr ? name->Value : alias->Value] =
                        result == nullptr ? "void" : result->Value;
                }
            }
        }
    }

    void CollectClasses()
    {
        for (const Node& child : program_.Children)
        {
            if (child.Type != NodeType::CLASS_DECL)
            {
                continue;
            }
            if (child.Children.size() != 3 || child.Children[0].Type != NodeType::CLASS_NAME ||
                child.Children[1].Type != NodeType::CLASS_TEMPLATE_PARAMS ||
                child.Children[2].Type != NodeType::CLASS_BODY)
            {
                Fail(child, "malformed class declaration");
            }
            const std::string name = child.Children[0].Value;
            ClassInfo info;
            info.declaration = &child;
            for (const Node& parameter : child.Children[1].Children)
            {
                if (parameter.Type != NodeType::TYPE ||
                    std::find(info.templateParameters.begin(), info.templateParameters.end(),
                              parameter.Value) != info.templateParameters.end())
                {
                    Fail(parameter, "invalid or duplicate class template parameter");
                }
                info.templateParameters.push_back(parameter.Value);
            }
            if (!classes_.emplace(name, std::move(info)).second)
            {
                Fail(child.Children[0], "duplicate class declaration: " + name);
            }
        }

        for (auto& entry : classes_)
        {
            ClassInfo& info = entry.second;
            const Node& body = info.declaration->Children[2];
            for (const Node& section : body.Children)
            {
                if (section.Type != NodeType::CLASS_ACCESS ||
                    (section.Value != "public" && section.Value != "private"))
                {
                    Fail(section, "invalid class access section");
                }
                for (const Node& member : section.Children)
                {
                    if (member.Type == NodeType::CLASS_FIELD)
                    {
                        if (member.Children.size() != 1 ||
                            member.Children.front().Type != NodeType::TYPE)
                        {
                            Fail(member, "malformed class field");
                        }
                        if (member.Value == entry.first)
                        {
                            Fail(member, "a field cannot have the same name as its class");
                        }
                        MemberInfo field;
                        field.access = section.Value;
                        field.fieldType = member.Children.front().Value;
                        if (!info.members.emplace(member.Value, std::move(field)).second)
                        {
                            Fail(member, "duplicate class member: " + member.Value);
                        }
                    }
                    else if (member.Type == NodeType::FUNCTION_DECL)
                    {
                        const std::string name = FunctionName(member);
                        if (name == entry.first)
                        {
                            info.constructors.push_back({&member, section.Value});
                        }
                        else if (name == '~' + entry.first)
                        {
                            if (info.destructor != nullptr)
                            {
                                Fail(member, "duplicate class destructor");
                            }
                            info.destructor = &member;
                            info.destructorAccess = section.Value;
                        }
                        else
                        {
                            MemberInfo& method = info.members[name];
                            if (!method.methods.empty() && method.access != section.Value)
                            {
                                Fail(member, "overloaded methods must use the same access modifier");
                            }
                            if (!method.fieldType.empty())
                            {
                                Fail(member, "a field and method cannot share a name: " + name);
                            }
                            method.access = section.Value;
                            method.methods.push_back(&member);
                        }
                    }
                    else
                    {
                        Fail(member, "unsupported class member");
                    }
                }
            }
        }
    }

    void ValidateType(const Node& node, const std::string& type, const ClassInfo* context,
                      bool allowVoid, bool allowAuto) const
    {
        if (type.empty())
        {
            Fail(node, "type name cannot be empty");
        }
        if (type == "void" || type == "VOID")
        {
            if (!allowVoid)
            {
                Fail(node, "void is not valid for this declaration");
            }
            return;
        }
        if (type == "auto" || type == "AUTO")
        {
            if (!allowAuto)
            {
                Fail(node, "auto is not valid for this declaration");
            }
            return;
        }
        if (IsBuiltin(type))
        {
            return;
        }
        if (context != nullptr &&
            std::find(context->templateParameters.begin(), context->templateParameters.end(),
                      type) != context->templateParameters.end())
        {
            return;
        }

        const std::string className = BaseType(type);
        const auto found = classes_.find(className);
        if (found == classes_.end())
        {
            Fail(node, "unknown type: " + type);
        }
        const bool hasTemplateArgument = className != type;
        if (hasTemplateArgument != !found->second.templateParameters.empty())
        {
            Fail(node, "template argument mismatch for type: " + type);
        }
        if (hasTemplateArgument)
        {
            const std::string argument = TemplateArgument(type);
            if (argument.empty() || argument.find(',') != std::string::npos)
            {
                Fail(node, "only simple single-parameter template types are supported");
            }
            ValidateType(node, argument, context, false, false);
        }
    }

    void ValidateClassDeclarations() const
    {
        for (const auto& entry : classes_)
        {
            const ClassInfo& info = entry.second;
            for (const Node& section : info.declaration->Children[2].Children)
            {
                for (const Node& member : section.Children)
                {
                    if (member.Type == NodeType::CLASS_FIELD)
                    {
                        ValidateType(member, member.Children.front().Value, &info, false, false);
                        continue;
                    }

                    const std::string name = FunctionName(member);
                    const bool constructor = name == entry.first;
                    const bool destructor = name == '~' + entry.first;
                    const Node* result = ReturnType(member);
                    const Node* arguments = Arguments(member);
                    if ((constructor || destructor) && result != nullptr)
                    {
                        Fail(member, "constructors and destructors cannot return a value");
                    }
                    if (destructor && arguments != nullptr && !arguments->Children.empty())
                    {
                        Fail(member, "destructors cannot take arguments");
                    }
                    if (!constructor && !destructor && result != nullptr)
                    {
                        ValidateType(*result, result->Value, &info, true, false);
                    }
                    if (arguments != nullptr)
                    {
                        std::unordered_set<std::string> names;
                        for (const Node& argument : arguments->Children)
                        {
                            if (argument.Children.empty())
                            {
                                Fail(argument, "method argument has no type");
                            }
                            ValidateType(argument, argument.Children.front().Value, &info, false, true);
                            if (!names.insert(argument.Value).second)
                            {
                                Fail(argument, "duplicate method argument: " + argument.Value);
                            }
                        }
                    }
                }
            }
        }
    }

    void CollectGlobalInstances()
    {
        for (const Node& child : program_.Children)
        {
            if (child.Type == NodeType::VARIABLE_DECL && child.Children.size() >= 2)
            {
                globalVariables_[child.Children[1].Value] = child.Children[0].Value;
            }
        }
        for (const Node& child : program_.Children)
        {
            if (child.Type == NodeType::CLASS_INSTANCE)
            {
                ValidateInstance(child, globalVariables_, nullptr);
            }
        }
    }

    void ValidateInstance(const Node& instance,
                          std::unordered_map<std::string, std::string>& scope,
                          const ClassInfo* owner)
    {
        if (instance.Children.size() < 2 ||
            instance.Children[0].Type != NodeType::TYPE ||
            instance.Children[1].Type != NodeType::IDENTIFIER)
        {
            Fail(instance, "malformed class instance");
        }
        const std::string type = instance.Children[0].Value;
        ValidateType(instance.Children[0], type, nullptr, false, false);
        const std::string className = BaseType(type);
        const ClassInfo& info = classes_.at(className);
        const std::string& variable = instance.Children[1].Value;

        const std::size_t argumentCount = instance.Children.size() - 2;
        if (info.destructor != nullptr && info.destructorAccess == "private" &&
            (owner == nullptr || owner->declaration != info.declaration))
        {
            Fail(instance, "class destructor is private: " + className);
        }
        std::vector<std::string> argumentTypes;
        argumentTypes.reserve(argumentCount);
        for (std::size_t index = 2; index < instance.Children.size(); ++index)
        {
            argumentTypes.push_back(AnalyzeExpression(instance.Children[index], scope, owner));
        }
        if (info.constructors.empty())
        {
            if (argumentCount != 0)
            {
                Fail(instance, "class has no constructor accepting arguments: " + className);
            }
        }
        else
        {
            bool matchingConstructor = false;
            bool accessibleConstructor = false;
            for (const ConstructorInfo& constructor : info.constructors)
            {
                const Node* arguments = Arguments(*constructor.declaration);
                if (arguments == nullptr || arguments->Children.size() != argumentCount)
                {
                    continue;
                }
                bool compatible = true;
                for (std::size_t index = 0; index < argumentCount; ++index)
                {
                    const std::string expected = arguments->Children[index].Children.empty()
                                                     ? std::string()
                                                     : SubstituteTemplateType(
                                                           type, info,
                                                           arguments->Children[index]
                                                               .Children.front()
                                                               .Value);
                    if (!AreCompatibleTypes(expected, argumentTypes[index]))
                    {
                        compatible = false;
                        break;
                    }
                }
                if (!compatible)
                {
                    continue;
                }
                matchingConstructor = true;
                if (constructor.access == "public" ||
                    (owner != nullptr && owner->declaration == info.declaration))
                {
                    accessibleConstructor = true;
                }
            }
            if (!matchingConstructor)
            {
                Fail(instance, "no matching constructor for class " + className);
            }
            if (!accessibleConstructor)
            {
                Fail(instance, "class constructor is private: " + className);
            }
        }
        scope[variable] = type;
    }

    void AnalyzeFunction(const Node& function, const ClassInfo* owner)
    {
        std::unordered_map<std::string, std::string> scope = globalVariables_;
        const Node* arguments = Arguments(function);
        if (owner == nullptr)
        {
            const Node* result = ReturnType(function);
            if (result != nullptr)
            {
                ValidateType(*result, result->Value, nullptr, true, false);
            }
        }
        if (arguments != nullptr)
        {
            for (const Node& argument : arguments->Children)
            {
                if (!argument.Children.empty())
                {
                    if (owner == nullptr)
                    {
                        ValidateType(argument, argument.Children.front().Value, nullptr, false,
                                     true);
                    }
                    scope[argument.Value] = argument.Children.front().Value;
                }
            }
        }
        const Node* body = FindChild(function, NodeType::FUNCTION_BODY);
        if (body != nullptr)
        {
            AnalyzeBlock(*body, scope, owner);
        }
    }

    void AnalyzeBlock(const Node& block, std::unordered_map<std::string, std::string> scope,
                      const ClassInfo* owner)
    {
        for (const Node& statement : block.Children)
        {
            if (statement.Type == NodeType::CLASS_INSTANCE)
            {
                ValidateInstance(statement, scope, owner);
            }
            else if (statement.Type == NodeType::VARIABLE_DECL)
            {
                if (statement.Children.size() == 3)
                {
                    AnalyzeExpression(statement.Children[2], scope, owner);
                    scope[statement.Children[1].Value] = statement.Children[0].Value;
                }
            }
            else if (statement.Type == NodeType::FUNCTION_BODY)
            {
                AnalyzeBlock(statement, scope, owner);
            }
            else if (statement.Type == NodeType::IF_STATEMENT)
            {
                if (!statement.Children.empty())
                {
                    const std::size_t bodyIndex = statement.Value == "else" ? 0 : 1;
                    for (std::size_t index = 0; index < statement.Children.size(); ++index)
                    {
                        if (index != bodyIndex)
                        {
                            AnalyzeExpression(statement.Children[index], scope, owner);
                        }
                        else
                        {
                            AnalyzeBlock(statement.Children[index], scope, owner);
                        }
                    }
                }
            }
            else if (statement.Type == NodeType::WHILE_STATEMENT ||
                     statement.Type == NodeType::FOR_STATEMENT)
            {
                for (const Node& child : statement.Children)
                {
                    if (child.Type == NodeType::FUNCTION_BODY)
                    {
                        AnalyzeBlock(child, scope, owner);
                    }
                    else
                    {
                        AnalyzeExpression(child, scope, owner);
                    }
                }
            }
            else
            {
                AnalyzeExpression(statement, scope, owner);
            }
        }
    }

    std::string AnalyzeExpression(const Node& expression,
                                  const std::unordered_map<std::string, std::string>& scope,
                                  const ClassInfo* owner)
    {
        if (expression.Type == NodeType::INT)
        {
            return "int";
        }
        if (expression.Type == NodeType::DOUBLE)
        {
            return "double";
        }
        if (expression.Type == NodeType::BOOL)
        {
            return "bool";
        }
        if (expression.Type == NodeType::CHAR)
        {
            return "char";
        }
        if (expression.Type == NodeType::STRING)
        {
            return "string";
        }
        if (expression.Type == NodeType::IDENTIFIER)
        {
            const auto variable = scope.find(expression.Value);
            if (variable != scope.end())
            {
                return variable->second;
            }
            if (owner != nullptr)
            {
                const auto member = owner->members.find(expression.Value);
                if (member != owner->members.end() && member->second.methods.empty())
                {
                    return member->second.fieldType;
                }
            }
            else
            {
                for (const auto& classEntry : classes_)
                {
                    const auto member = classEntry.second.members.find(expression.Value);
                    if (member != classEntry.second.members.end() &&
                        member->second.access == "private")
                    {
                        Fail(expression, "private member cannot be accessed outside its class: " +
                                            expression.Value);
                    }
                }
            }
            return {};
        }

        if (expression.Type == NodeType::FUNCTION_CALL)
        {
            for (const Node& argument : expression.Children)
            {
                AnalyzeExpression(argument, scope, owner);
            }
            const auto result = functionReturnTypes_.find(expression.Value);
            return result == functionReturnTypes_.end() ? std::string() : result->second;
        }

        if (expression.Type == NodeType::MEMBER_ACCESS)
        {
            if (expression.Children.size() != 1)
            {
                Fail(expression, "malformed member access");
            }
            const std::string receiverType =
                AnalyzeExpression(expression.Children.front(), scope, owner);
            if (receiverType.empty())
            {
                Fail(expression, "cannot resolve the type of the member receiver");
            }
            const auto classInfo = classes_.find(BaseType(receiverType));
            if (classInfo == classes_.end())
            {
                Fail(expression, "member access requires a class instance");
            }
            const auto member = classInfo->second.members.find(expression.Value);
            if (member == classInfo->second.members.end())
            {
                Fail(expression, "class has no member named: " + expression.Value);
            }
            CheckAccess(expression, classInfo->first, member->second.access, owner);
            if (!member->second.methods.empty())
            {
                Fail(expression, "method must be called: " + expression.Value);
            }
            return SubstituteTemplateType(receiverType, classInfo->second,
                                           member->second.fieldType);
        }

        if (expression.Type == NodeType::MEMBER_CALL)
        {
            if (expression.Children.empty())
            {
                Fail(expression, "malformed member call");
            }
            const Node& receiver = expression.Children.front();
            if (receiver.Type == NodeType::IDENTIFIER &&
                importedAliases_.find(receiver.Value) != importedAliases_.end())
            {
                for (std::size_t index = 1; index < expression.Children.size(); ++index)
                {
                    AnalyzeExpression(expression.Children[index], scope, owner);
                }
                return {};
            }

            const std::string receiverType = AnalyzeExpression(receiver, scope, owner);
            if (receiverType.empty())
            {
                Fail(expression, "cannot resolve the type of the method receiver");
            }
            const auto classInfo = classes_.find(BaseType(receiverType));
            if (classInfo == classes_.end())
            {
                Fail(expression, "method call requires a class instance");
            }
            const auto member = classInfo->second.members.find(expression.Value);
            if (member == classInfo->second.members.end() || member->second.methods.empty())
            {
                Fail(expression, "class has no method named: " + expression.Value);
            }
            CheckAccess(expression, classInfo->first, member->second.access, owner);
            std::vector<std::string> argumentTypes;
            for (std::size_t index = 1; index < expression.Children.size(); ++index)
            {
                argumentTypes.push_back(
                    AnalyzeExpression(expression.Children[index], scope, owner));
            }
            bool matchingMethod = false;
            const Node* selectedMethod = nullptr;
            for (const Node* method : member->second.methods)
            {
                const Node* parameters = Arguments(*method);
                if (parameters == nullptr || parameters->Children.size() != argumentTypes.size())
                {
                    continue;
                }
                bool compatible = true;
                for (std::size_t index = 0; index < argumentTypes.size(); ++index)
                {
                    const std::string expected = parameters->Children[index].Children.empty()
                                                     ? std::string()
                                                     : SubstituteTemplateType(
                                                           receiverType, classInfo->second,
                                                           parameters->Children[index]
                                                               .Children.front()
                                                               .Value);
                    if (!AreCompatibleTypes(expected, argumentTypes[index]))
                    {
                        compatible = false;
                        break;
                    }
                }
                if (compatible)
                {
                    matchingMethod = true;
                    selectedMethod = method;
                    break;
                }
            }
            if (!matchingMethod)
            {
                Fail(expression, "no matching overload for method: " + expression.Value);
            }
            const Node* result = ReturnType(*selectedMethod);
            return result == nullptr
                       ? std::string("void")
                       : SubstituteTemplateType(receiverType, classInfo->second, result->Value);
        }

        if (expression.Type == NodeType::OPERATOR || expression.Type == NodeType::ANDOR)
        {
            std::string left;
            std::string right;
            if (!expression.Children.empty())
            {
                left = AnalyzeExpression(expression.Children.front(), scope, owner);
            }
            if (expression.Children.size() > 1)
            {
                right = AnalyzeExpression(expression.Children[1], scope, owner);
            }
            const std::string& op = expression.Value;
            if (op == "==" || op == "!=" || op == "<" || op == ">" ||
                op == "<=" || op == ">=" || op == "&&" || op == "||" ||
                op == "!")
            {
                return "bool";
            }
            return left == "double" || right == "double" ? "double" : left;
        }

        for (const Node& child : expression.Children)
        {
            AnalyzeExpression(child, scope, owner);
        }
        return {};
    }

    static bool AreCompatibleTypes(const std::string& expected, const std::string& actual)
    {
        if (expected.empty() || actual.empty() || expected == "auto" || expected == "AUTO" ||
            expected == actual)
        {
            return true;
        }
        const auto numeric = [](const std::string& type) {
            return type == "int" || type == "INT" || type == "double" ||
                   type == "DOUBLE" || type == "char" || type == "CHAR";
        };
        return numeric(expected) && numeric(actual);
    }

    static std::string SubstituteTemplateType(const std::string& instanceType,
                                              const ClassInfo& info,
                                              const std::string& memberType)
    {
        if (info.templateParameters.size() == 1 &&
            memberType == info.templateParameters.front())
        {
            return TemplateArgument(instanceType);
        }
        return memberType;
    }

    static void CheckAccess(const Node& node, const std::string& className,
                            const std::string& access, const ClassInfo* currentClass)
    {
        if (access == "private" &&
            (currentClass == nullptr || currentClass->declaration->Children[0].Value != className))
        {
            Fail(node, "member '" + node.Value + "' of class '" + className +
                           "' is private");
        }
    }
};
}

namespace CBaseBackend
{
void SemanticAnalyzer::Validate(const ASTnode::Node& program) const
{
    Analyzer(program).Validate();
}
}
