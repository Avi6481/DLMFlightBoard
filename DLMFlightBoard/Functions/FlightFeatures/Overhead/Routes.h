#pragma once

// Airline and route for airliners passing overhead (api.adsbdb.com, free).
namespace Features::Flights::Routes
{
    bool IsAirlineCallsign(const std::string& cs); // e.g. ACA870, WJA2214

    void Start();
    void Stop();
    // Non-blocking: true when known; otherwise queues a lookup.
    bool Lookup(const std::string& callsign, std::wstring& airline, std::wstring& route);
    void ResolveNow(const std::string& callsign); // blocking (screenshots)
    void Seed(const std::string& callsign, const std::wstring& airline, const std::wstring& route);
}
