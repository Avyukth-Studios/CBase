#include "../Backend/Transpiler.h"
#include "../Include/includes.h"

#include <algorithm>
#include <cctype>
#include <chrono>
#include <cstddef>
#include <cstdint>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <functional>
#include <iomanip>
#include <iostream>
#include <iterator>
#include <map>
#include <set>
#include <sstream>
#include <stdexcept>
#include <string>
#include <utility>
#include <vector>

#ifdef _WIN32
#include <windows.h>
#else
#include <sys/ioctl.h>
#include <sys/select.h>
#include <termios.h>
#include <unistd.h>
#endif

namespace
{
namespace fs = std::filesystem;

std::string LowercaseExtension(const fs::path& path)
{
    std::string extension = path.extension().string();
    std::transform(extension.begin(), extension.end(), extension.begin(),
                   [](unsigned char character) {
                       return static_cast<char>(std::tolower(character));
                   });
    return extension;
}

void AddSource(const fs::path& path, std::set<std::string>& seen, std::vector<fs::path>& files)
{
    std::error_code error;
    const fs::path canonical = fs::weakly_canonical(path, error);
    if (error)
    {
        throw std::runtime_error("Cannot resolve source path: " + path.string());
    }

    if (LowercaseExtension(canonical) != ".cbase")
    {
        throw std::runtime_error("Source file must use the .cbase extension: " + path.string());
    }
    if (seen.insert(canonical.string()).second)
    {
        files.push_back(canonical);
    }
}

std::vector<fs::path> CollectSources(const std::vector<fs::path>& inputs,
                                     bool allowEmpty = false)
{
    std::set<std::string> seen;
    std::vector<fs::path> files;

    for (const fs::path& input : inputs)
    {
        std::error_code error;
        if (fs::is_regular_file(input, error))
        {
            AddSource(input, seen, files);
        }
        else if (fs::is_directory(input, error))
        {
            fs::recursive_directory_iterator current(input, fs::directory_options::none, error);
            const fs::recursive_directory_iterator end;
            if (error)
            {
                throw std::runtime_error("Cannot read directory: " + input.string());
            }
            while (current != end)
            {
                if (current->is_regular_file(error) && !error)
                {
                    if (LowercaseExtension(current->path()) == ".cbase")
                    {
                        AddSource(current->path(), seen, files);
                    }
                }
                if (error)
                {
                    throw std::runtime_error("Cannot inspect source path: " +
                                             current->path().string());
                }
                current.increment(error);
                if (error)
                {
                    throw std::runtime_error("Cannot traverse directory: " + input.string());
                }
            }
        }
        else
        {
            throw std::runtime_error("Input path does not exist or is not readable: " +
                                     input.string());
        }
    }

    std::sort(files.begin(), files.end(),
              [](const fs::path& left, const fs::path& right) {
                  return left.generic_string() < right.generic_string();
              });
    if (files.empty() && !allowEmpty)
    {
        throw std::runtime_error("No .cbase source files were found");
    }
    return files;
}

std::vector<fs::path> CollectProjectSources(const fs::path& root,
                                           const fs::path& activePath)
{
    std::vector<fs::path> files;
    std::error_code error;
    if (fs::is_directory(root, error))
    {
        files = CollectSources({root}, true);
    }
    if (error)
    {
        throw std::runtime_error("Cannot inspect project directory: " + root.string());
    }

    std::set<std::string> seen;
    for (const fs::path& file : files)
    {
        seen.insert(file.string());
    }
    AddSource(activePath, seen, files);
    std::sort(files.begin(), files.end(),
              [](const fs::path& left, const fs::path& right) {
                  return left.generic_string() < right.generic_string();
              });
    return files;
}

std::string CaptureStandardError(const std::function<void()>& operation)
{
    std::ostringstream captured;
    std::streambuf* previous = std::cerr.rdbuf(captured.rdbuf());
    try
    {
        operation();
    }
    catch (...)
    {
        std::cerr.rdbuf(previous);
        throw;
    }
    std::cerr.rdbuf(previous);
    return captured.str();
}

std::string ParseSourceText(const std::string& source, const fs::path& sourcePath,
                            Parser& parser)
{
    Lexer::tokens.clear();
    Lexer::CurrentFile = sourcePath.string();
    Lexer lexer;
    size_t characterIndex = 0;
    const std::string lexerDiagnostics =
        CaptureStandardError([&] { lexer.lexer(source, characterIndex); });
    if (!lexerDiagnostics.empty())
    {
        return sourcePath.string() + ":" + std::to_string(Lexer::CurrentLine) + ":" +
               std::to_string(Lexer::CurrentColumn) + ":\n" + lexerDiagnostics;
    }

    std::ostringstream diagnostics;
    int tokenIndex = 0;
    while (static_cast<size_t>(tokenIndex) < Lexer::tokens.size())
    {
        const int previousIndex = tokenIndex;
        const Lexer::Tokens sourceToken = Lexer::tokens[static_cast<size_t>(tokenIndex)];
        const std::string parseDiagnostics =
            CaptureStandardError([&] { parser.parser(tokenIndex); });
        if (!parseDiagnostics.empty())
        {
            diagnostics << sourceToken.SourceFile << ':' << sourceToken.Line << ':'
                        << sourceToken.Column << ":\n" << parseDiagnostics;
        }
        if (tokenIndex <= previousIndex)
        {
            diagnostics << "Parser failed to advance in " << sourcePath.string() << '\n';
            break;
        }
    }
    return diagnostics.str();
}

std::string GenerateCpp(const std::vector<fs::path>& inputs,
                        std::vector<fs::path>* compiledSources = nullptr)
{
    const std::vector<fs::path> sourceFiles = CollectSources(inputs);
    Parser parser;
    for (const fs::path& sourcePath : sourceFiles)
    {
        std::ifstream input(sourcePath, std::ios::binary);
        if (!input)
        {
            throw std::runtime_error("Cannot open source file: " + sourcePath.string());
        }
        const std::string source((std::istreambuf_iterator<char>(input)),
                                 std::istreambuf_iterator<char>());
        const std::string diagnostics = ParseSourceText(source, sourcePath, parser);
        if (!diagnostics.empty())
        {
            throw std::runtime_error(diagnostics);
        }
    }
    if (compiledSources != nullptr)
    {
        *compiledSources = sourceFiles;
    }
    return CBaseBackend::Transpiler().Transpile(parser.Program);
}

std::string ValidateSourceText(const std::string& source, const fs::path& sourcePath)
{
    Parser parser;
    const std::string diagnostics = ParseSourceText(source, sourcePath, parser);
    if (!diagnostics.empty())
    {
        return diagnostics;
    }

    try
    {
        CBaseBackend::Transpiler().Transpile(parser.Program);
    }
    catch (const std::exception& error)
    {
        return std::string("CBase cannot compile this source yet: ") + error.what() + '\n';
    }
    return {};
}

struct EditorValidationSnapshot
{
    bool checked = false;
    std::string diagnostics;
};

struct EditorDocument
{
    fs::path path;
    std::vector<std::string> lines;
    std::size_t cursorLine = 0;
    std::size_t cursorColumn = 0;
    std::size_t firstVisibleLine = 0;
    std::size_t horizontalOffset = 0;
    bool modified = false;
    EditorValidationSnapshot validation;
};

void PrintUsage()
{
    std::cout << "Usage:\n"
                 "  cbase create <file.cbase>\n"
                 "  cbase edit <file.cbase>\n"
                 "  cbase compile <file.cbase|directory ...> [-o output.cpp]\n"
                 "  cbase run <file.cbase|directory ...>\n"
                 "  cbase vscode [directory]\n"
                 "  cbase --help\n"
                 "  cbase --version\n"
                 "  cbase exit\n"
                 "With no arguments, cbase opens its restricted command prompt.\n"
                 "Directories are searched recursively for .cbase files.\n";
}

void PrintVersion()
{
    std::cout << "Version: 2.0\n"
                 "Type: Transpiler\n"
                 "Compiler Version: V2.0\n";
}

std::vector<std::string> SplitLines(const std::string& source)
{
    std::vector<std::string> lines;
    std::istringstream input(source);
    std::string line;
    while (std::getline(input, line))
    {
        if (!line.empty() && line.back() == '\r')
        {
            line.pop_back();
        }
        lines.push_back(line);
    }
    return lines;
}

std::string JoinLines(const std::vector<std::string>& lines)
{
    std::ostringstream source;
    for (const std::string& line : lines)
    {
        source << line << '\n';
    }
    return source.str();
}

std::string ReadFile(const fs::path& path)
{
    std::ifstream input(path, std::ios::binary);
    if (!input)
    {
        throw std::runtime_error("Cannot open file: " + path.string());
    }
    return std::string(std::istreambuf_iterator<char>(input),
                       std::istreambuf_iterator<char>());
}

void WriteFile(const fs::path& path, const std::string& contents)
{
    std::error_code error;
    if (!path.parent_path().empty())
    {
        fs::create_directories(path.parent_path(), error);
        if (error)
        {
            throw std::runtime_error("Cannot create directory: " +
                                     path.parent_path().string());
        }
    }

    std::ofstream output(path, std::ios::binary | std::ios::trunc);
    if (!output)
    {
        throw std::runtime_error("Cannot write file: " + path.string());
    }
    output << contents;
    if (!output)
    {
        throw std::runtime_error("Failed while writing file: " + path.string());
    }
}

class TerminalDisplay
{
public:
    TerminalDisplay()
    {
#ifdef _WIN32
        outputHandle_ = GetStdHandle(STD_OUTPUT_HANDLE);
        DWORD mode = 0;
        if (outputHandle_ != INVALID_HANDLE_VALUE &&
            GetConsoleMode(outputHandle_, &originalMode_) &&
            SetConsoleMode(outputHandle_,
                           originalMode_ | ENABLE_VIRTUAL_TERMINAL_PROCESSING))
        {
            interactive_ = true;
            restoreMode_ = true;
        }
#else
        interactive_ = isatty(STDOUT_FILENO) != 0;
#endif
    }

