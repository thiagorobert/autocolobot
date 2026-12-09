// cbotcheck: compile CBOT programs offline with the game's own CBOT library (libCBot.so) and the
// game's compile-time signatures (generated from scriptfunc.cpp by gen_inc.py). It never starts the
// game. All files are compiled in one process, like programs of one level (public functions and
// classes share one namespace there too).
//
// usage: cbotcheck <file.txt>...         compile only; exit status 0 = all compiled
//        cbotcheck --run <file.txt>      compile, then run every NON-method "extern void Name()" (language
//                                        semantics tests; game functions are stubs, message() prints)
#include <fstream>
#include <iostream>
#include <memory>
#include <sstream>
#include <string>
#include <vector>

#include "CBot/CBot.h"
#include "CBot/stdlib/Compilation.h"

using namespace CBot;

// message() prints in --run mode (all other game functions are no-op stubs returning 0)
static bool rMessagePrint(CBotVar* var, CBotVar* result, int& ex, void*)
{
    ex = 0;
    std::cout << "  message: " << var->GetValString() << "\n";
    if (result) result->SetValInt(0);
    return true;
}

#include "gen_defs.inc"

int main(int argc, char* argv[])
{
    CBotProgram::SetTimer(100);
    CBotProgram::Init();
    RegisterAll();

    bool run = false;
    int first = 1;
    if (argc > 1 && std::string(argv[1]) == "--run") { run = true; first = 2; }
    int failed = 0;
    std::vector<std::unique_ptr<CBotProgram>> keep;   // keep programs alive (public symbols)
    for (int i = first; i < argc; i++)
    {
        std::ifstream in(argv[i]);
        if (!in) { std::cout << argv[i] << ": cannot open\n"; failed++; continue; }
        std::stringstream ss; ss << in.rdbuf();
        std::string code = ss.str();

        std::vector<std::string> externs;
        std::unique_ptr<CBotProgram> prog{new CBotProgram(nullptr)};
        if (!prog->Compile(code, externs, nullptr))
        {
            CBotError err; int start = 0, end = 0;
            prog->GetError(err, start, end);
            int line = 1, col = 1;
            for (int k = 0; k < start && k < static_cast<int>(code.size()); k++)
            {
                if (code[k] == '\n') { line++; col = 1; } else col++;
            }
            size_t ls = code.rfind('\n', start > 0 ? start - 1 : 0);
            ls = (ls == std::string::npos) ? 0 : ls + 1;
            size_t le = code.find('\n', start);
            std::cout << argv[i] << ":" << line << ":" << col << ": error " << static_cast<int>(err)
                      << " " << ErrName(static_cast<int>(err)) << "\n    "
                      << code.substr(ls, le == std::string::npos ? std::string::npos : le - ls) << "\n    "
                      << std::string(start - ls, ' ') << "^\n";
            failed++;
        }
        else
        {
            std::cout << argv[i] << ": OK, extern:";
            for (auto& e : externs) std::cout << " " << e;
            std::cout << "\n";
            if (run)
            {
                for (auto& e : externs)
                {
                    if (!prog->Start(e)) { std::cout << "  cannot start " << e << " (object:: methods need an object)\n"; continue; }
                    int guard = 0;
                    while (!prog->Run(nullptr) && ++guard < 1000000) {}
                    CBotError err; int s1 = 0, s2 = 0;
                    prog->GetError(err, s1, s2);
                    if (err != 0) { std::cout << "  RUNTIME ERROR " << static_cast<int>(err) << " at " << s1 << ": " << code.substr(s1, s2 - s1) << "\n"; failed++; }
                    else std::cout << "  " << e << " finished\n";
                }
            }
            keep.push_back(std::move(prog));
        }
    }
    return failed == 0 ? 0 : 1;
}
