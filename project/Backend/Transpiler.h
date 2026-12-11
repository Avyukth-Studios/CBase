#pragma once

#include "../AST/ASTnode.h"
#include <string>

namespace CBaseBackend
{
class Transpiler
{
  public:
    std::string Transpile(const ASTnode::Node& program) const;
};
}