    ~TerminalDisplay()
    {
#ifdef _WIN32
        if (restoreMode_)
        {
            SetConsoleMode(outputHandle_, originalMode_);
        }
#endif
    }

    std::size_t Width() const
    {
#ifdef _WIN32
        CONSOLE_SCREEN_BUFFER_INFO info{};
        if (interactive_ && GetConsoleScreenBufferInfo(outputHandle_, &info))
        {
            return static_cast<std::size_t>(info.srWindow.Right - info.srWindow.Left + 1);
        }
#endif
        return 120;
    }

    void Clear() const
    {
        if (interactive_)
        {
            std::cout << "\x1b[2J\x1b[H";
        }
    }

private:
    bool interactive_ = false;
#ifdef _WIN32
    HANDLE outputHandle_ = INVALID_HANDLE_VALUE;
    DWORD originalMode_ = 0;
    bool restoreMode_ = false;
#endif
};

enum class EditorKey
{
    Character,
    Enter,
    Backspace,
    Delete,
    Left,
    Right,
    Up,
    Down,
    Home,
    End,
    PageUp,
    PageDown,
    Save,
    Quit,
    Help,
    Escape,
    Mouse,
    ContextClick,
    Resize,
    Unknown
};

enum class SidebarDialog
{
    None,
    ContextMenu,
    NewFile,
    NewFolder,
    ConfirmDelete
};

struct EditorInput
{
    EditorKey key = EditorKey::Unknown;
    char character = '\0';
    int x = 0;
    int y = 0;
};

std::string FitPanelText(const std::string& text, std::size_t width);

class TerminalEditorSession
{
public:
    TerminalEditorSession()
    {
#ifdef _WIN32
        inputHandle_ = GetStdHandle(STD_INPUT_HANDLE);
        outputHandle_ = GetStdHandle(STD_OUTPUT_HANDLE);
        if (inputHandle_ == INVALID_HANDLE_VALUE || outputHandle_ == INVALID_HANDLE_VALUE ||
            !GetConsoleMode(inputHandle_, &originalInputMode_) ||
            !GetConsoleMode(outputHandle_, &originalOutputMode_))
        {
            return;
        }

        const DWORD inputMode =
            (originalInputMode_ & ~(ENABLE_LINE_INPUT | ENABLE_ECHO_INPUT)) |
            ENABLE_EXTENDED_FLAGS | ENABLE_MOUSE_INPUT | ENABLE_WINDOW_INPUT;
        if (!SetConsoleMode(inputHandle_, inputMode))
        {
            return;
        }
        inputModeChanged_ = true;
        if (!SetConsoleMode(outputHandle_,
                            originalOutputMode_ | ENABLE_VIRTUAL_TERMINAL_PROCESSING))
        {
            SetConsoleMode(inputHandle_, originalInputMode_);
            inputModeChanged_ = false;
            return;
        }
        outputModeChanged_ = true;
        active_ = true;
#else
        if (!isatty(STDIN_FILENO) || !isatty(STDOUT_FILENO) ||
            tcgetattr(STDIN_FILENO, &originalInputMode_) != 0)
        {
            return;
        }

        termios inputMode = originalInputMode_;
        inputMode.c_lflag &= static_cast<tcflag_t>(~(ICANON | ECHO));
        inputMode.c_iflag &= static_cast<tcflag_t>(~(IXON | ICRNL));
        inputMode.c_cc[VMIN] = 1;
        inputMode.c_cc[VTIME] = 0;
        if (tcsetattr(STDIN_FILENO, TCSANOW, &inputMode) != 0)
        {
            return;
        }
        inputModeChanged_ = true;
        active_ = true;
#endif
    }

    ~TerminalEditorSession()
    {
        if (started_)
        {
            std::cout << "\x1b[?1006l\x1b[?1000l\x1b[?25h\x1b[?1049l" << std::flush;
        }
#ifdef _WIN32
        if (inputModeChanged_)
        {
            SetConsoleMode(inputHandle_, originalInputMode_);
        }
        if (outputModeChanged_)
        {
            SetConsoleMode(outputHandle_, originalOutputMode_);
        }
#else
        if (inputModeChanged_)
        {
            tcsetattr(STDIN_FILENO, TCSANOW, &originalInputMode_);
        }
#endif
    }

    bool Active() const
    {
        return active_;
    }

    void Start()
    {
        renderedRegions_.clear();
        std::cout << "\x1b[?1049h\x1b[?25l\x1b[?1000h\x1b[?1006h\x1b[2J"
                  << std::flush;
        started_ = true;
    }

    void InvalidateFrame()
    {
        renderedRegions_.clear();
        std::cout << "\x1b[2J" << std::flush;
    }

    void DrawRegion(std::size_t row, std::size_t column, const std::string& text,
                    std::size_t width, const char* color)
    {
        const auto key = std::make_pair(row, column);
        const std::string rendered =
            std::string(color) + FitPanelText(text, width) + "\x1b[0m";
        const auto previous = renderedRegions_.find(key);
        if (previous != renderedRegions_.end() && previous->second == rendered)
        {
            return;
        }
        renderedRegions_[key] = rendered;
        std::cout << "\x1b[" << row << ';' << column << 'H' << rendered << std::flush;
    }

    std::size_t Width() const
    {
#ifdef _WIN32
        CONSOLE_SCREEN_BUFFER_INFO info{};
        if (GetConsoleScreenBufferInfo(outputHandle_, &info))
        {
            return static_cast<std::size_t>(info.srWindow.Right - info.srWindow.Left + 1);
        }
#else
        struct winsize size{};
        if (ioctl(STDOUT_FILENO, TIOCGWINSZ, &size) == 0 && size.ws_col > 0)
        {
            return size.ws_col;
        }
#endif
        return 80;
    }

    std::size_t Height() const
    {
#ifdef _WIN32
        CONSOLE_SCREEN_BUFFER_INFO info{};
        if (GetConsoleScreenBufferInfo(outputHandle_, &info))
        {
            return static_cast<std::size_t>(info.srWindow.Bottom - info.srWindow.Top + 1);
        }
#else
        struct winsize size{};
        if (ioctl(STDOUT_FILENO, TIOCGWINSZ, &size) == 0 && size.ws_row > 0)
        {
            return size.ws_row;
        }
#endif
        return 24;
    }

