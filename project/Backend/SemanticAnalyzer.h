#pragma once

#include "../AST/ASTnode.h"

namespace CBaseBackend
{
class SemanticAnalyzer
{
  public:
    void Validate(const ASTnode::Node& program) const;
};
}
