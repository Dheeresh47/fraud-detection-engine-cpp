#include "csv_reader.h"
#include <array>
#include <charconv>
#include <string>

namespace fraud
{
namespace
{
template <typename Number> bool parse(const std::string &text, Number &out)
{
    const char *end = text.data() + text.size();
    const auto [stop, error] = std::from_chars(text.data(), end, out);
    return error == std::errc() && stop == end;
}

bool parseRow(const std::string &line, Transaction &t)
{
    std::array<std::string, 5> fields;
    std::size_t start = 0;
    for (std::size_t i = 0; i < fields.size(); ++i)
    {
        const std::size_t comma = line.find(',', start);
        const bool last = i + 1 == fields.size();
        if (last != (comma == std::string::npos))
            return false; // too few or too many fields
        fields[i] = line.substr(start, comma - start);
        start = comma + 1;
    }
    t.device_id = fields[1];
    t.ip = fields[2];
    return parse(fields[0], t.user_id) && parse(fields[3], t.amount) && parse(fields[4], t.timestamp);
}
} // namespace

CsvResult readCsv(std::istream &in)
{
    CsvResult result;
    std::string line;
    std::getline(in, line); // header
    for (int number = 2; std::getline(in, line); ++number)
    {
        if (!line.empty() && line.back() == '\r')
            line.pop_back();
        if (line.empty())
            continue;
        Transaction t;
        if (parseRow(line, t))
            result.rows.push_back(t);
        else
            result.badLines.push_back(number);
    }
    return result;
}
} // namespace fraud
