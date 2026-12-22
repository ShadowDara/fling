#include "fling.hpp"

#include <optional>
#include <vector>

#ifdef __unix__
#include <cerrno>
#include <cstdio>
#include <cstring>
#include <termios.h>
#include <unistd.h>
#endif

// fling c++


using namespace fling;
using namespace fling::ast;
using namespace fling::lexer;
using namespace fling::parser;
using namespace fling::runtime;
using namespace fling::runtime::envirment;

using namespace std;

#ifdef __unix__
namespace {

class RawTerminal {
public:
    RawTerminal()
        : enabled_(isatty(STDIN_FILENO) != 0)
    {
        if (!enabled_)
            return;

        if (tcgetattr(STDIN_FILENO, &original_) != 0)
        {
            enabled_ = false;
            return;
        }

        termios raw = original_;
        raw.c_iflag &= static_cast<tcflag_t>(~ICRNL);
        raw.c_lflag &= static_cast<tcflag_t>(~(ICANON | ECHO));
        raw.c_cc[VMIN] = 1;
        raw.c_cc[VTIME] = 0;
        if (tcsetattr(STDIN_FILENO, TCSAFLUSH, &raw) != 0)
            enabled_ = false;
    }

    ~RawTerminal()
    {
        restore();
    }

    RawTerminal(const RawTerminal&) = delete;
    RawTerminal& operator=(const RawTerminal&) = delete;

    bool enabled() const { return enabled_; }