    EditorInput Read()
    {
#ifdef _WIN32
        INPUT_RECORD record{};
        DWORD count = 0;
        while (ReadConsoleInputW(inputHandle_, &record, 1, &count) && count == 1)
        {
            if (record.EventType == WINDOW_BUFFER_SIZE_EVENT)
            {
                return {EditorKey::Resize};
            }
            if (record.EventType == MOUSE_EVENT &&
                record.Event.MouseEvent.dwEventFlags == 0)
            {
                const DWORD buttons = record.Event.MouseEvent.dwButtonState;
                const bool leftClick = (buttons & FROM_LEFT_1ST_BUTTON_PRESSED) != 0;
                const bool rightClick = (buttons & RIGHTMOST_BUTTON_PRESSED) != 0;
                if (!leftClick && !rightClick)
                {
                    continue;
                }
                CONSOLE_SCREEN_BUFFER_INFO info{};
                int offsetX = 0;
                int offsetY = 0;
                if (GetConsoleScreenBufferInfo(outputHandle_, &info))
                {
                    offsetX = info.srWindow.Left;
                    offsetY = info.srWindow.Top;
                }
                return {rightClick ? EditorKey::ContextClick : EditorKey::Mouse, '\0',
                        record.Event.MouseEvent.dwMousePosition.X - offsetX,
                        record.Event.MouseEvent.dwMousePosition.Y - offsetY};
            }
            if (record.EventType != KEY_EVENT || !record.Event.KeyEvent.bKeyDown)
            {
                continue;
            }

            const KEY_EVENT_RECORD& key = record.Event.KeyEvent;
            const bool control =
                (key.dwControlKeyState & (LEFT_CTRL_PRESSED | RIGHT_CTRL_PRESSED)) != 0;
            if (control && (key.uChar.UnicodeChar == 19 || key.wVirtualKeyCode == 'S'))
            {
                return {EditorKey::Save};
            }
            if (control && (key.uChar.UnicodeChar == 17 || key.wVirtualKeyCode == 'Q'))
            {
                return {EditorKey::Quit};
            }
            switch (key.wVirtualKeyCode)
            {
            case VK_RETURN: return {EditorKey::Enter};
            case VK_BACK: return {EditorKey::Backspace};
            case VK_DELETE: return {EditorKey::Delete};
            case VK_LEFT: return {EditorKey::Left};
            case VK_RIGHT: return {EditorKey::Right};
            case VK_UP: return {EditorKey::Up};
            case VK_DOWN: return {EditorKey::Down};
            case VK_HOME: return {EditorKey::Home};
            case VK_END: return {EditorKey::End};
            case VK_PRIOR: return {EditorKey::PageUp};
            case VK_NEXT: return {EditorKey::PageDown};
            case VK_F1: return {EditorKey::Help};
            case VK_ESCAPE: return {EditorKey::Escape};
            default: break;
            }
            if (key.uChar.UnicodeChar >= 32 && key.uChar.UnicodeChar <= 126)
            {
                return {EditorKey::Character,
                        static_cast<char>(key.uChar.UnicodeChar)};
            }
        }
        return {};
#else
        unsigned char character = 0;
        if (read(STDIN_FILENO, &character, 1) != 1)
        {
            return {EditorKey::Quit};
        }
        if (character == 19)
        {
            return {EditorKey::Save};
        }
        if (character == 17)
        {
            return {EditorKey::Quit};
        }
        if (character == '\r' || character == '\n')
        {
            return {EditorKey::Enter};
        }
        if (character == 8 || character == 127)
        {
            return {EditorKey::Backspace};
        }
        if (character == '\t')
        {
            return {EditorKey::Character, ' '};
        }
        if (character != '\x1b')
        {
            if (character >= 32)
            {
                return {EditorKey::Character, static_cast<char>(character)};
            }
            return {};
        }

        fd_set inputSet;
        FD_ZERO(&inputSet);
        FD_SET(STDIN_FILENO, &inputSet);
        timeval timeout{0, 30000};
        if (select(STDIN_FILENO + 1, &inputSet, nullptr, nullptr, &timeout) <= 0)
        {
            return {EditorKey::Escape};
        }
        unsigned char sequence[32]{};
        if (read(STDIN_FILENO, sequence, 1) != 1)
        {
            return {EditorKey::Escape};
        }
        if (sequence[0] == 'O')
        {
            unsigned char functionKey = 0;
            if (read(STDIN_FILENO, &functionKey, 1) == 1 && functionKey == 'P')
            {
                return {EditorKey::Help};
            }
            return {};
        }
        if (sequence[0] != '[')
        {
            return {EditorKey::Escape};
        }
        if (read(STDIN_FILENO, sequence + 1, 1) != 1)
        {
            return {};
        }
        switch (sequence[1])
        {
        case 'A': return {EditorKey::Up};
        case 'B': return {EditorKey::Down};
        case 'C': return {EditorKey::Right};
        case 'D': return {EditorKey::Left};
        case 'H': return {EditorKey::Home};
        case 'F': return {EditorKey::End};
        case '3':
        case '5':
        case '6':
        {
            unsigned char terminator = 0;
            if (read(STDIN_FILENO, &terminator, 1) != 1 || terminator != '~')
            {
                return {};
            }
            return {sequence[1] == '3' ? EditorKey::Delete
                                        : (sequence[1] == '5' ? EditorKey::PageUp
                                                              : EditorKey::PageDown)};
        }
        case '1':
        {
            unsigned char functionKey[2]{};
            if (read(STDIN_FILENO, functionKey, 1) == 1 &&
                read(STDIN_FILENO, functionKey + 1, 1) == 1 &&
                functionKey[0] == '1' && functionKey[1] == '~')
            {
                return {EditorKey::Help};
            }
            return {};
        }
        case '<':
        {
            std::string values;
            unsigned char terminator = 0;
            while (values.size() < 24 && read(STDIN_FILENO, &terminator, 1) == 1 &&
                   terminator != 'M' && terminator != 'm')
            {
                values += static_cast<char>(terminator);
            }
            if ((terminator != 'M' && terminator != 'm') || values.empty())
            {
                return {};
            }
            std::istringstream coordinates(values);
            int button = 0;
            int x = 0;
            int y = 0;
            char separator = 0;
            if (coordinates >> button >> separator >> x >> separator >> y)
            {
                if (terminator == 'm')
                {
                    return {};
                }
                if ((button & 3) == 0)
                {
                    return {EditorKey::Mouse, '\0', x - 1, y - 1};
                }
                if ((button & 3) == 2)
                {
                    return {EditorKey::ContextClick, '\0', x - 1, y - 1};
                }
            }
            return {};
        }
        default: return {};
        }
#endif
    }

private:
    bool active_ = false;
    bool started_ = false;
    bool inputModeChanged_ = false;
#ifdef _WIN32
    HANDLE inputHandle_ = INVALID_HANDLE_VALUE;
    HANDLE outputHandle_ = INVALID_HANDLE_VALUE;
    DWORD originalInputMode_ = 0;
    DWORD originalOutputMode_ = 0;
    bool outputModeChanged_ = false;
#else
    termios originalInputMode_{};
#endif
    std::map<std::pair<std::size_t, std::size_t>, std::string> renderedRegions_;
};

std::string FitPanelText(const std::string& text, std::size_t width)
{
    if (text.size() <= width)
    {
        return text + std::string(width - text.size(), ' ');
    }
    if (width <= 3)
    {
        return text.substr(0, width);
    }
    return text.substr(0, width - 3) + "...";
}

void RenderProjectPanel(const fs::path& projectRoot, const fs::path& activePath,
                        const EditorValidationSnapshot& snapshot,
                        const TerminalDisplay& display)
{
    std::vector<fs::path> files;
    std::string fileError;
    try
    {
        files = CollectProjectSources(projectRoot, activePath);
    }
    catch (const std::exception& error)
    {
        fileError = error.what();
    }

    std::vector<std::string> errors;
    if (!snapshot.checked)
    {
        errors.push_back("Not checked; use :save to validate");
    }
    else if (snapshot.diagnostics.empty())
    {
        errors.push_back("No project errors");
    }
    else
    {
        errors = SplitLines(snapshot.diagnostics);
    }

    const std::size_t width = std::max<std::size_t>(80, std::min<std::size_t>(160, display.Width()));
    const std::size_t leftWidth = width / 3;
    const std::size_t rightWidth = width - leftWidth - 7;
    const std::string border = "+" + std::string(leftWidth + 2, '-') + "+" +
                               std::string(rightWidth + 2, '-') + "+\n";
    std::cout << FitPanelText("Project: " + projectRoot.string(), width) << '\n' << border;
    std::cout << "| " << FitPanelText("CBASE FILES", leftWidth) << " | "
              << FitPanelText("PROJECT ERRORS", rightWidth) << " |\n"
              << border;

    const std::size_t rowCount = std::min<std::size_t>(
        10, std::max<std::size_t>(1, (std::max)(files.size(), errors.size())));
    std::error_code activePathError;
    const fs::path canonicalActivePath =
        fs::weakly_canonical(activePath, activePathError);
    for (std::size_t index = 0; index < rowCount; ++index)
    {
        std::string fileText;
        if (!fileError.empty() && index == 0)
        {
            fileText = fileError;
        }
        else if (index == 9 && files.size() > 10)
        {
            fileText = "... " + std::to_string(files.size() - 9) + " more files";
        }
        else if (index < files.size())
        {
            std::error_code relativeError;
            const fs::path relative = fs::relative(files[index], projectRoot, relativeError);
            const std::string fileName =
                relativeError ? files[index].string() : relative.generic_string();
            fileText = (!activePathError && files[index] == canonicalActivePath ? "> " : "  ") +
                       fileName;
        }
        else if (index == 0 && files.empty())
        {
            fileText = "No .cbase files";
        }

        const std::string errorText =
            index == 9 && errors.size() > 10
                ? "... " + std::to_string(errors.size() - 9) + " more errors"
                : (index < errors.size() ? errors[index] : "");
        std::cout << "| " << FitPanelText(fileText, leftWidth) << " | "
                  << FitPanelText(errorText, rightWidth) << " |\n";
    }
    std::cout << border;
    std::cout << "Editing " << activePath.filename().string()
              << " | validation runs only when you enter :save\n";
}

bool ParseEditorCommand(const std::string& input, const std::string& command,
                        std::size_t& lineNumber, std::string& text)
{
    if (input.compare(0, command.size(), command) != 0 ||
        (input.size() > command.size() && input[command.size()] != ' '))
    {
        return false;
    }
    std::istringstream arguments(input.substr(command.size()));
    if (!(arguments >> lineNumber))
    {
        throw std::runtime_error("Expected a 1-based line number after " + command);
    }
    std::getline(arguments, text);
    if (!text.empty() && text.front() == ' ')
    {
        text.erase(text.begin());
    }
    return true;
}

bool SameEditorPath(const fs::path& left, const fs::path& right)
{
    std::error_code leftError;
    std::error_code rightError;
    std::string leftPath = fs::weakly_canonical(left, leftError).generic_string();
    std::string rightPath = fs::weakly_canonical(right, rightError).generic_string();
    if (leftError || rightError)
    {
        leftPath = fs::absolute(left).lexically_normal().generic_string();
        rightPath = fs::absolute(right).lexically_normal().generic_string();
    }
#ifdef _WIN32
    const auto lowercase = [](unsigned char character) {
        return static_cast<char>(std::tolower(character));
    };
    std::transform(leftPath.begin(), leftPath.end(), leftPath.begin(), lowercase);
    std::transform(rightPath.begin(), rightPath.end(), rightPath.begin(), lowercase);
#endif
    return leftPath == rightPath;
}

void DrawEditorFrame(TerminalEditorSession& terminal,
                     const std::vector<EditorDocument>& documents,
                     std::size_t activeIndex, const std::string& status,
                     const std::vector<fs::path>& files, const std::string& fileError,
                     std::vector<std::pair<std::size_t, std::size_t>>& tabHitAreas,
                     SidebarDialog sidebarDialog, const std::string& dialogInput,
                     const fs::path& contextFile, const fs::path& contextDirectory)
{
    const EditorDocument& document = documents[activeIndex];
    const std::size_t width = (std::max<std::size_t>)(40, terminal.Width());
    const std::size_t height = (std::max<std::size_t>)(13, terminal.Height());
    const bool showSidebar = width >= 90;
    const std::size_t sidebarWidth = showSidebar ? width / 3 : 0;
    const std::size_t separatorWidth = showSidebar ? 1 : 0;
    const std::size_t editorWidth = width - sidebarWidth - separatorWidth;
    const std::size_t sidebarStart = editorWidth + separatorWidth + 1;
    const std::size_t contentTop = 5;
    const std::size_t visibleRows = height - 6;
    const std::size_t gutterWidth = 8;
    const std::size_t textWidth =
        editorWidth > gutterWidth + 1 ? editorWidth - gutterWidth - 1 : 1;

    terminal.DrawRegion(1, 1, "  CBASE  /  EDITOR     " + document.path.string() +
                                  (document.modified ? "   * unsaved" : "   saved"),
                        width, "\x1b[1;36m");

    std::string tabRow;
    tabHitAreas.assign(documents.size(), std::make_pair(width, width));
    for (std::size_t index = 0; index < documents.size(); ++index)
    {
        const EditorDocument& tab = documents[index];
        const std::string label = (index == activeIndex ? "> [" : "  [") +
                                  std::to_string(index + 1) + " " +
                                  tab.path.filename().string() +
                                  (tab.modified ? "*" : "") + "] ";
        if (tabRow.size() >= width)
        {
            break;
        }
        const std::size_t start = tabRow.size();
        const std::size_t displayedLength =
            (std::min)(label.size(), width - tabRow.size());
        tabRow += label.substr(0, displayedLength);
        tabHitAreas[index] = std::make_pair(start, start + displayedLength);
        if (displayedLength != label.size())
        {
            break;
        }
    }
    terminal.DrawRegion(2, 1, tabRow, width, "\x1b[1;36m");
    terminal.DrawRegion(3, 1,
                       "  Click a file for a new tab   Click a tab to switch   "
                       "Enter splits line   Ctrl+S save   Ctrl+Q quit",
                       width, "\x1b[2;37m");
    terminal.DrawRegion(4, 1, std::string(editorWidth, '='), editorWidth, "\x1b[90m");

    const std::size_t logicalLineCount =
        (std::max<std::size_t>)(1, (std::max)(document.lines.size(),
                                               document.cursorLine + 1));
    for (std::size_t row = 0; row < visibleRows; ++row)
    {
        const std::size_t lineIndex = document.firstVisibleLine + row;
        std::ostringstream lineNumber;
        if (lineIndex < logicalLineCount)
        {
            lineNumber << std::setw(5) << (lineIndex + 1);
        }
        std::string sourceLine =
            lineIndex < document.lines.size() ? document.lines[lineIndex] : "";
        if (document.horizontalOffset < sourceLine.size())
        {
            sourceLine.erase(0, document.horizontalOffset);
        }
        else
        {
            sourceLine.clear();
        }
        sourceLine = sourceLine.substr(0, textWidth);
        const std::string code = lineNumber.str() + "  " +
                                 (lineIndex == document.cursorLine ? ">" : "|") +
                                 sourceLine;
        terminal.DrawRegion(contentTop + row, 1, code, editorWidth,
                            lineIndex == document.cursorLine ? "\x1b[30;47m" : "\x1b[0m");
        if (showSidebar)
        {
            terminal.DrawRegion(contentTop + row, editorWidth + 1, "|", 1, "\x1b[90m");
        }
    }

    std::size_t fileListRows = 0;
    if (showSidebar)
    {
        const std::size_t panelWidth = width - editorWidth - separatorWidth;
        auto drawSidebarRow = [&](std::size_t row, const std::string& text,
                                  const char* color = "\x1b[0m") {
            terminal.DrawRegion(row, sidebarStart, text, panelWidth, color);
        };
        drawSidebarRow(4, " PROJECT FILES", "\x1b[1;36m");
        fileListRows = visibleRows / 2;
        for (std::size_t index = 0; index < fileListRows; ++index)
        {
            std::string item;
            if (!fileError.empty() && index == 0)
            {
                item = fileError;
            }
            else if (index < files.size())
            {
                std::error_code relativeError;
                const fs::path relative =
                    fs::relative(files[index], document.path.parent_path(), relativeError);
                item = (SameEditorPath(files[index], document.path) ? "> " : "  ") +
                       (relativeError ? files[index].filename().string()
                                      : relative.generic_string());
            }
            else if (index == 0 && files.empty())
            {
                item = "  No .cbase files";
            }
            drawSidebarRow(5 + index, item);
        }

        const std::size_t errorHeader = 5 + fileListRows;
        drawSidebarRow(errorHeader, " VALIDATION",
                       document.validation.diagnostics.empty() && document.validation.checked
                           ? "\x1b[1;32m"
                           : "\x1b[1;33m");
        std::vector<std::string> errors;
        if (!document.validation.checked)
        {
            errors.push_back("Ctrl+S to validate");
        }
        else if (document.validation.diagnostics.empty())
        {
            errors.push_back("No errors");
        }
        else
        {
            errors = SplitLines(document.validation.diagnostics);
        }
        const std::size_t errorRows = height - errorHeader - 2;
        for (std::size_t index = 0; index < errorRows; ++index)
        {
            drawSidebarRow(errorHeader + 1 + index,
                           index < errors.size() ? errors[index] : "",
                           document.validation.checked &&
                                   !document.validation.diagnostics.empty()
                               ? "\x1b[31m"
                               : "\x1b[0m");
        }

        if (sidebarDialog == SidebarDialog::ContextMenu)
        {
            drawSidebarRow(5, "  1  New .cbase file", "\x1b[1;37m");
            drawSidebarRow(6, "  2  New folder", "\x1b[1;37m");
            drawSidebarRow(7, "  3  Delete selected file", "\x1b[1;37m");
            drawSidebarRow(8, "  4  Cancel", "\x1b[1;37m");
            drawSidebarRow(9, "In: " + contextDirectory.string() +
                                      " | click or press 1-4 / Esc",
                           "\x1b[2;37m");
        }
        else if (sidebarDialog == SidebarDialog::NewFile)
        {
            drawSidebarRow(5, "New .cbase file: " + dialogInput, "\x1b[1;37m");
            drawSidebarRow(6, "Enter creates it; Esc cancels", "\x1b[2;37m");
        }
        else if (sidebarDialog == SidebarDialog::NewFolder)
        {
            drawSidebarRow(5, "New folder: " + dialogInput, "\x1b[1;37m");
            drawSidebarRow(6, "Enter creates it; Esc cancels", "\x1b[2;37m");
        }
        else if (sidebarDialog == SidebarDialog::ConfirmDelete)
        {
            drawSidebarRow(5, "Delete " + contextFile.filename().string() + "?", "\x1b[1;31m");
            drawSidebarRow(6, "Y confirms; unsaved edits will be lost", "\x1b[2;37m");
            drawSidebarRow(7, "N or Esc cancels", "\x1b[2;37m");
        }
    }

    terminal.DrawRegion(height - 1, 1, "  " + status, width,
                        status.empty() ? "\x1b[2;37m" : "\x1b[1;33m");
    terminal.DrawRegion(height, 1,
                       "  F1 help   Ctrl+S save   Ctrl+Q quit   "
                       "Arrows/Home/End navigate   Backspace/Delete edit",
                       width, "\x1b[2;37m");

    const std::size_t cursorScreenRow =
        contentTop + (document.cursorLine >= document.firstVisibleLine
                          ? document.cursorLine - document.firstVisibleLine
                          : 0);
    const std::size_t cursorScreenColumn =
        (std::min<std::size_t>)(editorWidth - 1,
                                gutterWidth + document.cursorColumn -
                                    document.horizontalOffset);
    std::cout << "\x1b[" << cursorScreenRow << ';' << (cursorScreenColumn + 1)
              << "H\x1b[?25h" << std::flush;
}

void OpenEditorTab(std::vector<EditorDocument>& documents, std::size_t& activeIndex,
                   const fs::path& path, std::string& status)
{
    for (std::size_t index = 0; index < documents.size(); ++index)
    {
        if (SameEditorPath(documents[index].path, path))
        {
            activeIndex = index;
            status = "Switched to " + path.filename().string();
            return;
        }
    }

    try
    {
        EditorDocument document;
        document.path = fs::absolute(path);
        document.lines = SplitLines(ReadFile(document.path));
        documents.push_back(std::move(document));
        activeIndex = documents.size() - 1;
        status = "Opened " + path.filename().string() + " in a new tab";
    }
    catch (const std::exception& error)
    {
        status = error.what();
    }
}

bool EditVisualSourceFile(const fs::path& path, std::vector<std::string>& lines,
                          TerminalEditorSession& terminal)
{
    terminal.Start();
    EditorDocument initialDocument;
    initialDocument.path = path;
    initialDocument.lines = lines;
    std::vector<EditorDocument> documents{std::move(initialDocument)};
    std::size_t activeIndex = 0;
    bool confirmDiscard = false;
    std::string status = "Ready";
    std::vector<std::pair<std::size_t, std::size_t>> tabHitAreas;
    std::vector<fs::path> projectFiles;
    std::string projectFileError;
    SidebarDialog sidebarDialog = SidebarDialog::None;
    std::string dialogInput;
    fs::path contextDirectory = path.parent_path();
    fs::path contextFile;
    try
    {
        projectFiles = CollectProjectSources(path.parent_path(), path);
    }
    catch (const std::exception& error)
    {
        projectFileError = error.what();
    }

    while (true)
    {
        EditorDocument& document = documents[activeIndex];
        const std::size_t width = (std::max<std::size_t>)(40, terminal.Width());
        const std::size_t height = (std::max<std::size_t>)(13, terminal.Height());
        const bool showSidebar = width >= 90;
        const std::size_t sidebarWidth = showSidebar ? width / 3 : 0;
        const std::size_t editorWidth = width - sidebarWidth - (showSidebar ? 1 : 0);
        const std::size_t visibleRows = height - 6;
        const std::size_t textWidth = editorWidth > 8 ? editorWidth - 8 : 1;
        if (document.cursorLine < document.firstVisibleLine)
        {
            document.firstVisibleLine = document.cursorLine;
        }
        else if (document.cursorLine >= document.firstVisibleLine + visibleRows)
        {
            document.firstVisibleLine = document.cursorLine - visibleRows + 1;
        }
        if (document.cursorColumn < document.horizontalOffset)
        {
            document.horizontalOffset = document.cursorColumn;
        }
        else if (document.cursorColumn >= document.horizontalOffset + textWidth)
        {
            document.horizontalOffset = document.cursorColumn - textWidth + 1;
        }

        DrawEditorFrame(terminal, documents, activeIndex,
                        confirmDiscard
                            ? "Unsaved tabs: Ctrl+Q discard, Ctrl+S save active tab, Esc continue"
                            : status,
                        projectFiles, projectFileError, tabHitAreas, sidebarDialog,
                        dialogInput, contextFile, contextDirectory);

        const EditorInput input = terminal.Read();
        if (confirmDiscard && input.key == EditorKey::Escape)
        {
            confirmDiscard = false;
            status = "Quit cancelled";
            continue;
        }
        if (confirmDiscard && input.key == EditorKey::Quit)
        {
            return false;
        }
        if (confirmDiscard && input.key == EditorKey::Character &&
            (input.character == 'y' || input.character == 'Y'))
        {
            return false;
        }
        if (confirmDiscard && input.key == EditorKey::Character &&
            (input.character == 'n' || input.character == 'N'))
        {
            confirmDiscard = false;
            status = "Quit cancelled";
            continue;
        }

        const std::size_t fileListRows = showSidebar ? (visibleRows / 2) : 0;
        const std::size_t fileListStartX = editorWidth + 1;
        const bool inSidebar = showSidebar &&
                               input.x >= static_cast<int>(fileListStartX) &&
                               input.x < static_cast<int>(width);
        if (input.key == EditorKey::ContextClick && inSidebar)
        {
            contextDirectory = path.parent_path();
            contextFile.clear();
            if (input.y >= 4 &&
                static_cast<std::size_t>(input.y) < 4 + fileListRows)
            {
                const std::size_t fileIndex = static_cast<std::size_t>(input.y) - 4;
                if (fileIndex < projectFiles.size())
                {
                    contextFile = projectFiles[fileIndex];
                    contextDirectory = contextFile.parent_path();
                }
            }
            sidebarDialog = SidebarDialog::ContextMenu;
            dialogInput.clear();
            continue;
        }

        if (sidebarDialog != SidebarDialog::None)
        {
            if (sidebarDialog == SidebarDialog::ContextMenu)
            {
                int selectedAction = 0;
                if (input.key == EditorKey::Escape)
                {
                    sidebarDialog = SidebarDialog::None;
                }
                else if (input.key == EditorKey::Mouse && inSidebar &&
                         input.y >= 4 && input.y <= 7)
                {
                    selectedAction = input.y - 3;
                }
                else if (input.key == EditorKey::Character &&
                         input.character >= '1' && input.character <= '4')
                {
                    selectedAction = input.character - '0';
                }

                if (selectedAction == 1)
                {
                    sidebarDialog = SidebarDialog::NewFile;
                    dialogInput.clear();
                }
                else if (selectedAction == 2)
                {
                    sidebarDialog = SidebarDialog::NewFolder;
                    dialogInput.clear();
                }
                else if (selectedAction == 3)
                {
                    if (contextFile.empty())
                    {
                        status = "Right-click a project file to delete it";
                        sidebarDialog = SidebarDialog::None;
                    }
                    else
                    {
                        sidebarDialog = SidebarDialog::ConfirmDelete;
                    }
                }
                else if (selectedAction == 4)
                {
                    sidebarDialog = SidebarDialog::None;
                }
                continue;
            }

            if (sidebarDialog == SidebarDialog::NewFile ||
                sidebarDialog == SidebarDialog::NewFolder)
            {
                if (input.key == EditorKey::Escape)
                {
                    sidebarDialog = SidebarDialog::None;
                    dialogInput.clear();
                    status = "Create cancelled";
                }
                else if (input.key == EditorKey::Backspace && !dialogInput.empty())
                {
                    dialogInput.pop_back();
                }
                else if (input.key == EditorKey::Character)
                {
                    dialogInput.push_back(input.character);
                }
                else if (input.key == EditorKey::Enter)
                {
                    try
                    {
                        if (dialogInput.empty() || dialogInput == "." ||
                            dialogInput == ".." ||
                            dialogInput.find_first_of("/\\:") != std::string::npos)
                        {
                            throw std::runtime_error(
                                "Enter a name without path separators");
                        }

                        bool createdFolder = false;
                        if (sidebarDialog == SidebarDialog::NewFolder)
                        {
                            const fs::path folderPath = contextDirectory / dialogInput;
                            std::error_code error;
                            const bool created = fs::create_directory(folderPath, error);
                            if (error)
                            {
                                throw std::runtime_error("Cannot create folder: " +
                                                         folderPath.string());
                            }
                            if (!created)
                            {
                                throw std::runtime_error("Folder already exists: " +
                                                         folderPath.string());
                            }
                            status = "Created folder " + folderPath.filename().string();
                            contextDirectory = folderPath;
                            sidebarDialog = SidebarDialog::ContextMenu;
                            createdFolder = true;
                        }
                        else
                        {
                            fs::path filename(dialogInput);
                            if (filename.extension().empty())
                            {
                                filename += ".cbase";
                            }
                            else if (LowercaseExtension(filename) != ".cbase")
                            {
                                throw std::runtime_error(
                                    "New project files must use the .cbase extension");
                            }
                            const fs::path newPath = contextDirectory / filename;
                            std::error_code error;
                            if (fs::exists(newPath, error))
                            {
                                throw std::runtime_error("File already exists: " +
                                                         newPath.string());
                            }
                            if (error)
                            {
                                throw std::runtime_error("Cannot inspect file: " +
                                                         newPath.string());
                            }
                            std::ofstream output(newPath, std::ios::binary);
                            if (!output)
                            {
                                throw std::runtime_error("Cannot create file: " +
                                                         newPath.string());
                            }
                            output.close();
                            if (!output)
                            {
                                throw std::runtime_error("Failed while creating file: " +
                                                         newPath.string());
                            }
                            OpenEditorTab(documents, activeIndex, newPath, status);
                        }

                        projectFiles = CollectProjectSources(path.parent_path(),
                                                             documents[activeIndex].path);
                        projectFileError.clear();
                        if (!createdFolder)
                        {
                            sidebarDialog = SidebarDialog::None;
                        }
                        dialogInput.clear();
                    }
                    catch (const std::exception& error)
                    {
                        status = error.what();
                        sidebarDialog = SidebarDialog::None;
                        dialogInput.clear();
                    }
                }
                continue;
            }

            if (sidebarDialog == SidebarDialog::ConfirmDelete)
            {
                if (input.key == EditorKey::Escape ||
                    (input.key == EditorKey::Character &&
                     (input.character == 'n' || input.character == 'N')))
                {
                    sidebarDialog = SidebarDialog::None;
                    status = "Delete cancelled";
                }
                else if (input.key == EditorKey::Character &&
                         (input.character == 'y' || input.character == 'Y'))
                {
                    try
                    {
                        std::error_code error;
                        const bool removed = fs::remove(contextFile, error);
                        if (error)
                        {
                            throw std::runtime_error("Cannot delete file: " +
                                                     contextFile.string());
                        }
                        if (!removed)
                        {
                            throw std::runtime_error("File no longer exists: " +
                                                     contextFile.string());
                        }

                        bool activeDocumentRemoved = false;
                        for (std::size_t index = 0; index < documents.size();)
                        {
                            if (!SameEditorPath(documents[index].path, contextFile))
                            {
                                if (index < activeIndex)
                                {
                                    --activeIndex;
                                }
                                ++index;
                                continue;
                            }
                            activeDocumentRemoved = activeDocumentRemoved ||
                                                    index == activeIndex;
                            documents.erase(documents.begin() +
                                            static_cast<std::ptrdiff_t>(index));
                        }
                        if (documents.empty())
                        {
                            return false;
                        }
                        if (activeDocumentRemoved)
                        {
                            activeIndex = (std::min)(activeIndex, documents.size() - 1);
                        }

                        status = "Deleted " + contextFile.filename().string();
                        projectFiles = CollectProjectSources(path.parent_path(),
                                                             documents[activeIndex].path);
                        projectFileError.clear();
                        sidebarDialog = SidebarDialog::None;
                    }
                    catch (const std::exception& error)
                    {
                        status = error.what();
                        sidebarDialog = SidebarDialog::None;
                    }
                }
                continue;
            }
        }

        if (input.key == EditorKey::Save)
        {
            document.validation.diagnostics =
                ValidateSourceText(JoinLines(document.lines), document.path);
            document.validation.checked = true;
            if (document.validation.diagnostics.empty())
            {
                WriteFile(document.path, JoinLines(document.lines));
                document.modified = false;
                status = "Saved " + document.path.filename().string();
            }
            else
            {
                status = "Save blocked - fix the validation errors";
            }
            confirmDiscard = false;
            continue;
        }
        if (input.key == EditorKey::Quit)
        {
            const bool hasUnsavedChanges =
                std::any_of(documents.begin(), documents.end(),
                            [](const EditorDocument& tab) { return tab.modified; });
            if (hasUnsavedChanges)
            {
                confirmDiscard = true;
                status.clear();
            }
            else
            {
                return false;
            }
            continue;
        }
        if (input.key == EditorKey::Help)
        {
            status = "Click project files to open tabs; click a tab to switch; Ctrl+S saves.";
            continue;
        }
        if (input.key == EditorKey::Mouse)
        {
            if (input.y == 1)
            {
                for (std::size_t index = 0; index < tabHitAreas.size(); ++index)
                {
                    if (input.x >= static_cast<int>(tabHitAreas[index].first) &&
                        input.x < static_cast<int>(tabHitAreas[index].second))
                    {
                        activeIndex = index;
                        status = "Switched to " + documents[index].path.filename().string();
                        break;
                    }
                }
                continue;
            }

            if (showSidebar && input.x >= static_cast<int>(fileListStartX) &&
                input.y >= 4 &&
                static_cast<std::size_t>(input.y) < 4 + fileListRows)
            {
                const std::size_t fileIndex = static_cast<std::size_t>(input.y) - 4;
                if (fileIndex < projectFiles.size())
                {
                    OpenEditorTab(documents, activeIndex, projectFiles[fileIndex], status);
                }
                continue;
            }

            if (input.y >= 4 &&
                static_cast<std::size_t>(input.y) < 4 + visibleRows &&
                (!showSidebar || input.x < static_cast<int>(editorWidth)))
            {
                document.cursorLine =
                    (std::min)(document.firstVisibleLine +
                                   static_cast<std::size_t>(input.y) - 4,
                               document.lines.size());
                const std::size_t gutterWidth = 8;
                const std::size_t mouseColumn =
                    input.x > static_cast<int>(gutterWidth)
                        ? static_cast<std::size_t>(input.x) - gutterWidth
                        : 0;
                document.cursorColumn = document.horizontalOffset + mouseColumn;
                if (document.cursorLine < document.lines.size())
                {
                    document.cursorColumn =
                        (std::min)(document.cursorColumn,
                                   document.lines[document.cursorLine].size());
                }
                else
                {
                    document.cursorColumn = 0;
                }
                status = "Cursor moved";
            }
            continue;
        }
        if (input.key == EditorKey::Resize)
        {
            terminal.InvalidateFrame();
            continue;
        }
        if (input.key == EditorKey::Up)
        {
            if (document.cursorLine > 0)
            {
                --document.cursorLine;
                document.cursorColumn =
                    (std::min)(document.cursorColumn,
                               document.lines[document.cursorLine].size());
            }
            continue;
        }
        if (input.key == EditorKey::Down)
        {
            if (document.cursorLine < document.lines.size())
            {
                ++document.cursorLine;
                document.cursorColumn =
                    document.cursorLine < document.lines.size()
                        ? (std::min)(document.cursorColumn,
                                     document.lines[document.cursorLine].size())
                        : 0;
            }
            continue;
        }
        if (input.key == EditorKey::Left)
        {
            if (document.cursorColumn > 0)
            {
                --document.cursorColumn;
            }
            else if (document.cursorLine > 0)
            {
                --document.cursorLine;
                document.cursorColumn =
                    document.cursorLine < document.lines.size()
                        ? document.lines[document.cursorLine].size()
                        : 0;
            }
            continue;
        }
        if (input.key == EditorKey::Right)
        {
            if (document.cursorLine < document.lines.size() &&
                document.cursorColumn < document.lines[document.cursorLine].size())
            {
                ++document.cursorColumn;
            }
            else if (document.cursorLine < document.lines.size())
            {
                ++document.cursorLine;
                document.cursorColumn = 0;
            }
            continue;
        }
        if (input.key == EditorKey::Home)
        {
            document.cursorColumn = 0;
            continue;
        }
        if (input.key == EditorKey::End)
        {
            document.cursorColumn =
                document.cursorLine < document.lines.size()
                    ? document.lines[document.cursorLine].size()
                    : 0;
            continue;
        }
        if (input.key == EditorKey::PageUp || input.key == EditorKey::PageDown)
        {
            const std::size_t delta = visibleRows > 1 ? visibleRows - 1 : 1;
            if (input.key == EditorKey::PageUp)
            {
                document.cursorLine =
                    document.cursorLine > delta ? document.cursorLine - delta : 0;
            }
            else
            {
                document.cursorLine =
                    (std::min)(document.cursorLine + delta, document.lines.size());
            }
            document.cursorColumn =
                document.cursorLine < document.lines.size()
                    ? (std::min)(document.cursorColumn,
                                 document.lines[document.cursorLine].size())
                    : 0;
            continue;
        }
        if (input.key == EditorKey::Enter)
        {
            if (document.cursorLine >= document.lines.size())
            {
                document.lines.resize(document.cursorLine + 1);
            }
            const std::string remainder =
                document.lines[document.cursorLine].substr(document.cursorColumn);
            document.lines[document.cursorLine].erase(document.cursorColumn);
            document.lines.insert(
                document.lines.begin() +
                    static_cast<std::ptrdiff_t>(document.cursorLine + 1),
                remainder);
            ++document.cursorLine;
            document.cursorColumn = 0;
            document.modified = true;
            status = "Line inserted";
            continue;
        }
        if (input.key == EditorKey::Character)
        {
            if (document.cursorLine >= document.lines.size())
            {
                document.lines.resize(document.cursorLine + 1);
            }
            document.lines[document.cursorLine].insert(document.cursorColumn, 1,
                                                       input.character);
            ++document.cursorColumn;
            document.modified = true;
            status = "Editing";
            continue;
        }
        if (input.key == EditorKey::Backspace)
        {
            if (document.cursorLine < document.lines.size() &&
                document.cursorColumn > 0)
            {
                document.lines[document.cursorLine].erase(document.cursorColumn - 1, 1);
                --document.cursorColumn;
                document.modified = true;
            }
            else if (document.cursorLine > 0 &&
                     document.cursorLine < document.lines.size())
            {
                document.cursorColumn = document.lines[document.cursorLine - 1].size();
                document.lines[document.cursorLine - 1] +=
                    document.lines[document.cursorLine];
                document.lines.erase(
                    document.lines.begin() +
                    static_cast<std::ptrdiff_t>(document.cursorLine));
                --document.cursorLine;
                document.modified = true;
            }
            status = "Editing";
            continue;
        }
        if (input.key == EditorKey::Delete &&
            document.cursorLine < document.lines.size())
        {
            if (document.cursorColumn < document.lines[document.cursorLine].size())
            {
                document.lines[document.cursorLine].erase(document.cursorColumn, 1);
                document.modified = true;
            }
            else if (document.cursorLine + 1 < document.lines.size())
            {
                document.lines[document.cursorLine] +=
                    document.lines[document.cursorLine + 1];
                document.lines.erase(document.lines.begin() +
                                     static_cast<std::ptrdiff_t>(document.cursorLine + 1));
                document.modified = true;
            }
            status = "Editing";
        }
    }
}

bool EditSourceFile(const fs::path& requestedPath, bool create)
{
    if (LowercaseExtension(requestedPath) != ".cbase")
    {
        throw std::runtime_error("CBase source files must use the .cbase extension");
    }

    std::error_code error;
    const fs::path path = fs::absolute(requestedPath, error);
    if (error)
    {
        throw std::runtime_error("Cannot resolve file path: " + requestedPath.string());
    }
    if (create && fs::exists(path, error))
    {
        throw std::runtime_error("File already exists: " + path.string());
    }
    if (error)
    {
        throw std::runtime_error("Cannot inspect file path: " + path.string());
    }

    std::vector<std::string> lines;
    if (!create)
    {
        lines = SplitLines(ReadFile(path));
    }

    TerminalEditorSession terminal;
    if (terminal.Active())
    {
        return EditVisualSourceFile(path, lines, terminal);
    }

    std::cout << "CBase editor: " << path.string() << "\n"
                 "Type C-- source, or use :help, :show, :insert, :replace, :delete,\n"
                 ":save, or :cancel. Validation runs only when you enter :save;\n"
                 "saving is allowed only when this file passes validation.\n"
                 "Function and block bodies use '[' and ']'.\n";

    const fs::path projectRoot = path.parent_path();
    EditorValidationSnapshot validation;
    TerminalDisplay display;
    display.Clear();
    RenderProjectPanel(projectRoot, path, validation, display);
    while (true)
    {
        std::cout << "Line " << (lines.size() + 1)
                  << " (Enter adds line; :save saves) > " << std::flush;
        std::string input;
        if (!std::getline(std::cin, input))
        {
            return false;
        }

        if (input == ":cancel")
        {
            return false;
        }
        if (input == ":help")
        {
            std::cout << ":show\n:insert <line> <source>\n:replace <line> <source>\n"
                         ":delete <line>\n:save\n:cancel\n"
                         "Function and block bodies use '[' and ']':\n"
                         "import io;\n"
                         "fn main -> int [\n"
                         "    io.println(\"Hello\");\n"
                         "    return 0;\n"
                         "]\n";
            continue;
        }
        if (input == ":show")
        {
            for (std::size_t index = 0; index < lines.size(); ++index)
            {
                std::cout << (index + 1) << " | " << lines[index] << '\n';
            }
            continue;
        }
        if (input == ":save")
        {
            validation.diagnostics = ValidateSourceText(JoinLines(lines), path);
            validation.checked = true;
            display.Clear();
            RenderProjectPanel(projectRoot, path, validation, display);
            if (!validation.diagnostics.empty())
            {
                std::cerr << "Fix this file's errors before saving, or use :cancel.\n";
                continue;
            }
            WriteFile(path, JoinLines(lines));
            std::cout << "Saved " << path.string() << '\n';
            return true;
        }

        std::size_t lineNumber = 0;
        std::string text;
        try
        {
            if (ParseEditorCommand(input, ":insert", lineNumber, text))
            {
                if (lineNumber == 0 || lineNumber > lines.size() + 1)
                {
                    throw std::runtime_error("Insert line is outside the current source");
                }
                lines.insert(lines.begin() + static_cast<std::ptrdiff_t>(lineNumber - 1), text);
            }
            else if (ParseEditorCommand(input, ":replace", lineNumber, text))
            {
                if (lineNumber == 0 || lineNumber > lines.size())
                {
                    throw std::runtime_error("Replace line is outside the current source");
                }
                lines[lineNumber - 1] = text;
            }
            else if (ParseEditorCommand(input, ":delete", lineNumber, text))
            {
                if (lineNumber == 0 || lineNumber > lines.size() || !text.empty())
                {
                    throw std::runtime_error("Delete requires one existing line number");
                }
                lines.erase(lines.begin() + static_cast<std::ptrdiff_t>(lineNumber - 1));
            }
            else if (!input.empty() && input[0] == ':')
            {
                throw std::runtime_error("Unknown editor command; use :help");
            }
            else
            {
                lines.push_back(input);
            }
        }
        catch (const std::exception& error)
        {
            std::cerr << error.what() << '\n';
        }
    }
    }

