#pragma once

namespace Features::Flights
{
    std::wstring FormatAltitude(double ft);
    std::wstring FormatIdent(const std::string& ident); // "PAG4330" -> "PAG 4330"
    std::wstring AircraftName(const std::string& icaoType);
    std::wstring TitleCase(const std::wstring& s);
}