    void restore()
    {
        if (enabled_)
        {
            tcsetattr(STDIN_FILENO, TCSANOW, &original_);
            enabled_ = false;
        }
    }

private:
    termios original_{};
    bool enabled_;
};

size_t replLineCount(const std::string& line)
{
    size_t count = 1;
    for (char c : line)
    {
        if (c == '\n')
            count++;
    }
    return count;
}

size_t replCursorRow(const std::string& line, size_t cursor)
{
    size_t row = 0;
    for (size_t i = 0; i < cursor; ++i)
    {
        if (line[i] == '\n')
            row++;
    }
    return row;
}

void redrawReplLine(const std::string& prompt,
                    const std::string& continuationPrompt,
                    size_t oldCursorRow,
                    size_t oldLineCount,
                    const std::string& line,
                    size_t cursor)
{
    if (oldCursorRow > 0)
        std::cout << "\033[" << oldCursorRow << 'A';

    std::cout << '\r';
    for (size_t i = 0; i < oldLineCount; ++i)
    {
        std::cout << "\033[2K\r";
        if (i + 1 < oldLineCount)
            std::cout << "\033[1B";
    }
    if (oldLineCount > 1)
        std::cout << "\033[" << (oldLineCount - 1) << 'A';

    std::cout << '\r' << prompt;
    for (char c : line)
    {
        if (c == '\n')
            std::cout << '\n' << continuationPrompt;
        else
            std::cout << c;
    }

    size_t cursorRow = replCursorRow(line, cursor);
    size_t linesAfterCursor = replLineCount(line) - cursorRow - 1;
    if (linesAfterCursor > 0)
        std::cout << "\033[" << linesAfterCursor << 'A';

    std::cout << '\r';
    size_t lineStart =
        cursor == 0 ? std::string::npos : line.rfind('\n', cursor - 1);
    size_t cursorColumn = cursor - (lineStart == std::string::npos ? 0 : lineStart + 1);
    size_t cursorIndent = cursorRow == 0 ? prompt.size() : continuationPrompt.size();
    if (cursorIndent + cursorColumn > 0)
        std::cout << "\033[" << (cursorIndent + cursorColumn) << 'C';

    std::cout.flush();
}

std::optional<std::string> readReplLine(const std::string& prompt,
                                        std::vector<std::string>& history)
{
    RawTerminal terminal;
    if (!terminal.enabled())
        return std::nullopt;

    std::string line;
    std::string draft;
    size_t cursor = 0;
    size_t historyIndex = history.size();

    std::cout << prompt << std::flush;

    for (;;)
    {
        char c;
        ssize_t count = read(STDIN_FILENO, &c, 1);
        if (count < 0)
        {
            if (errno == EINTR)
                continue;
            return std::nullopt;
        }
        if (count == 0)
            return std::nullopt;

        if (c == '\r')
        {
            std::cout << '\n';
            terminal.restore();
            if (!line.empty())
                history.push_back(line);
            return line;
        }

        if (c == '\n')
        {
            line.insert(cursor, 1, '\n');
            cursor++;
            std::cout << '\n' << "... " << std::flush;
            continue;
        }

        if (c == 0x04)
        {
            if (line.empty())
            {
                std::cout << '\n';
                terminal.restore();
                return std::nullopt;
            }
            continue;
        }

        if (c == 0x03)
        {
            size_t oldCursorRow = replCursorRow(line, cursor);
            size_t oldLineCount = replLineCount(line);
            line.clear();
            cursor = 0;
            historyIndex = history.size();
            redrawReplLine(prompt, "... ", oldCursorRow, oldLineCount, line, cursor);
            continue;
        }

        if (c == 0x0c)
        {
            redrawReplLine(prompt, "... ", replCursorRow(line, cursor),
                           replLineCount(line), line, cursor);
            continue;
        }

        if (c == 127 || c == 8)
        {
            if (cursor > 0)
            {
                size_t oldCursorRow = replCursorRow(line, cursor);
                size_t oldLineCount = replLineCount(line);
                line.erase(cursor - 1, 1);
                cursor--;
                redrawReplLine(prompt, "... ", oldCursorRow, oldLineCount, line, cursor);
            }
            continue;
        }

        if (c == 27)
        {
            char sequence[3];
            if (read(STDIN_FILENO, &sequence[0], 1) != 1)
                continue;

            if (sequence[0] == 'O')
            {
                if (read(STDIN_FILENO, &sequence[1], 1) == 1 &&
                    sequence[1] == 'M')
                {
                    line.insert(cursor, 1, '\n');
                    cursor++;
                    std::cout << '\n' << "... " << std::flush;
                }
                continue;
            }

            if (sequence[0] == '[')
            {
                if (read(STDIN_FILENO, &sequence[1], 1) != 1)
                    continue;

                if (sequence[1] == 'D')
                {
                    if (cursor > 0)
                    {
                        size_t oldCursorRow = replCursorRow(line, cursor);
                        size_t oldLineCount = replLineCount(line);
                        cursor--;
                        redrawReplLine(prompt, "... ", oldCursorRow, oldLineCount,
                                       line, cursor);
                    }
                }
                else if (sequence[1] == 'C')
                {
                    if (cursor < line.size())
                    {
                        size_t oldCursorRow = replCursorRow(line, cursor);
                        size_t oldLineCount = replLineCount(line);
                        cursor++;
                        redrawReplLine(prompt, "... ", oldCursorRow, oldLineCount,
                                       line, cursor);
                    }
                }
                else if (sequence[1] == 'A')
                {
                    if (!history.empty() && historyIndex > 0)
                    {
                        size_t oldCursorRow = replCursorRow(line, cursor);
                        size_t oldLineCount = replLineCount(line);
                        if (historyIndex == history.size())
                            draft = line;
                        historyIndex--;
                        line = history[historyIndex];
                        cursor = line.size();
                        redrawReplLine(prompt, "... ", oldCursorRow, oldLineCount,
                                       line, cursor);
                    }
                }
                else if (sequence[1] == 'B')
                {
                    if (historyIndex < history.size())
                    {
                        size_t oldCursorRow = replCursorRow(line, cursor);
                        size_t oldLineCount = replLineCount(line);
                        historyIndex++;
                        if (historyIndex == history.size())
                            line = draft;
                        else
                            line = history[historyIndex];
                        cursor = line.size();
                        redrawReplLine(prompt, "... ", oldCursorRow, oldLineCount,
                                       line, cursor);
                    }
                }
                else if (sequence[1] == 'H')
                {
                    size_t oldCursorRow = replCursorRow(line, cursor);
                    size_t oldLineCount = replLineCount(line);
                    cursor = 0;
                    redrawReplLine(prompt, "... ", oldCursorRow, oldLineCount,
                                   line, cursor);
                }
                else if (sequence[1] == 'F')
                {
                    size_t oldCursorRow = replCursorRow(line, cursor);
                    size_t oldLineCount = replLineCount(line);
                    cursor = line.size();
                    redrawReplLine(prompt, "... ", oldCursorRow, oldLineCount,
                                   line, cursor);
                }
                else if (sequence[1] == '3')
                {
                    if (read(STDIN_FILENO, &sequence[2], 1) == 1 &&
                        sequence[2] == '~' && cursor < line.size())
                    {
                        size_t oldCursorRow = replCursorRow(line, cursor);
                        size_t oldLineCount = replLineCount(line);
                        line.erase(cursor, 1);
                        redrawReplLine(prompt, "... ", oldCursorRow, oldLineCount,
                                       line, cursor);
                    }
                }
            }
            continue;
        }

        if (c >= 32 && c <= 126)
        {
            size_t oldCursorRow = replCursorRow(line, cursor);
            size_t oldLineCount = replLineCount(line);
            line.insert(cursor, 1, c);
            cursor++;
            redrawReplLine(prompt, "... ", oldCursorRow, oldLineCount, line, cursor);
        }
    }
}
}
#endif

