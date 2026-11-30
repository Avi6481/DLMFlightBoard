#include "Common.hpp"
#include "Csv.h"

namespace Csv
{
    std::string Field(const std::string& s)
    {
        if (s.find_first_of(",\"\n") == std::string::npos)
            return s;
        std::string out = "\"";
        for (char c : s)
            out += (c == '"') ? std::string("\"\"") : std::string(1, c);
        return out + "\"";
    }

    std::vector<std::string> Split(const std::string& line)
    {
        std::vector<std::string> out;
        std::string cur;
        bool quoted = false;
        for (size_t i = 0; i < line.size(); ++i)
        {
            char c = line[i];
            if (quoted)
            {
                if (c == '"' && i + 1 < line.size() && line[i + 1] == '"')
                {
                    cur += '"';
                    ++i;
                }
                else if (c == '"')
                    quoted = false;
                else
                    cur += c;
            }
            else if (c == '"')
                quoted = true;
            else if (c == ',')
            {
                out.push_back(cur);
                cur.clear();
            }
            else if (c != '\r')
                cur += c;
        }
        out.push_back(cur);
        return out;
    }
}
