# CBase C++17 backend

`CBaseBackend::Transpiler` converts an existing `ASTnode::Node` program into a
C++17 source string:

```cpp
#include "Backend/Transpiler.h"
#include <iostream>

int main()
{
    ASTnode::Node program = ASTnode::MakeNode(ASTnode::PROGRAM, "");
    CBaseBackend::Transpiler transpiler;
    const std::string cppSource = transpiler.Transpile(program);
    std::cout << cppSource;
}
```

Compile the generated source with `Backend` on the include path, or place
`CBaseRuntime.h` beside the generated source. The generated source includes
that header for the standard-library wrappers.

The runtime exposes the `string`, `vector`, `map`, `fs`, `io`, `input`, `path`,
`time`, `random`, and `math` libraries. Collection values are integer handles;
vectors support integer and string values, while maps have string keys and
integer or string values. Invalid handles, indexes, missing map keys, malformed
numeric input, and filesystem failures throw standard C++ exceptions instead
of returning success-shaped defaults. String positions and lengths count
bytes, matching `std::string`.

The backend does not change parsing or AST construction. It reports malformed
or unsupported AST shapes with `std::runtime_error`; the current struct parser
does not preserve member types.