    void CompileCommand(const std::vector<std::string>& arguments)
    {
        std::vector<fs::path> inputs;
        fs::path outputPath = "cbase_out.cpp";
        for (std::size_t index = 0; index < arguments.size(); ++index)
        {
            const std::string& argument = arguments[index];
            if (argument == "-o" || argument == "--output")
            {
                if (index + 1 >= arguments.size())
                {
                    throw std::runtime_error("Missing output path after " + argument);
                }
                outputPath = arguments[++index];
            }
            else if (!argument.empty() && argument[0] == '-')
            {
                throw std::runtime_error("Unknown compile option: " + argument);
            }
            else
            {
                inputs.emplace_back(argument);
            }
        }
        if (inputs.empty())
        {
            throw std::runtime_error("Compile requires at least one .cbase file or directory");
        }

        std::vector<fs::path> sourceFiles;
        const std::string generated = GenerateCpp(inputs, &sourceFiles);
        std::error_code error;
        const fs::path resolvedOutput = fs::weakly_canonical(outputPath, error);
        if (!error &&
            std::find(sourceFiles.begin(), sourceFiles.end(), resolvedOutput) != sourceFiles.end())
        {
            throw std::runtime_error("Output path cannot overwrite a .cbase source file");
        }
        WriteFile(outputPath, generated);
        std::cout << "Generated " << outputPath.string() << " from "
                  << sourceFiles.size() << " .cbase file(s)\n";
    }

