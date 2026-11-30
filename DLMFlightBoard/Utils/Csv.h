#pragma once

namespace Csv
{
    std::string Field(const std::string& s); // quoted when it holds a comma, a quote or a line break
    std::vector<std::string> Split(const std::string& line);
}
