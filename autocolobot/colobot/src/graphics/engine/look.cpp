// Autocolobot look settings. See look.h.

#include "graphics/engine/look.h"

#include <cstdlib>
#include <map>

namespace Gfx
{
namespace
{
std::map<std::string, float>& Values()
{
    static std::map<std::string, float> values;
    static bool loaded = false;
    if (!loaded)
    {
        loaded = true;
        const char* level = getenv("COLOBOT_LOOK");
        if (level != nullptr && *level != 0) values["look"] = static_cast<float>(atof(level));
        const char* set = getenv("COLOBOT_LOOKSET");
        std::string s = (set != nullptr) ? set : "";
        size_t pos = 0;
        while (pos < s.size())
        {
            size_t end = s.find(',', pos);
            if (end == std::string::npos) end = s.size();
            size_t eq = s.find('=', pos);
            if (eq != std::string::npos && eq < end)
                values[s.substr(pos, eq - pos)] = static_cast<float>(atof(s.substr(eq + 1, end - eq - 1).c_str()));
            pos = end + 1;
        }
    }
    return values;
}
}

float LookGet(const std::string& name, float def)
{
    auto& v = Values();
    auto it = v.find(name);
    return it != v.end() ? it->second : def;
}

void LookSet(const std::string& name, float value)
{
    Values()[name] = value;
}
}