    #ifdef _WIN32
    std::wstring QuoteWindowsArgument(const std::wstring& argument)
    {
        std::wstring quoted = L"\"";
        std::size_t backslashes = 0;
        for (wchar_t character : argument)
        {
            if (character == L'\\')
            {
                ++backslashes;
                continue;
            }
            if (character == L'"')
            {
                quoted.append(backslashes * 2 + 1, L'\\');
                quoted += L'"';
                backslashes = 0;
                continue;
            }
            quoted.append(backslashes, L'\\');
            backslashes = 0;
            quoted += character;
        }
        quoted.append(backslashes * 2, L'\\');
        quoted += L'"';
        return quoted;
    }

    int RunProcess(const fs::path& executable, const std::vector<std::wstring>& arguments,
                   const fs::path& workingDirectory = {})
    {
        std::wstring commandLine = QuoteWindowsArgument(executable.wstring());
        for (const std::wstring& argument : arguments)
        {
            commandLine += L' ';
            commandLine += QuoteWindowsArgument(argument);
        }
        std::vector<wchar_t> mutableCommandLine(commandLine.begin(), commandLine.end());
        mutableCommandLine.push_back(L'\0');

        STARTUPINFOW startupInfo{};
        startupInfo.cb = sizeof(startupInfo);
        PROCESS_INFORMATION processInfo{};
        const std::wstring workingDirectoryString =
            workingDirectory.empty() ? std::wstring{} : workingDirectory.wstring();
        if (!CreateProcessW(executable.c_str(), mutableCommandLine.data(), nullptr, nullptr, FALSE, 0,
                            nullptr,
                            workingDirectory.empty() ? nullptr : workingDirectoryString.c_str(),
                            &startupInfo, &processInfo))
        {
            throw std::runtime_error("Could not start " + executable.string() + " (Windows error " +
                                     std::to_string(GetLastError()) + ")");
        }

        const DWORD waitResult = WaitForSingleObject(processInfo.hProcess, INFINITE);
        if (waitResult != WAIT_OBJECT_0)
        {
            const DWORD error = GetLastError();
            CloseHandle(processInfo.hThread);
            CloseHandle(processInfo.hProcess);
            throw std::runtime_error("Waiting for " + executable.string() +
                                     " failed (Windows error " + std::to_string(error) + ")");
        }
        DWORD exitCode = 1;
        const BOOL gotExitCode = GetExitCodeProcess(processInfo.hProcess, &exitCode);
        CloseHandle(processInfo.hThread);
        CloseHandle(processInfo.hProcess);
        if (!gotExitCode)
        {
            throw std::runtime_error("Could not read the exit code for " + executable.string());
        }
        return static_cast<int>(exitCode);
    }

