# CBase compiler driver

Build the compiler with CMake:

```text
cmake -S project -B build
cmake --build build --config Release
```

With the Visual Studio generator, the executable is
`build\Release\cbase.exe`. Add that directory to `PATH` to use `cbase`
directly, or invoke the executable by its path. The runtime header is copied
next to the executable for `cbase run`.

Show compiler version information from a terminal with:

```text
cbase --version
```

It prints:

```text
Version: 2.0
Type: Transpiler
Compiler Version: V2.0
```

Running `cbase` with no arguments opens the current directory in a new VS Code
window when VS Code is installed (or `Code.exe` is on `PATH`). If VS Code is
not found, it opens the restricted CBase prompt:

```text
cbase> help
cbase> create hello.cbase
cbase> compile hello.cbase -o generated.cpp
cbase> run hello.cbase
cbase> exit
```

Open the current directory in a new VS Code window with `cbase vscode`, or pass
a directory with `cbase vscode <directory>`. GitHub Desktop can use
`cbase.exe` as its custom external editor; when Desktop passes the repository
directory to the executable, CBase forwards it to VS Code. Configure GitHub
Desktop under **File > Options > Integrations > External editor**.

The workspace Explorer is filtered to `.cbase`, `.txt`, `.cpp`, and
`CMakeLists.txt` files. This is a visual filter, not an access-control boundary:
other files can still be opened directly or found through search. The GitHub
Pull Requests and Issues extension is recommended in this workspace; install it
when prompted, then use VS Code's Accounts menu to sign in to GitHub. VS Code
requires you to approve that sign-in interactively.

The prompt accepts only CBase commands and does not execute operating-system
commands. On an interactive terminal, `create` and `edit` open a full-screen
terminal editor with a source pane and a project/validation sidebar. Use the
arrow keys to move, click a line to place the cursor, and press Enter to split
the current line. Click a project file to open it in a new tab; click a tab to
switch files. Backspace and Delete edit text and join adjacent lines. The editor
redraws only changed areas while you type.
`Ctrl+S` validates and saves only when the edited file passes validation;
successful saves leave the editor open. `Ctrl+Q` quits, prompting before
discarding unsaved changes in any tab, and `F1` shows editor help. The sidebar
lists `.cbase` files under the edited file's folder and shows validation results
for the active tab; the result updates when you press `Ctrl+S`.
Right-click the project-file sidebar to create a `.cbase` file or folder in the
current folder; right-click a file to also delete it. New files are opened in a
tab, and deleting a file requires confirmation (any unsaved edits to it are
discarded).

When input or output is redirected, the editor uses a line-oriented fallback
with `:show`, `:insert`, `:replace`, `:delete`, `:save`, and `:cancel`.

`compile` and `run` accept one or more `.cbase` files or directories.
Directories are searched recursively, duplicate paths are ignored, and files
are parsed in sorted path order as one program:

```text
cbase compile hello.cbase src -o generated.cpp
```

The compiler emits C++17 source. Compile it with the runtime header directory
on the include path:

```text
cl /std:c++17 /EHsc /I project\Backend generated.cpp /Fe:hello.exe
```

`auto` function parameters are emitted as C++17 function templates. Automatic
return types are not supported by the backend. The compiler checks class types,
member visibility, and constructor/method calls; other type errors may still be
caught later by the generated C++ compiler.

The terminal process stays open until `exit` or `quit`.

`run` uses the installed CMake and C++ toolchain to build the generated C++17
program in a temporary directory, executes it, and removes the temporary
files. On Windows, CMake and Visual Studio C++ Build Tools must be installed.
The shell itself is not a replacement for PowerShell; only commands entered
inside the running CBase prompt are restricted.

The bundled runtime is in `Backend/CBaseRuntime.h`. Import libraries with
`import string;` (an optional alias is supported) and call functions through the
library name, such as `io.println("Hello");`. The available libraries are:

```text
import input;
import io;

fn main() [
    io.print("Name: ");
    var string name = input.input();
    io.println("Hello, ", name);
]
```

- `string`: `length`, `substr`, `find`, `replace`, `split`, `append`, `compare`
- `vector`: `create_int`, `create_string`, `push`, `pop_int`, `pop_string`,
  `clear`, `size`, `empty`, `insert`, `remove`, `get_int`, `get_string`
- `map`: `create_string_int`, `create_string_string`, `insert`, `remove`,
  `contains`, `get_int`, `get_string`, `set`, `size`
- `fs`: `read_file`, `write_file`, `append_file`, `exists`, `delete_file`
- `io`: `print`, `println`, `eprint`, `eprintln`
- `input`: `input`, `input_int`, `input_float`
- `path`: `join`, `filename`, `extension`, `parent`
- `time`: `now`, `elapsed` (seconds; `now` is Unix time, `elapsed` is time
  since the program first uses the runtime)
- `random`: `int(min, max)`, `float(min, max)`
- `math`: `abs`, `sqrt`, `pow`, `min`, `max`, `sin`, `cos`, `tan`, `log`,
  `floor`, `ceil`

Vectors and maps use integer handles because CBase does not yet have generic
collection values. Vectors support integers and strings; maps support string
keys with integer or string values. Use the typed `get_*` and `pop_*` functions
to retrieve values. `string.split` returns a string-vector handle. `map.insert`
returns false when the key already exists; `map.set` inserts or overwrites.
`vector.insert(handle, index, value)`, `vector.remove(handle, index)`, and
`vector.get_int`/`vector.get_string` provide indexed access. `map.get_int` and
`map.get_string` match the value type selected when the map is created.
Invalid input, handles, and indexes, missing map keys, and filesystem failures
report errors rather than silently returning fallback values.

## Classes

CBase classes group fields and methods. Access is private by default; use only
`public:` and `private:` sections to change visibility. Class fields use typed
declarations, and methods use `fn` with typed arguments:

```cbase
import io;

class Student [
    public:
        fn Student(string name, int mark) [
            Name = name;
            Mark = mark;
        ]

        fn Average() -> double [
            return Mark;
        ]

        fn ~Student() [
        ]

    private:
        string Name;
        int Mark;
]

class Box<T> [
    public:
        fn Push(T value) [
            Data = value;
        ]

    private:
        T Data;
]

fn main -> int [
    Student student("Ari", 80);
    Box<int> score;
    score.Push(10);
    io.println(student.Average());
    return 0;
]
```

Classes support constructors, destructors, member variables/functions, dot
access, and a single simple type parameter. Private member access is checked by
the compiler. Inheritance, virtual dispatch, and advanced template features are
not supported.
