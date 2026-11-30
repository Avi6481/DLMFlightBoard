#pragma once
#include "Aircraft.h"

namespace Features::Flights
{
    bool ParseAdsbJson(const std::string& body, double now, std::vector<Aircraft>& out, std::string* err);
}