    fs::path FindVSCodeExecutable()
    {
        std::vector<fs::path> candidates;
        const wchar_t* localAppData = _wgetenv(L"LOCALAPPDATA");
        const wchar_t* programFiles = _wgetenv(L"ProgramW6432");
        const wchar_t* programFilesX86 = _wgetenv(L"ProgramFiles(x86)");
        if (localAppData != nullptr)
        {
            candidates.emplace_back(fs::path(localAppData) / "Programs" / "Microsoft VS Code" /
                                    "Code.exe");
        }
        if (programFiles != nullptr)
        {
            candidates.emplace_back(fs::path(programFiles) / "Microsoft VS Code" / "Code.exe");
        }
        if (programFilesX86 != nullptr)
        {
            candidates.emplace_back(fs::path(programFilesX86) / "Microsoft VS Code" / "Code.exe");
        }
        for (const fs::path& candidate : candidates)
        {
            if (fs::is_regular_file(candidate))
            {
                return candidate;
            }
        }

        std::vector<wchar_t> found(32768);
        const DWORD length = SearchPathW(nullptr, L"Code.exe", nullptr,
                                         static_cast<DWORD>(found.size()), found.data(), nullptr);
        if (length != 0 && length < found.size())
        {
            return fs::path(std::wstring(found.data(), length));
        }
        return {};
    }