void fling::reportError(const std::exception& e)
{
    if (auto se = dynamic_cast<const SyntaxError*>(&e))
    {
        std::cerr << "SyntaxError";
        if (se->line > 0)
        {
            std::cerr << " (Zeile " << se->line << ", Spalte " << se->column << ")";
        }
        std::cerr << ": " << se->what() << std::endl;
    }
    else if (auto re = dynamic_cast<const RuntimeError*>(&e))
    {
        std::cerr << "RuntimeError: " << re->what() << std::endl;
    }
    else
    {
        std::cerr << "Error: " << e.what() << std::endl;
    }
}

// Function to run a File
bool fling::runFile(const std::string& filename)
{
    return fling::runFile(filename, {});
}

bool fling::runFile(const std::string& filename,
                    const std::vector<std::string>& arguments)
{
    std::ifstream file{ filename };
    if (!file)
    {
        std::cerr << "Could not open file: " << filename << "\n";
        return false;
    }

    std::string content(
        (std::istreambuf_iterator<char>(file)), std::istreambuf_iterator<char>()
    );

    try
    {
        auto env = std::make_shared<Environment>(nullptr);
        env->arguments = arguments;
        runCodeInEnvirment(content, env);
    }
    catch (const std::exception& e)
    {
        reportError(e);
        return false;
    }
    return true;
}


void fling::runREPL()
{
    std::string source;
    std::vector<std::string> history;

    // Parser for the source
    Parser parser;

    // Define the Envirment for the Language
    auto env = std::make_shared<Environment>(nullptr);
    // envirment::setupStandardEnvironment(*env);

    Program program = parser.produceAST("import(\"@base\")");
    evaluate(program, env);

    // Bei EOF (oder Lesefehler) beenden statt endlos zu laufen
    for (;;)
    {
        std::optional<std::string> line;

#ifdef __unix__
        if (isatty(STDIN_FILENO))
            line = readReplLine("fling> ", history);
        else
        {
            std::cout << "fling> " << std::flush;
            std::string fallback;
            if (!std::getline(std::cin, fallback))
                break;
            line = fallback;
        }
#else
        std::cout << "fling> " << std::flush;
        std::string fallback;
        if (!std::getline(std::cin, fallback))
            break;
        line = fallback;
#endif

        if (!line)
            break;

        source = *line;

        try
        {
            auto start = std::chrono::high_resolution_clock::now();

            // Produce AST from source Code
            Program program = parser.produceAST(source);

            RuntimeVal result = evaluate(program, env);

            auto end = std::chrono::high_resolution_clock::now();

            auto duration = std::chrono::duration_cast<std::chrono::milliseconds>(end - start);

            cout << result.toString() << " evaluation took " << duration.count() << " ms" << endl;
        }
        catch (const std::exception& e)
        {
            reportError(e);
            continue;
        }
    }
}


// Function to run Code (throws on SyntaxError / RuntimeError)
void fling::runCodeThrowing(const std::string& code)
{
    Parser parser;
    auto env = std::make_shared<Environment>(nullptr);
    // envirment::setupStandardEnvironment(*env);

    Program program = parser.produceAST(code);
    auto result = evaluate(program, env);
    (void)result;
}

// Function to run Code (catches errors)
bool fling::runCode(const std::string& code)
{
    try
    {
        runCodeThrowing(code);
    }
    catch (const std::exception& e)
    {
        reportError(e);
        return false;
    }
    return true;
}

std::shared_ptr<Environment> fling::createEnvirment()
{
    auto env = std::make_shared<Environment>(nullptr);
    
    return std::move(env);
}

void fling::runCodeInEnvirment(const std::string& code, std::shared_ptr<Environment> env)
{
    Parser parser;
    Program program = parser.produceAST(code);
    //std::cout << "Print Program: " << program.toString() << "\n";
    auto result = evaluate(program, env);
    //std::cout << result.toString() << "\n";
}