    void OpenVSCode(const fs::path& requestedDirectory, const fs::path& executable)
    {
        std::error_code error;
        const fs::path directory = fs::absolute(requestedDirectory, error);
        if (error || !fs::is_directory(directory, error) || error)
        {
            throw std::runtime_error("Cannot open VS Code for a missing or unreadable directory: " +
                                     requestedDirectory.string());
        }

        std::wstring commandLine = QuoteWindowsArgument(executable.wstring()) + L" --new-window " +
                                   QuoteWindowsArgument(directory.wstring());
        std::vector<wchar_t> mutableCommandLine(commandLine.begin(), commandLine.end());
        mutableCommandLine.push_back(L'\0');

        STARTUPINFOW startupInfo{};
        startupInfo.cb = sizeof(startupInfo);
        PROCESS_INFORMATION processInfo{};
        const std::wstring workingDirectory = directory.wstring();
        if (!CreateProcessW(executable.c_str(), mutableCommandLine.data(), nullptr, nullptr, FALSE, 0,
                            nullptr, workingDirectory.c_str(), &startupInfo, &processInfo))
        {
            throw std::runtime_error("Could not start VS Code (Windows error " +
                                     std::to_string(GetLastError()) + ")");
        }
        CloseHandle(processInfo.hThread);
        CloseHandle(processInfo.hProcess);
    }

    void OpenVSCode(const fs::path& requestedDirectory)
    {
        const fs::path executable = FindVSCodeExecutable();
        if (executable.empty())
        {
            throw std::runtime_error(
                "Visual Studio Code was not found. Install VS Code or add Code.exe to PATH.");
        }
        OpenVSCode(requestedDirectory, executable);
    }

    bool OpenVSCodeIfAvailable(const fs::path& requestedDirectory)
    {
        const fs::path executable = FindVSCodeExecutable();
        if (executable.empty())
        {
            return false;
        }
        OpenVSCode(requestedDirectory, executable);
        return true;
    }

    fs::path FindCMakeExecutable()
    {
        std::vector<fs::path> roots;
        const wchar_t* programFilesX86 = _wgetenv(L"ProgramFiles(x86)");
        const wchar_t* programFiles = _wgetenv(L"ProgramW6432");
        if (programFilesX86 != nullptr)
        {
            roots.emplace_back(fs::path(programFilesX86) / "Microsoft Visual Studio");
            roots.emplace_back(fs::path(programFilesX86) / "CMake" / "bin" / "cmake.exe");
        }
        if (programFiles != nullptr)
        {
            roots.emplace_back(fs::path(programFiles) / "Microsoft Visual Studio");
            roots.emplace_back(fs::path(programFiles) / "CMake" / "bin" / "cmake.exe");
        }

        for (const fs::path& root : roots)
        {
            if (root.filename() == "cmake.exe" && fs::is_regular_file(root))
            {
                return root;
            }
            std::error_code error;
            if (!fs::is_directory(root, error))
            {
                continue;
            }
            for (fs::directory_iterator year(root, error), end; !error && year != end;
                 year.increment(error))
            {
                for (fs::directory_iterator instance(year->path(), error), instanceEnd;
                     !error && instance != instanceEnd; instance.increment(error))
                {
                    const fs::path candidate =
                        instance->path() / "Common7" / "IDE" / "CommonExtensions" / "Microsoft" /
                        "CMake" / "CMake" / "bin" / "cmake.exe";
                    if (fs::is_regular_file(candidate, error) && !error)
                    {
                        return candidate;
                    }
                    error.clear();
                }
                error.clear();
            }
        }

        std::vector<wchar_t> found(32768);
        const DWORD length = SearchPathW(nullptr, L"cmake.exe", nullptr,
                                         static_cast<DWORD>(found.size()), found.data(), nullptr);
        if (length != 0 && length < found.size())
        {
            return fs::path(std::wstring(found.data(), length));
        }
        throw std::runtime_error("CMake was not found. Install CMake to use 'cbase run'.");
    }

    fs::path RuntimeHeaderDirectory()
    {
        std::vector<wchar_t> executablePath(32768);
        const DWORD length = GetModuleFileNameW(nullptr, executablePath.data(),
                                                static_cast<DWORD>(executablePath.size()));
        if (length == 0 || length >= executablePath.size())
        {
            throw std::runtime_error("Could not resolve the CBase executable path");
        }
        const fs::path directory =
            fs::path(std::wstring(executablePath.data(), length)).parent_path();
        if (!fs::is_regular_file(directory / "CBaseRuntime.h"))
        {
            throw std::runtime_error("CBaseRuntime.h must be next to cbase.exe to use 'cbase run'");
        }
        return directory;
    }

    std::string EscapeCMakeString(const std::string& value)
    {
        std::string escaped;
        for (char character : value)
        {
            if (character == '"' || character == '\\')
            {
                escaped += '\\';
            }
            if (character == ';')
            {
                escaped += '\\';
            }
            escaped += character == '\\' ? '/' : character;
        }
        return escaped;
    }

    class TemporaryDirectory
    {
      public:
        TemporaryDirectory()
        {
            std::error_code error;
            const wchar_t* localAppData = _wgetenv(L"LOCALAPPDATA");
            const fs::path temporaryRoot = localAppData != nullptr
                                               ? fs::path(localAppData) / "CBase" / "Run"
                                               : fs::temp_directory_path(error);
            if (error || temporaryRoot.empty())
            {
                throw std::runtime_error("Cannot locate a temporary CBase run directory");
            }
            const auto nonce = std::chrono::steady_clock::now().time_since_epoch().count();
            path_ = temporaryRoot / ("cbase-run-" + std::to_string(GetCurrentProcessId()) + "-" +
                                     std::to_string(nonce));
            if (!fs::create_directories(path_, error) || error)
            {
                throw std::runtime_error("Cannot create a temporary run directory");
            }
        }

        ~TemporaryDirectory()
        {
            std::error_code error;
            fs::remove_all(path_, error);
        }

        const fs::path& Path() const
        {
            return path_;
        }

      private:
        fs::path path_;
    };

    int RunCommand(const std::vector<std::string>& arguments)
    {
        if (arguments.empty())
        {
            throw std::runtime_error("Run requires at least one .cbase file or directory");
        }
        std::vector<fs::path> inputs;
        for (const std::string& argument : arguments)
        {
            if (!argument.empty() && argument[0] == '-')
            {
                throw std::runtime_error("Run does not accept compiler options: " + argument);
            }
            inputs.emplace_back(argument);
        }

        const std::string generated = GenerateCpp(inputs);
        const fs::path runtimeDirectory = RuntimeHeaderDirectory();
        TemporaryDirectory temporary;
        const fs::path sourcePath = temporary.Path() / "program.cpp";
        const fs::path buildDirectory = temporary.Path() / "build";
        WriteFile(sourcePath, generated);

        const std::string cmakeLists =
            "cmake_minimum_required(VERSION 3.16)\n"
            "project(CBaseProgram LANGUAGES CXX)\n"
            "add_executable(cbase_program \"program.cpp\")\n"
            "target_compile_features(cbase_program PRIVATE cxx_std_17)\n"
            "target_include_directories(cbase_program PRIVATE \"" +
            EscapeCMakeString(runtimeDirectory.generic_string()) + "\")\n";
        WriteFile(temporary.Path() / "CMakeLists.txt", cmakeLists);

        const fs::path cmake = FindCMakeExecutable();
        int status = RunProcess(cmake, {L"-S", temporary.Path().wstring(), L"-B",
                                        buildDirectory.wstring()});
        if (status != 0)
        {
            throw std::runtime_error("C++ configuration failed with exit code " +
                                     std::to_string(status));
        }
        status = RunProcess(cmake, {L"--build", buildDirectory.wstring(), L"--config", L"Release"});
        if (status != 0)
        {
            throw std::runtime_error("C++ build failed with exit code " + std::to_string(status));
        }

        fs::path executable = buildDirectory / "Release" / "cbase_program.exe";
        if (!fs::is_regular_file(executable))
        {
            executable = buildDirectory / "cbase_program.exe";
        }
        if (!fs::is_regular_file(executable))
        {
            throw std::runtime_error("C++ build succeeded but the program executable was not found");
        }
        return RunProcess(executable, {}, temporary.Path());
    }
    #else
    int RunCommand(const std::vector<std::string>&)
    {
        throw std::runtime_error("'cbase run' is currently supported on Windows only");
    }

    void OpenVSCode(const fs::path&)
    {
        throw std::runtime_error("'cbase vscode' is currently supported on Windows only");
    }

    bool OpenVSCodeIfAvailable(const fs::path&)
    {
        return false;
    }
    #endif

    std::vector<std::string> SplitCommandLine(const std::string& line)
    {
        std::vector<std::string> arguments;
        std::string current;
        bool quoted = false;
        for (char character : line)
        {
            if (character == '"')
            {
                quoted = !quoted;
            }
            else if (std::isspace(static_cast<unsigned char>(character)) && !quoted)
            {
                if (!current.empty())
                {
                    arguments.push_back(current);
                    current.clear();
                }
            }
            else
            {
                current += character;
            }
        }
        if (quoted)
        {
            throw std::runtime_error("Unclosed double quote in command");
        }
        if (!current.empty())
        {
            arguments.push_back(current);
        }
        return arguments;
    }

    bool DispatchCommand(const std::vector<std::string>& arguments)
    {
        if (arguments.empty())
        {
            return true;
        }
        const std::string& command = arguments.front();
        if (command == "exit" || command == "quit")
        {
            return false;
        }
        if (command == "help" || command == "--help")
        {
            PrintUsage();
        }
        else if (command == "--version" || command == "version" ||
                 (command == "--" && arguments.size() == 2 && arguments[1] == "version"))
        {
            if (command != "--" && arguments.size() != 1)
            {
                throw std::runtime_error("Usage: cbase --version");
            }
            PrintVersion();
        }
        else if (command == "create" || command == "edit")
        {
            if (arguments.size() != 2)
            {
                throw std::runtime_error("Usage: cbase " + command + " <file.cbase>");
            }
            EditSourceFile(arguments[1], command == "create");
        }
        else if (command == "compile")
        {
            CompileCommand(std::vector<std::string>(arguments.begin() + 1, arguments.end()));
        }
        else if (command == "run")
        {
            const int status =
                RunCommand(std::vector<std::string>(arguments.begin() + 1, arguments.end()));
            std::cout << "Program exited with code " << status << '\n';
        }
        else if (command == "vscode")
        {
            if (arguments.size() > 2)
            {
                throw std::runtime_error("Usage: cbase vscode [directory]");
            }
            OpenVSCode(arguments.size() == 2 ? fs::path(arguments[1]) : fs::current_path());
        }
        else
        {
            throw std::runtime_error("Unknown CBase command: " + command);
        }
        return true;
    }

    int InteractivePrompt()
    {
        std::cout << "CBase command prompt. Type 'help' for commands; 'exit' to close.\n";
        std::string line;
        while (true)
        {
            std::cout << "CBase> " << std::flush;
            if (!std::getline(std::cin, line))
            {
                return 0;
            }
            try
            {
                if (!DispatchCommand(SplitCommandLine(line)))
                {
                    return 0;
                }
            }
            catch (const std::exception& error)
            {
                std::cerr << "CBase: " << error.what() << '\n';
            }
        }
    }
}

int main(int argc, char* argv[])
{
    try
    {
        if (argc == 1)
        {
            if (OpenVSCodeIfAvailable(fs::current_path()))
            {
                return 0;
            }
            return InteractivePrompt();
        }

        std::vector<std::string> arguments;
        for (int index = 1; index < argc; ++index)
        {
            arguments.emplace_back(argv[index]);
        }
        if (arguments.size() == 1)
        {
            std::error_code error;
            if (fs::is_directory(arguments.front(), error) && !error)
            {
                OpenVSCode(arguments.front());
                return 0;
            }
        }
        DispatchCommand(arguments);
        return 0;
    }
    catch (const std::exception& error)
    {
        std::cerr << "CBase compiler: " << error.what() << '\n';
        return 1;
    }
}
